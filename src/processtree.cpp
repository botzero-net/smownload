#include "processtree.h"

#include <QProcess>

#ifdef Q_OS_WIN

#include <qt_windows.h>
#include <QHash>

namespace {

// One job object per child: KILL_ON_JOB_CLOSE means closing the last handle
// (crash included) takes the whole tree with it.
QHash<QProcess *, HANDLE> jobs;

} // namespace

void ProcessTree::arrange(QProcess &process) {
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job)
        return;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    jobs.insert(&process, job);

    QObject::connect(&process, &QProcess::started, &process, [&process, job] {
        HANDLE child = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE,
                                   static_cast<DWORD>(process.processId()));
        if (child) {
            AssignProcessToJobObject(job, child);
            CloseHandle(child);
        }
    });
    QObject::connect(&process, &QProcess::destroyed, &process, [&process] {
        if (HANDLE job = jobs.take(&process))
            CloseHandle(job);
    });
}

void ProcessTree::kill(QProcess &process) {
    if (HANDLE job = jobs.value(&process))
        TerminateJobObject(job, 1);
    process.kill();
}

#else

#include <QObject>

#ifdef Q_OS_UNIX
#include <signal.h>
#include <unistd.h>
#endif

void ProcessTree::arrange(QProcess &process) {
#ifdef Q_OS_UNIX
    // Its own session, so a signal to the group reaches ffmpeg, node and
    // whatever else yt-dlp spawns.
    process.setChildProcessModifier([] { setsid(); });
#else
    Q_UNUSED(process);
#endif
}

void ProcessTree::kill(QProcess &process) {
#ifdef Q_OS_UNIX
    const qint64 pid = process.processId();
    if (pid > 0)
        ::kill(static_cast<pid_t>(-pid), SIGKILL);
#endif
    process.kill();
}

#endif
