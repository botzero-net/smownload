#include "backend.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoopLocker>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QVersionNumber>

#include "filepicker.h"
#include "processtree.h"

namespace {

// Only the media extensions a double-click would reasonably open are
// launched; anything else the tool writes stays on disk but isn't opened.
const QSet<QString> &mediaExtensions() {
    static const QSet<QString> extensions{
        "mp4", "m4v", "mkv", "webm", "mov", "avi", "mpg", "mpeg",
        "mp3", "m4a", "aac", "ogg", "opus", "wav", "flac",
    };
    return extensions;
}

// Stable tokens linkError returns; tests and the CLI compare these, the GUI
// turns them into sentences.
const char *kOk = "";
const char *kInvalid = "invalid";
const char *kScheme = "scheme";
const char *kCredentials = "credentials";
const char *kPort = "port";
const char *kSite = "site";
const char *kPlaylist = "playlist";
const char *kChannel = "channel";
const char *kMissing = "missing";

QString findTool(const QString &name, const QString &applicationDir) {
#ifdef Q_OS_WIN
    const QString exe = name + ".exe";
#else
    const QString exe = name;
#endif
    for (const QString &dir : {applicationDir, applicationDir + "/tools"})
        if (QFileInfo(dir + "/" + exe).isFile())
            return dir + "/" + exe;
    return QStandardPaths::findExecutable(exe);
}

} // namespace

Backend::Backend(QObject *parent)
    : Backend(resolveTools(QCoreApplication::applicationDirPath()), nullptr, parent) {
    // The GUI restores where downloads went last time; the injected
    // constructor (tests, CLI) never touches settings.
    const QString saved = QSettings().value(QStringLiteral("folder")).toString();
    if (!saved.isEmpty())
        setFolder(saved);
}

Backend::Backend(const Tools &tools, FilePicker *picker, QObject *parent)
    : QObject(parent), m_tools(tools), m_picker(picker) {
    setFolder(defaultFolder());
    if (m_picker)
        wirePicker();

    ProcessTree::arrange(m_process);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
        // stdout arrives in arbitrary pieces; only whole lines are parsed.
        m_stdoutBuffer += m_process.readAllStandardOutput();
        int end;
        while ((end = m_stdoutBuffer.indexOf('\n')) >= 0) {
            handleLine(QString::fromUtf8(m_stdoutBuffer.left(end)).trimmed());
            m_stdoutBuffer.remove(0, end + 1);
        }
    });
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        // Kept bounded: only the tail is what an error message needs.
        m_stderr += m_process.readAllStandardError();
        if (m_stderr.size() > 16384)
            m_stderr = m_stderr.right(16384);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_locker.reset();
            fail(tr("Couldn't start yt-dlp."));
        }
    });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status) {
        // Whatever the last chunk held still counts.
        if (!m_stdoutBuffer.trimmed().isEmpty())
            handleLine(QString::fromUtf8(m_stdoutBuffer).trimmed());
        m_stdoutBuffer.clear();
        m_locker.reset();

        if (m_cancelled) {
            setStatus(QStringLiteral("cancelled"));
            setDetail(tr("Cancelled."));
            setProgress(-1);
            emit finished(false);
            return;
        }
        // Only believe success on a clean exit when the file it named really
        // landed (a plain file, not a symlink) in the folder it was given.
        const QFileInfo output(m_outputPath);
        const bool landed = code == 0 && status == QProcess::NormalExit
                            && !m_outputPath.isEmpty() && !output.isSymLink()
                            && output.isFile() && output.size() > 0
                            && QFileInfo(output.absolutePath()).canonicalFilePath() == m_activeFolder;
        if (landed) {
            setStatus(QStringLiteral("done"));
            setDetail(output.fileName());
            setProgress(100);
            emit finished(true);
            return;
        }
        // yt-dlp's own messages are the clearest thing to show.
        QString message = QString::fromUtf8(m_stderr).trimmed();
        const QStringList lines = message.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines)
            if (line.startsWith(QLatin1String("ERROR:")))
                message = line;
        if (message.size() > 600)
            message = message.right(600);
        fail(message.isEmpty()
                 ? tr("yt-dlp exited with code %1 and produced no file.").arg(code)
                 : message);
    });
}

Backend::~Backend() {
    if (m_process.state() != QProcess::NotRunning) {
        ProcessTree::kill(m_process);
        m_process.waitForFinished(3000);
    }
}

bool Backend::busy() const {
    return m_status != QLatin1String("idle") && m_status != QLatin1String("done")
           && m_status != QLatin1String("cancelled") && m_status != QLatin1String("error");
}

QString Backend::defaultFolder() {
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    return downloads.isEmpty() ? QDir::homePath() : downloads;
}

Backend::Tools Backend::resolveTools(const QString &applicationDir) {
    Tools tools;
    tools.ytdlp = findTool(QStringLiteral("yt-dlp"), applicationDir);
    const QString ffmpeg = findTool(QStringLiteral("ffmpeg"), applicationDir);
    const QString ffprobe = findTool(QStringLiteral("ffprobe"), applicationDir);
    if (!ffmpeg.isEmpty())
        tools.ffmpegDir = QFileInfo(ffmpeg).absolutePath();
    // A bundled/system Deno is preferred over a system Node that may be
    // too old for yt-dlp's JavaScript challenges.
    tools.jsRuntime = findTool(QStringLiteral("deno"), applicationDir);
    tools.jsKind = QStringLiteral("deno");
    if (tools.jsRuntime.isEmpty()) {
        tools.jsRuntime = findTool(QStringLiteral("node"), applicationDir);
        tools.jsKind = QStringLiteral("node");
    }
    QStringList missing;
    if (tools.ytdlp.isEmpty())
        missing << QStringLiteral("yt-dlp");
    if (ffmpeg.isEmpty())
        missing << QStringLiteral("ffmpeg");
    if (ffprobe.isEmpty())
        missing << QStringLiteral("ffprobe");
    if (!missing.isEmpty())
        tools.error = missing.join(QStringLiteral(", "));
    return tools;
}

QStringList Backend::qualities() {
    return {QStringLiteral("best"), QStringLiteral("2160"), QStringLiteral("1080"),
            QStringLiteral("720"), QStringLiteral("mp3")};
}

// Which known site a host belongs to: the exact host or any subdomain.
QString Backend::hostMatch(const QString &host) {
    static const struct { const char *host; const char *site; } sites[] = {
        {"youtube.com", "youtube"}, {"youtu.be", "youtu"},
        {"youtube-nocookie.com", "youtube"},
        {"x.com", "x"}, {"twitter.com", "x"},
        {"vimeo.com", "vimeo"}, {"tiktok.com", "tiktok"}, {"instagram.com", "instagram"},
    };
    const QString lower = host.toLower();
    for (const auto &site : sites) {
        const QLatin1String domain(site.host);
        if (lower == domain || lower.endsWith(QLatin1Char('.') + domain))
            return QLatin1String(site.site);
    }
    return {};
}

// A strict read of the link: http(s) only, no credentials or odd ports, a
// known site's host (exact or subdomain, so youtube.com.evil.invalid fails),
// and a path that names one video rather than a playlist, channel or profile.
QString Backend::linkError(const QString &link) {
    const QUrl url(link.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty())
        return QLatin1String(kInvalid);
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https"))
        return QLatin1String(kScheme);
    if (!url.userInfo().isEmpty())
        return QLatin1String(kCredentials);
    if (url.port() != -1)
        return QLatin1String(kPort);

    const QString site = hostMatch(url.host());
    if (site.isEmpty())
        return QLatin1String(kSite);

    const QString path = url.path();
    if (site == QLatin1String("youtube")) {
        if (path == QLatin1String("/watch")) {
            if (!QUrlQuery(url.query()).queryItemValue(QStringLiteral("v")).isEmpty())
                return QLatin1String(kOk);
            return QLatin1String(kMissing);
        }
        if (path.startsWith(QLatin1String("/playlist")) || path.startsWith(QLatin1String("/feed"))
            || path.startsWith(QLatin1String("/results")))
            return QLatin1String(kPlaylist);
        if (path.startsWith(QLatin1String("/channel/")) || path.startsWith(QLatin1String("/c/"))
            || path.startsWith(QLatin1String("/user/")) || path.startsWith(QLatin1String("/@")))
            return QLatin1String(kChannel);
        for (const QString &prefix : {QStringLiteral("/shorts/"), QStringLiteral("/live/"),
                                      QStringLiteral("/embed/"), QStringLiteral("/clip/")})
            if (path.startsWith(prefix) && path.size() > prefix.size())
                return QLatin1String(kOk);
        return QLatin1String(kMissing);
    }
    if (site == QLatin1String("youtu")) {
        // youtu.be/<id>, nothing else.
        return path.size() > 1 && !path.mid(1).contains(QLatin1Char('/'))
                   ? QLatin1String(kOk) : QLatin1String(kMissing);
    }
    if (site == QLatin1String("x")) {
        // /<user>/status/<id>
        static const QRegularExpression status(QStringLiteral("^/[^/]+/status(?:es)?/[0-9]+"));
        return status.match(path).hasMatch() ? QLatin1String(kOk)
             : path.startsWith(QLatin1String("/i/")) ? QLatin1String(kMissing)
                                                   : QLatin1String(kChannel);
    }
    if (site == QLatin1String("vimeo")) {
        static const QRegularExpression video(QStringLiteral("^/[0-9]+"));
        if (video.match(path).hasMatch())
            return QLatin1String(kOk);
        if (path.startsWith(QLatin1String("/channels/")) || path.startsWith(QLatin1String("/groups/")))
            return QLatin1String(kChannel);
        return QLatin1String(kMissing);
    }
    if (site == QLatin1String("tiktok")) {
        if (path.contains(QLatin1String("/video/")) || path.contains(QLatin1String("/photo/")))
            return QLatin1String(kOk);
        if (path.startsWith(QLatin1String("/@")))
            return QLatin1String(path.count(QLatin1Char('/')) > 1 ? kMissing : kChannel);
        // vt./vm. short links carry a one-segment path.
        const QString host = url.host().toLower();
        if ((host.startsWith(QLatin1String("vt.")) || host.startsWith(QLatin1String("vm.")))
            && path.size() > 1)
            return QLatin1String(kOk);
        return QLatin1String(kMissing);
    }
    if (site == QLatin1String("instagram")) {
        for (const QString &prefix : {QStringLiteral("/reel/"), QStringLiteral("/reels/"),
                                      QStringLiteral("/p/"), QStringLiteral("/tv/")})
            if (path.startsWith(prefix) && path.size() > prefix.size())
                return QLatin1String(kOk);
        return QLatin1String(kChannel);
    }
    return QLatin1String(kSite);
}

QStringList Backend::downloadArgs(const Tools &tools, const QString &quality,
                                  const QString &folder, const QString &link) {
    QStringList args{
        QStringLiteral("--ignore-config"), QStringLiteral("--no-playlist"),
        QStringLiteral("--playlist-items"), QStringLiteral("1"),
        QStringLiteral("--no-overwrites"), QStringLiteral("--no-simulate"),
        QStringLiteral("--newline"), QStringLiteral("--no-color"),
        QStringLiteral("--progress"),
        QStringLiteral("--print"), QStringLiteral("before_dl:TITLE:%(title)j"),
        QStringLiteral("--progress-template"),
        QStringLiteral("download:PERCENT:%(progress._percent_str)s"),
        QStringLiteral("--print"), QStringLiteral("post_process:PROCESSING"),
        QStringLiteral("--print"), QStringLiteral("after_move:FILE:%(filepath)j"),
        QStringLiteral("--windows-filenames"),
        QStringLiteral("--encoding"), QStringLiteral("utf-8"),
        QStringLiteral("-P"), folder,
        QStringLiteral("-o"), QStringLiteral("%(title).150B [%(id)s] [") + quality
                               + QStringLiteral("].%(ext)s"),
    };
    if (!tools.ffmpegDir.isEmpty())
        args << QStringLiteral("--ffmpeg-location") << tools.ffmpegDir;
    if (!tools.jsRuntime.isEmpty())
        args << QStringLiteral("--no-js-runtimes")
             << QStringLiteral("--js-runtimes")
             << tools.jsKind + QLatin1Char(':') + tools.jsRuntime;

    if (quality == QLatin1String("mp3")) {
        args << QStringLiteral("-f") << QStringLiteral("ba/b")
             << QStringLiteral("-x") << QStringLiteral("--audio-format")
             << QStringLiteral("mp3") << QStringLiteral("--audio-quality")
             << QStringLiteral("0");
    } else {
        QString format = QStringLiteral("bv*+ba/b");
        if (quality != QLatin1String("best"))
            format = QStringLiteral("bv*[height<=%1]+ba/b[height<=%1]").arg(quality);
        args << QStringLiteral("-f") << format
             << QStringLiteral("-S") << QStringLiteral("ext:mp4:m4a");
    }
    args << QStringLiteral("--") << link;
    return args;
}

// The digits in a strict v?X.Y.Z release tag, or "" for anything else.
QString Backend::releaseVersion(const QString &tag) {
    static const QRegularExpression pattern(QStringLiteral("^v?([0-9]+\\.[0-9]+\\.[0-9]+)$"));
    const auto match = pattern.match(tag.trimmed());
    return match.hasMatch() ? match.captured(1) : QString();
}

int Backend::compareVersions(const QString &a, const QString &b) {
    auto parse = [](const QString &text) {
        QString copy = text.trimmed();
        if (copy.startsWith(QLatin1Char('v')) || copy.startsWith(QLatin1Char('V')))
            copy.remove(0, 1);
        return QVersionNumber::fromString(copy);
    };
    const QVersionNumber va = parse(a), vb = parse(b);
    if (va.isNull() || vb.isNull())
        return va.isNull() == vb.isNull() ? 0 : va.isNull() ? -1 : 1;
    return QVersionNumber::compare(va, vb);
}

bool Backend::start(const QString &link, const QString &quality, const QString &folder) {
    if (busy())
        return false;

    // A new start replaces the previous result.
    if (!m_title.isEmpty()) {
        m_title.clear();
        emit titleChanged();
    }
    if (!m_outputPath.isEmpty()) {
        m_outputPath.clear();
        emit outputPathChanged();
    }
    m_stderr.clear();
    m_stdoutBuffer.clear();
    m_cancelled = false;
    clearPickerError();
    setProgress(-1);
    setDetail({});

    const QString trimmed = link.trimmed();
    const QString error = linkError(trimmed);
    if (!error.isEmpty()) {
        QString message;
        if (error == QLatin1String(kScheme))
            message = tr("Only http and https links are supported.");
        else if (error == QLatin1String(kCredentials) || error == QLatin1String(kPort))
            message = tr("That link doesn't look like a plain video URL.");
        else if (error == QLatin1String(kSite))
            message = tr("That site isn't supported.");
        else if (error == QLatin1String(kPlaylist))
            message = tr("That's a playlist link — open a single video instead.");
        else if (error == QLatin1String(kChannel))
            message = tr("That's a channel or profile link — open a single video instead.");
        else
            message = tr("That doesn't look like a video link.");
        fail(message);
        return false;
    }
    if (!qualities().contains(quality)) {
        fail(tr("Unknown quality."));
        return false;
    }
    if (!m_tools.error.isEmpty()) {
        fail(tr("Missing tools: %1").arg(m_tools.error));
        return false;
    }
    // YouTube's signatures need a JavaScript runtime since yt-dlp 2025.11.
    const QUrl url(trimmed);
    const QString site = hostMatch(url.host());
    if ((site == QLatin1String("youtube") || site == QLatin1String("youtu"))
        && m_tools.jsRuntime.isEmpty()) {
        fail(tr("YouTube needs Node.js or Deno installed."));
        return false;
    }

    const QString target = QDir(folder.trimmed().isEmpty() ? m_folder : folder.trimmed())
                               .absolutePath();
    if (!QDir().mkpath(target)) {
        fail(tr("Can't write to that folder."));
        return false;
    }
    setFolder(target);
    m_activeFolder = QFileInfo(target).canonicalFilePath();
    if (m_persistFolder)
        QSettings().setValue(QStringLiteral("folder"), target);

    setStatus(QStringLiteral("starting"));
    setDetail(tr("Starting…"));
    m_locker = std::make_unique<QEventLoopLocker>();

    m_process.setProgram(m_tools.ytdlp);
    m_process.setArguments(downloadArgs(m_tools, quality, target, trimmed));
    m_process.start();
    return true;
}

void Backend::cancel() {
    if (m_process.state() == QProcess::NotRunning || m_cancelled)
        return;
    m_cancelled = true;
    setStatus(QStringLiteral("cancelling"));
    setDetail(tr("Cancelling…"));
    ProcessTree::kill(m_process);
}

void Backend::checkUpdates() {
    if (m_releaseReply)
        return;
    if (!m_network)
        m_network = new QNetworkAccessManager(this);

    setUpdateStatus(QStringLiteral("checking"));
    QNetworkRequest request(QUrl(QStringLiteral(
        "https://api.github.com/repos/botzero-net/smownload/releases/latest")));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("smownload/%1").arg(QStringLiteral(SMOWNLOAD_VERSION)));
    request.setTransferTimeout(15000);
    m_releaseReply = m_network->get(request);
    connect(m_releaseReply, &QNetworkReply::finished, this, [this] {
        QNetworkReply *reply = m_releaseReply;
        m_releaseReply = nullptr;
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError && http == 200) {
            const QString tag = QJsonDocument::fromJson(reply->readAll())
                                    .object().value(QStringLiteral("tag_name")).toString();
            // Strict v?X.Y.Z only: partial, malformed or prerelease tags
            // count as a bad response, never as an update offer.
            const QString version = releaseVersion(tag);
            if (version.isEmpty()) {
                setUpdateStatus(QStringLiteral("error"));
            } else if (compareVersions(version, QStringLiteral(SMOWNLOAD_VERSION)) > 0) {
                setUpdateStatus(QStringLiteral("available"), version);
            } else {
                setUpdateStatus(QStringLiteral("current"), version);
            }
        } else if (http == 404) {
            // The repository exists but has published no release yet.
            setUpdateStatus(QStringLiteral("none"));
        } else {
            setUpdateStatus(QStringLiteral("error"));
        }
        reply->deleteLater();
    });
}

void Backend::wirePicker() {
    connect(m_picker, &FilePicker::folderSelected, this, [this](const QString &path) {
        setFolder(path);
        emit folderSelected(path);
    });
    connect(m_picker, &FilePicker::failed, this, [this](const QString &message) {
        m_pickerError = message;
        emit pickerErrorChanged();
    });
}

void Backend::chooseFolder(const QString &current) {
    if (!m_picker) {
        m_picker = createFilePicker(this);
        wirePicker();
    }
    m_pickerError.clear();
    emit pickerErrorChanged();
    m_picker->pickFolder(current.isEmpty() ? m_folder : current);
}

void Backend::clearPickerError() {
    if (m_pickerError.isEmpty())
        return;
    m_pickerError.clear();
    emit pickerErrorChanged();
}

void Backend::openFolder() {
    QString folder;
    if (!m_outputPath.isEmpty())
        folder = QFileInfo(m_outputPath).absolutePath();
    if (folder.isEmpty() || !QDir(folder).exists())
        folder = m_folder;
    if (!folder.isEmpty() && QDir(folder).exists())
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}

void Backend::openFile() {
    if (m_status != QLatin1String("done") || m_outputPath.isEmpty())
        return;
    const QFileInfo file(m_outputPath);
    if (file.isFile() && mediaExtensions().contains(file.suffix().toLower()))
        QDesktopServices::openUrl(QUrl::fromLocalFile(file.absoluteFilePath()));
}

void Backend::openRelease() {
    QDesktopServices::openUrl(QUrl(QStringLiteral(
        "https://github.com/botzero-net/smownload/releases/latest")));
}

QString Backend::decodeJson(const QString &payload) {
    // yt-dlp's %(title)j prints a JSON string; parsing it inside a one-item
    // array turns it into a plain QString without hand-rolling escapes.
    const QJsonArray array = QJsonDocument::fromJson(
        (QLatin1Char('[') + payload + QLatin1Char(']')).toUtf8()).array();
    return array.isEmpty() ? QString() : array.first().toString();
}

void Backend::handleLine(const QString &line) {
    if (line.startsWith(QLatin1String("TITLE:"))) {
        m_title = decodeJson(line.mid(6));
        emit titleChanged();
    } else if (line.startsWith(QLatin1String("PERCENT:"))) {
        QString value = line.mid(8).trimmed();
        value.remove(QLatin1Char('%'));
        bool ok = false;
        const double percent = value.toDouble(&ok);
        if (ok) {
            if (m_status == QLatin1String("starting"))
                setStatus(QStringLiteral("downloading"));
            setProgress(qBound(0.0, percent, 100.0));
        }
    } else if (line == QLatin1String("PROCESSING")) {
        setStatus(QStringLiteral("processing"));
        setProgress(-1);
        setDetail(tr("Processing…"));
    } else if (line.startsWith(QLatin1String("FILE:"))) {
        const QString path = decodeJson(line.mid(5));
        if (!path.isEmpty()) {
            m_outputPath = path;
            emit outputPathChanged();
        }
    }
}

void Backend::setStatus(const QString &status) {
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void Backend::setDetail(const QString &detail) {
    if (m_detail == detail)
        return;
    m_detail = detail;
    emit detailChanged();
}

void Backend::setProgress(double progress) {
    if (qFuzzyCompare(m_progress, progress))
        return;
    m_progress = progress;
    emit progressChanged();
}

void Backend::setFolder(const QString &folder) {
    if (m_folder == folder)
        return;
    m_folder = folder;
    emit folderChanged();
}

void Backend::setUpdateStatus(const QString &status, const QString &latest) {
    m_latestVersion = latest;
    if (m_updateStatus == status)
        return;
    m_updateStatus = status;
    emit updateStatusChanged();
}

void Backend::fail(const QString &detail) {
    setStatus(QStringLiteral("error"));
    setDetail(detail);
    setProgress(-1);
    emit finished(false);
}
