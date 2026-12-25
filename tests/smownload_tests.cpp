#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "filepicker.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

bool executable(const QString &path, const QByteArray &contents) {
    return write(path, contents)
           && QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

// A backend double with every property, invokable and signal the window
// touches, so Main.qml can be driven through states the real backend only
// reaches by running yt-dlp — like a finished download with a huge title.
class FakeBackend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy MEMBER busy NOTIFY changed)
    Q_PROPERTY(QString status MEMBER status NOTIFY changed)
    Q_PROPERTY(QString title MEMBER title NOTIFY changed)
    Q_PROPERTY(double progress MEMBER progress NOTIFY changed)
    Q_PROPERTY(QString detail MEMBER detail NOTIFY changed)
    Q_PROPERTY(QString outputPath MEMBER outputPath NOTIFY changed)
    Q_PROPERTY(QString folder MEMBER folder NOTIFY changed)
    Q_PROPERTY(bool checking MEMBER checking NOTIFY changed)
    Q_PROPERTY(QString updateStatus MEMBER updateStatus NOTIFY changed)
    Q_PROPERTY(QString latestVersion MEMBER latestVersion NOTIFY changed)
    Q_PROPERTY(QString pickerError MEMBER pickerError NOTIFY changed)
public:
    bool busy = false;
    QString status = QStringLiteral("idle"), title, detail, outputPath;
    QString folder = QStringLiteral("/tmp/downloads");
    double progress = -1;
    bool checking = false;
    QString updateStatus = QStringLiteral("idle"), latestVersion, pickerError;
    QString startedLink;

    Q_INVOKABLE bool start(const QString &link, const QString &, const QString &) {
        startedLink = link;
        busy = true;
        status = QStringLiteral("downloading");
        emit changed();
        return true;
    }
    Q_INVOKABLE void cancel() { busy = false; status = QStringLiteral("cancelled"); emit changed(); }
    Q_INVOKABLE void checkUpdates() {}
    Q_INVOKABLE void chooseFolder(const QString &) {}
    Q_INVOKABLE void openFolder() {}
    Q_INVOKABLE void openFile() {}
    Q_INVOKABLE void openRelease() {}
    Q_INVOKABLE void clearPickerError() { pickerError.clear(); emit changed(); }

    void finish() {
        busy = false;
        status = QStringLiteral("done");
        emit changed();
        emit finished(true);
    }
signals:
    void changed();
    void finished(bool success);
    void folderSelected(const QString &path);
};

// A "folder picker" that answers itself.
class FakePicker : public FilePicker {
public:
    using FilePicker::FilePicker;
    QString asked;
    void pickFolder(const QString &current) override {
        asked = current;
        emit folderSelected(asked + "/picked");
    }
};

} // namespace

class SmownloadTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void linkAllowed() {
        QCOMPARE(Backend::linkError("https://www.youtube.com/watch?v=BaW_jenozKc"), QString());
        QCOMPARE(Backend::linkError("https://youtu.be/BaW_jenozKc"), QString());
        QCOMPARE(Backend::linkError("https://youtube.com/shorts/abc123"), QString());
        QCOMPARE(Backend::linkError("https://www.youtube-nocookie.com/embed/abc123"), QString());
        QCOMPARE(Backend::linkError("http://m.youtube.com/watch?v=abc"), QString());
        QCOMPARE(Backend::linkError("https://x.com/someone/status/123456789"), QString());
        QCOMPARE(Backend::linkError("https://twitter.com/someone/status/123456789"), QString());
        QCOMPARE(Backend::linkError("https://vimeo.com/123456789"), QString());
        QCOMPARE(Backend::linkError("https://www.tiktok.com/@user/video/123456789"), QString());
        QCOMPARE(Backend::linkError("https://www.instagram.com/reel/AbCdEf/"), QString());
    }

    void linkRejected() {
        // Spoofs: the host must be the site itself or a real subdomain.
        QCOMPARE(Backend::linkError("https://youtube.com.evil.invalid/watch?v=x"), QStringLiteral("site"));
        QCOMPARE(Backend::linkError("https://notyoutube.com/watch?v=x"), QStringLiteral("site"));
        QCOMPARE(Backend::linkError("https://example.com/watch?v=x"), QStringLiteral("site"));
        QCOMPARE(Backend::linkError("https://user:pass@youtube.com/watch?v=x"), QStringLiteral("credentials"));
        QCOMPARE(Backend::linkError("https://youtube.com:8443/watch?v=x"), QStringLiteral("port"));
        QCOMPARE(Backend::linkError("ftp://youtube.com/watch?v=x"), QStringLiteral("scheme"));
        QCOMPARE(Backend::linkError("not a url"), QStringLiteral("invalid"));
        QCOMPARE(Backend::linkError(""), QStringLiteral("invalid"));

        // Playlists, channels and profiles aren't one video.
        QCOMPARE(Backend::linkError("https://youtube.com/playlist?list=PLabc"), QStringLiteral("playlist"));
        QCOMPARE(Backend::linkError("https://youtube.com/@someone"), QStringLiteral("channel"));
        QCOMPARE(Backend::linkError("https://youtube.com/channel/UCabc"), QStringLiteral("channel"));
        QCOMPARE(Backend::linkError("https://youtube.com/watch"), QStringLiteral("missing"));
        QCOMPARE(Backend::linkError("https://youtube.com/"), QStringLiteral("missing"));
        QCOMPARE(Backend::linkError("https://youtu.be/"), QStringLiteral("missing"));
        QCOMPARE(Backend::linkError("https://x.com/someone"), QStringLiteral("channel"));
        QCOMPARE(Backend::linkError("https://www.instagram.com/someone/"), QStringLiteral("channel"));
        QCOMPARE(Backend::linkError("https://vimeo.com/channels/staffpicks"), QStringLiteral("channel"));
    }

    void downloadArguments() {
        const Backend::Tools tools{QStringLiteral("/bin/yt-dlp"), QStringLiteral("/opt/ff"),
                                   QStringLiteral("/opt/node"), QStringLiteral("node"), {}};
        const QString url = QStringLiteral("https://youtube.com/watch?v=abc");

        const QStringList best = Backend::downloadArgs(tools, "best", "/tmp/out dir", url);
        QVERIFY(best.contains("--no-playlist"));
        QVERIFY(best.contains("bv*+ba/b"));
        QVERIFY(best.contains("ext:mp4:m4a"));
        QVERIFY(best.contains("--ffmpeg-location"));
        QVERIFY(best.contains("/opt/ff"));
        QVERIFY(best.contains("node:/opt/node"));
        QCOMPARE(best.at(best.size() - 2), QStringLiteral("--"));
        QCOMPARE(best.last(), url);

        const QStringList hd = Backend::downloadArgs(tools, "1080", "/tmp/out", url);
        QVERIFY(hd.contains("bv*[height<=1080]+ba/b[height<=1080]"));

        const QStringList mp3 = Backend::downloadArgs(tools, "mp3", "/tmp/out", url);
        QVERIFY(mp3.contains("--audio-format"));
        QVERIFY(mp3.contains("mp3"));
        QVERIFY(mp3.contains("ba/b"));
        QVERIFY(!mp3.contains("-S"));

        // Each preset names its file after the quality, so another preset's
        // result is never mistaken for an already-downloaded copy.
        const QString outBest = best.at(best.indexOf("-o") + 1);
        const QString outHd = hd.at(hd.indexOf("-o") + 1);
        const QString outMp3 = mp3.at(mp3.indexOf("-o") + 1);
        QVERIFY(outBest != outHd && outHd != outMp3 && outBest != outMp3);
        QVERIFY(outHd.contains("[1080]") && outMp3.contains("[mp3]"));
    }

    void versionComparison() {
        QVERIFY(Backend::compareVersions("v0.10.0", "v0.9.1") > 0);
        QVERIFY(Backend::compareVersions("0.9.1", "v0.10.0") < 0);
        QCOMPARE(Backend::compareVersions("v0.1.0", "0.1.0"), 0);
        // An invalid tag sorts as older, never as a false "update".
        QVERIFY(Backend::compareVersions("not-a-tag", "v0.1.0") < 0);

        // Release tags must be exactly v?X.Y.Z.
        QCOMPARE(Backend::releaseVersion("v0.10.0"), QStringLiteral("0.10.0"));
        QCOMPARE(Backend::releaseVersion("1.2.3"), QStringLiteral("1.2.3"));
        QVERIFY(Backend::releaseVersion("v9.0.0-beta").isEmpty());
        QVERIFY(Backend::releaseVersion("v1.2").isEmpty());
        QVERIFY(Backend::releaseVersion("garbage").isEmpty());
    }

#ifndef Q_OS_WIN
    void fakeDownloadSucceeds() {
        // A fake yt-dlp answers in fragmented pieces, including a JSON title
        // with escapes and a file name with spaces.
        QTemporaryDir dir;
        const QString fake = dir.path() + "/yt-dlp";
        QVERIFY(executable(fake, "#!/bin/bash\n"
                                "dir=\"\"\n"
                                "while [ $# -gt 0 ]; do case \"$1\" in -P) dir=\"$2\"; shift 2;; *) shift;; esac; done\n"
                                "printf 'TIT'; sleep 0.2; printf 'LE:\"A fake \\\\\"video\\\\\" title\"\\n'\n"
                                "sleep 0.2\n"
                                "printf 'PERCENT: 12.'; sleep 0.15; printf '5%%\\n'\n"
                                "echo PROCESSING\n"
                                "f=\"$dir/Fake video [abc123].mp4\"\n"
                                "echo data > \"$f\"\n"
                                "printf 'FILE:\"%s\"\\n' \"$f\"\n"));

        Backend::Tools tools;
        tools.ytdlp = fake;
        tools.jsRuntime = QStringLiteral("/bin/true");
        tools.jsKind = QStringLiteral("node");
        Backend backend(tools, nullptr);
        // Progress arrives split mid-line; the 12.5% event must still land.
        QList<double> progresses;
        connect(&backend, &Backend::progressChanged, this,
                [&] { progresses << backend.progress(); });
        QSignalSpy finished(&backend, &Backend::finished);
        QVERIFY(backend.start("https://www.youtube.com/watch?v=abc", "best", dir.path()));
        QVERIFY(finished.wait(10000));

        QVERIFY(progresses.contains(12.5));
        QCOMPARE(backend.status(), QStringLiteral("done"));
        QCOMPARE(backend.title(), QStringLiteral("A fake \"video\" title"));
        QCOMPARE(backend.outputPath(), dir.path() + "/Fake video [abc123].mp4");
        QVERIFY(QFile::exists(backend.outputPath()));
        QCOMPARE(finished.first().first().toBool(), true);
    }

    void fakeDownloadFails() {
        QTemporaryDir dir;
        const QString fake = dir.path() + "/yt-dlp";
        QVERIFY(executable(fake, "#!/bin/bash\n"
                                "echo 'ERROR: that video is unavailable' >&2\n"
                                "exit 3\n"));
        Backend::Tools tools;
        tools.ytdlp = fake;
        tools.jsRuntime = QStringLiteral("/bin/true");
        tools.jsKind = QStringLiteral("node");
        Backend backend(tools, nullptr);
        QSignalSpy finished(&backend, &Backend::finished);
        QVERIFY(backend.start("https://youtu.be/abc", "best", dir.path()));
        QVERIFY(finished.wait(10000));
        QCOMPARE(backend.status(), QStringLiteral("error"));
        QVERIFY(backend.detail().contains("that video is unavailable"));
        QCOMPARE(finished.first().first().toBool(), false);
    }

    void fakeDownloadCancels() {
        QTemporaryDir dir;
        const QString fake = dir.path() + "/yt-dlp";
        QVERIFY(executable(fake, "#!/bin/bash\nsleep 60\n"));
        Backend::Tools tools;
        tools.ytdlp = fake;
        tools.jsRuntime = QStringLiteral("/bin/true");
        tools.jsKind = QStringLiteral("node");
        Backend backend(tools, nullptr);
        QSignalSpy finished(&backend, &Backend::finished);
        QVERIFY(backend.start("https://youtu.be/abc", "best", dir.path()));
        QVERIFY(backend.busy());
        backend.cancel();
        QVERIFY(finished.wait(10000));
        QCOMPARE(backend.status(), QStringLiteral("cancelled"));
        QVERIFY(!backend.busy());
    }

    void fakeDownloadWithoutFileFails() {
        // Success on exit code alone isn't enough: the file must exist.
        QTemporaryDir dir;
        const QString fake = dir.path() + "/yt-dlp";
        QVERIFY(executable(fake, "#!/bin/bash\n"
                                "dir=\"\"\n"
                                "while [ $# -gt 0 ]; do case \"$1\" in -P) dir=\"$2\"; shift 2;; *) shift;; esac; done\n"
                                "printf 'FILE:\"%s/not-there.mp4\"\\n' \"$dir\"\n"
                                "exit 0\n"));
        Backend::Tools tools;
        tools.ytdlp = fake;
        tools.jsRuntime = QStringLiteral("/bin/true");
        tools.jsKind = QStringLiteral("node");
        Backend backend(tools, nullptr);
        QSignalSpy finished(&backend, &Backend::finished);
        QVERIFY(backend.start("https://youtu.be/abc", "best", dir.path()));
        QVERIFY(finished.wait(10000));
        QCOMPARE(backend.status(), QStringLiteral("error"));
    }

    void busyThenRestart() {
        QTemporaryDir dir;
        const QString fake = dir.path() + "/yt-dlp";
        QVERIFY(executable(fake, "#!/bin/bash\nsleep 30\n"));
        Backend::Tools tools;
        tools.ytdlp = fake;
        tools.jsRuntime = QStringLiteral("/bin/true");
        tools.jsKind = QStringLiteral("node");
        Backend backend(tools, nullptr);
        QVERIFY(backend.start("https://youtu.be/abc", "best", dir.path()));
        QVERIFY(backend.busy());
        // One job at a time.
        QVERIFY(!backend.start("https://youtu.be/abc", "best", dir.path()));
        backend.cancel();
        QTRY_VERIFY(!backend.busy());
        QCOMPARE(backend.status(), QStringLiteral("cancelled"));
        // Starting again replaces the result.
        QVERIFY(backend.start("https://youtu.be/abc", "best", dir.path()));
        QVERIFY(backend.busy());
        backend.cancel();
        QTRY_VERIFY(!backend.busy());
    }

#endif

    void pickerReturnsAFolder() {
        auto *picker = new FakePicker;
        Backend backend(Backend::Tools{}, picker);
        backend.chooseFolder("/tmp/here");
        QCOMPARE(picker->asked, QStringLiteral("/tmp/here"));
        QCOMPARE(backend.folder(), QStringLiteral("/tmp/here/picked"));
        delete picker;
    }

    void realYtdlpDownload() {
#ifdef Q_OS_WIN
        QSKIP("The offline integration test serves HTTP from bash tools.");
#else
        // The real tool chain offline: a local HTTP server hands yt-dlp a tiny
        // clip, driven by the exact arguments the backend builds, with only
        // the final URL replaced — the one place production must differ.
        const Backend::Tools tools = Backend::resolveTools(QCoreApplication::applicationDirPath());
        QVERIFY2(tools.error.isEmpty(), qPrintable("missing tools: " + tools.error));
        QTemporaryDir dir;

        QVERIFY2(QProcess::execute("ffmpeg", {"-y", "-f", "lavfi", "-i",
                                             "testsrc=duration=1:size=64x64:rate=5",
                                             "-f", "lavfi", "-i", "sine=duration=1:frequency=440",
                                             "-pix_fmt", "yuv420p", "-shortest",
                                             dir.path() + "/clip.mp4"}) == 0,
                 "ffmpeg couldn't make the test clip");

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QTcpSocket *served = nullptr;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            served = server.nextPendingConnection();
            connect(served, &QTcpSocket::readyRead, served, [this, served, &dir] {
                served->readAll();
                QFile clip(dir.path() + "/clip.mp4");
                Q_UNUSED(clip.open(QIODevice::ReadOnly));
                served->write("HTTP/1.1 200 OK\r\nContent-Type: video/mp4\r\nContent-Length: "
                              + QByteArray::number(clip.size()) + "\r\n\r\n" + clip.readAll());
                served->flush();
            });
        });

        const QString url = QString("http://127.0.0.1:%1/clip.mp4").arg(server.serverPort());
        QStringList args = Backend::downloadArgs(tools, "best", dir.path() + "/out", url);
        QProcess ytdlp;
        ytdlp.setStandardOutputFile(dir.path() + "/stdout.log");
        ytdlp.setStandardErrorFile(dir.path() + "/stderr.log");
        ytdlp.start(tools.ytdlp, args);
        // waitForFinished would starve the server above of the event loop.
        QElapsedTimer timer;
        timer.start();
        while (ytdlp.state() != QProcess::NotRunning && timer.elapsed() < 60000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QVERIFY2(ytdlp.state() == QProcess::NotRunning, "yt-dlp timed out");
        QFile out(dir.path() + "/stdout.log"), errlog(dir.path() + "/stderr.log");
        Q_UNUSED(out.open(QIODevice::ReadOnly));
        Q_UNUSED(errlog.open(QIODevice::ReadOnly));
        // Read into memory first: QVERIFY2 message arguments are evaluated
        // eagerly, so readAll() in a message would consume the logs anyway.
        const QString stdoutLog = QString::fromUtf8(out.readAll());
        const QString stderrLog = QString::fromUtf8(errlog.readAll());
        QVERIFY2(ytdlp.exitCode() == 0,
                 qPrintable("\nOUT:\n" + stdoutLog.right(800) + "\nERR:\n" + stderrLog.right(800)));
        const QStringList videos = QDir(dir.path() + "/out").entryList({"*.mp4"});
        QCOMPARE(videos.size(), 1);
        QVERIFY(videos.first().contains("[best]"));
        // The backend's own success check needs this marker too.
        QVERIFY(stdoutLog.contains("FILE:"));

        // MP3 quality extracts the audio of the same clip.
        QProcess mp3;
        mp3.setStandardErrorFile(dir.path() + "/mp3-stderr.log");
        mp3.start(tools.ytdlp, Backend::downloadArgs(tools, "mp3", dir.path() + "/out2", url));
        timer.restart();
        while (mp3.state() != QProcess::NotRunning && timer.elapsed() < 60000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QCOMPARE(mp3.exitCode(), 0);
        QCOMPARE(QDir(dir.path() + "/out2").entryList({"*.mp3"}).size(), 1);
#endif
    }

    void liveYouTube() {
#ifndef Q_OS_WIN
        // Opt-in only (`SMOWNLOAD_LIVE_TEST=1 bin/test -R live`): one bounded
        // attempt at a real public clip ("Me at the zoo"), no credentials, no
        // retries — a block or network error fails loudly, never skips quietly.
        if (!qEnvironmentVariableIsSet("SMOWNLOAD_LIVE_TEST"))
            QSKIP("Opt-in live network test: set SMOWNLOAD_LIVE_TEST=1 to run");
        const Backend::Tools tools = Backend::resolveTools(QCoreApplication::applicationDirPath());
        QVERIFY2(tools.error.isEmpty(), qPrintable("missing tools: " + tools.error));
        QVERIFY2(!tools.jsRuntime.isEmpty(), "no JS runtime for YouTube");
        QTemporaryDir dir;

        QProcess ytdlp;
        ytdlp.setStandardErrorFile(dir.path() + "/stderr.log");
        ytdlp.start(tools.ytdlp, Backend::downloadArgs(tools, "720", dir.path(),
                                                     "https://www.youtube.com/watch?v=BaW_jenozKc"));
        QVERIFY2(ytdlp.waitForFinished(120000), "yt-dlp timed out");
        QFile errlog(dir.path() + "/stderr.log");
        Q_UNUSED(errlog.open(QIODevice::ReadOnly));
        QVERIFY2(ytdlp.exitCode() == 0,
                 qPrintable(QString::fromUtf8(errlog.readAll()).right(800)));
        const QStringList media = QDir(dir.path()).entryList(
            {"*.mp4", "*.mkv", "*.webm", "*.m4v", "*.mp3", "*.m4a"});
        QCOMPARE(media.size(), 1);
        QVERIFY(QFileInfo(dir.path() + "/" + media.first()).size() > 0);
#endif
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

#ifndef Q_OS_WIN
    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }
#endif

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend::Tools tools; // no tools: only validation paths run here
        FakePicker picker;
        Backend backend(tools, &picker);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Ctrl+L focuses the link field, typing goes into it, and an invalid
        // link on Enter reports the problem rather than downloading.
        auto *linkField = item(window->contentItem(), "linkField");
        QVERIFY(linkField);
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        QVERIFY(linkField->hasActiveFocus());
        for (const char c : QByteArray("https://example.com/not-supported"))
            QTest::keyClick(window, c);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend.status(), QStringLiteral("error"));
        auto *statusText = item(window->contentItem(), "statusText");
        QVERIFY(statusText);
        QVERIFY(statusText->property("text").toString().contains("isn't supported"));

        // F1 toggles the shortcut overlay.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // A quality segment click selects it.
        auto *mp3 = item(window->contentItem(), "quality-mp3");
        QVERIFY(mp3);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          window->contentItem()->mapFromItem(mp3, mp3->boundingRect().center()).toPoint());
        QCOMPARE(window->property("quality").toString(), QStringLiteral("mp3"));

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowFitsACompletedResult() {
        // The whole completed state — long title, long filename, long folder,
        // long URL — must stay on screen at the default and minimum sizes.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeBackend backend;

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));

        const QString longTitle = QStringLiteral("A ").repeated(150) + QStringLiteral("title");
        const QString longName = QStringLiteral("/") + QStringLiteral("a folder with a very long name/").repeated(4)
                                 + QStringLiteral("a file name that just keeps going and going [id123456] [best].mp4");
        backend.title = longTitle;
        backend.detail = longName;
        backend.folder = QStringLiteral("/a/download/folder/that/is/also/rather/long/for/narrow/windows");
        auto *linkField = item(window->contentItem(), "linkField");
        QVERIFY(linkField);
        linkField->setProperty("text",
            QStringLiteral("https://www.youtube.com/watch?v=") + QStringLiteral("id1234567890").repeated(6));
        backend.finish();
        QTest::qWait(150);

        // Everything that must be on screen, wherever the layout put it.
        // QTest's VERIFY macros only compile in void contexts, so the checks
        // below gather problems and assert once.
        auto rectOf = [&](const char *name) -> QRectF {
            // The item's own frame: boundingRect() would union in children,
            // and a long URL scrolls the field's text delegate off-edge.
            if (auto *it = item(window->contentItem(), name); it && it->isVisible())
                return window->contentItem()->mapFromItem(it, QRectF(0, 0, it->width(), it->height()));
            return QRectF(-1, -1, 0, 0);
        };
        auto checkFit = [&]() -> QStringList {
            QStringList problems;
            const QRectF win(0, 0, window->width(), window->height());
            for (const char *name : {"linkField", "browseButton", "folderField", "statusText",
                                     "detailText", "openFileButton", "openFolderButton",
                                     "downloadButton"}) {
                const QRectF r = rectOf(name);
                if (r.width() <= 0 || r.height() <= 0
                    || !win.contains(r.topLeft()) || !win.contains(r.bottomRight()))
                    problems << QStringLiteral("%1 at %2 in %3")
                                .arg(name).arg(QDebug::toString(r.toRect()))
                                .arg(QDebug::toString(win.toRect()));
            }
            // The action buttons sit at their own widths beside the filename,
            // not on top of it or the download button.
            const QRectF detail = rectOf("detailText"), openFile = rectOf("openFileButton"),
                         openFolder = rectOf("openFolderButton"), download = rectOf("downloadButton");
            if (openFile.intersects(detail) || openFolder.intersects(detail))
                problems << QStringLiteral("open buttons cover the filename");
            if (download.intersects(openFile) || download.intersects(openFolder))
                problems << QStringLiteral("download button overlaps the actions");
            // The call to action keeps its full height.
            if (download.height() < 44)
                problems << QStringLiteral("download button squashed to %1").arg(download.height());
            return problems;
        };
        QTRY_VERIFY2_WITH_TIMEOUT(checkFit().isEmpty(), qPrintable(checkFit().join('\n')), 2000);

        // The minimum size still fits the same completed state.
        window->setWidth(660);
        window->setHeight(560);
        QTest::qWait(150);

        // A screenshot for review when the test-only capture path is set;
        // taken before the last check so a failure still leaves evidence.
        if (const QString shot = qEnvironmentVariable("SMOWNLOAD_TEST_SCREENSHOT"); !shot.isEmpty())
            QVERIFY(window->grabWindow().save(shot));

        QTRY_VERIFY2_WITH_TIMEOUT(checkFit().isEmpty(), qPrintable(checkFit().join('\n')), 2000);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(SmownloadTests)
#include "smownload_tests.moc"
