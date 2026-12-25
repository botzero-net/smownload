// Headless commands so agents (and scripts) can drive the downloader without
// a display: `smownload download URL [options]`, `smownload skill install`,
// `--help`, `--version`. They share the GUI's Backend and write no settings.
#include "cli.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QJsonObject>
#include <QTextStream>

#include "backend.h"

namespace {

void out(const QString &line) {
    QTextStream(stdout) << line << '\n';
}

void err(const QString &line) {
    QTextStream(stderr) << line << '\n';
}

void usage() {
    out(QStringLiteral(
        "smownload — download videos from YouTube and other public sites\n"
        "\n"
        "Usage:\n"
        "  smownload                          Open the window\n"
        "  smownload download URL [options]   Download a video without a display\n"
        "  smownload skill install [--json]   Install the bundled agent skill\n"
        "  smownload --help                   Show this help\n"
        "  smownload --version                Show the version\n"
        "\n"
        "Download options:\n"
        "  --quality best|2160|1080|720|mp3   What to fetch (default: best)\n"
        "  --output DIR                       Where to save it (default: ~/Downloads)\n"
        "  --json                             Print the result as JSON\n"
        "\n"
        "Only public, authorized downloads: playlists, channels and private or\n"
        "login-only media are out of scope."));
}

int download(const QStringList &arguments) {
    QString url, quality = QStringLiteral("best"), folder;
    bool json = false;
    for (int i = 0; i < arguments.size(); ++i) {
        const QString &arg = arguments[i];
        if (arg == QLatin1String("--json")) {
            json = true;
        } else if (arg == QLatin1String("--quality") && i + 1 < arguments.size()) {
            quality = arguments[++i];
        } else if (arg == QLatin1String("--output") && i + 1 < arguments.size()) {
            folder = arguments[++i];
        } else if (arg.startsWith(QLatin1String("--"))) {
            err(QStringLiteral("Unknown option: %1").arg(arg));
            return 1;
        } else if (url.isEmpty()) {
            url = arg;
        } else {
            err(QStringLiteral("Unexpected argument: %1").arg(arg));
            return 1;
        }
    }
    if (url.isEmpty()) {
        err(QStringLiteral("download needs a URL."));
        return 1;
    }
    if (!Backend::qualities().contains(quality)) {
        err(QStringLiteral("Unknown quality: %1").arg(quality));
        return 1;
    }
    if (folder.isEmpty())
        folder = Backend::defaultFolder();

    Backend::Tools tools = Backend::resolveTools(QCoreApplication::applicationDirPath());
    Backend backend(tools, nullptr);
    int result = 1;
    QEventLoop loop;
    QObject::connect(&backend, &Backend::finished, &loop, [&](bool success) {
        result = success ? 0 : 1;
        if (success) {
            if (json) {
                out(QString::fromUtf8(QJsonDocument(QJsonObject{
                    {QStringLiteral("path"), backend.outputPath()},
                    {QStringLiteral("title"), backend.title()},
                }).toJson(QJsonDocument::Compact)));
            } else {
                out(backend.outputPath());
            }
        } else {
            err(backend.detail());
        }
        loop.quit();
    });
    // start() emits finished() itself when it rejects the inputs, so a false
    // return (or an already-idle backend) has already been reported.
    if (!backend.start(url, quality, folder) || !backend.busy())
        return result;
    loop.exec();
    return result;
}

int skillInstall(bool json) {
    QFile bundled(QStringLiteral(":/skill/SKILL.md"));
    if (!bundled.open(QIODevice::ReadOnly)) {
        err(QStringLiteral("The bundled skill is missing."));
        return 1;
    }
    const QByteArray content = bundled.readAll();

    const QString dirPath = QDir::homePath() + QStringLiteral("/.agents/skills/smownload");
    const QString path = dirPath + QStringLiteral("/SKILL.md");
    QFile existing(path);
    if (existing.exists() && (!existing.open(QIODevice::ReadOnly)
        || existing.readAll() != content)) {
        err(QStringLiteral("Refusing to overwrite a different %1").arg(path));
        return 1;
    }
    if (!existing.exists() || existing.size() != content.size()) {
        if (!QDir().mkpath(dirPath)) {
            err(QStringLiteral("Can't create %1").arg(dirPath));
            return 1;
        }
        QSaveFile file(path);
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()
            || !file.commit()) {
            err(QStringLiteral("Can't write %1").arg(path));
            return 1;
        }
    }
    if (json) {
        out(QString::fromUtf8(QJsonDocument(QJsonObject{
            {QStringLiteral("name"), QStringLiteral("smownload")},
            {QStringLiteral("path"), path},
        }).toJson(QJsonDocument::Compact)));
    } else {
        out(QStringLiteral("Installed %1").arg(path));
    }
    return 0;
}

} // namespace

int runCliCommand(QCoreApplication &app, const QStringList &arguments) {
    Q_UNUSED(app);
    if (arguments.isEmpty())
        return -1;
    const QString command = arguments.first();
    if (command == QLatin1String("--help") || command == QLatin1String("-h")) {
        usage();
        return 0;
    }
    if (command == QLatin1String("--version") || command == QLatin1String("-v")
        || command == QLatin1String("-V")) {
        out(QStringLiteral("smownload %1").arg(QStringLiteral(SMOWNLOAD_VERSION)));
        return 0;
    }
    if (command == QLatin1String("download"))
        return download(arguments.mid(1));
    if (command == QLatin1String("skill")) {
        const QStringList rest = arguments.mid(1);
        if (rest.value(0) == QLatin1String("install"))
            return skillInstall(rest.contains(QStringLiteral("--json")));
        err(QStringLiteral("Unknown skill command."));
        return 1;
    }
    // A bare URL isn't a command; unknown words mean the GUI either way.
    return -1;
}
