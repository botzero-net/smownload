#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <memory>

class QEventLoopLocker;
class FilePicker;
class QNetworkAccessManager;
class QNetworkReply;

// The app's one job: download a public video link with yt-dlp. One download
// at a time; starting again replaces the previous result.
class Backend : public QObject {
    Q_OBJECT
    // idle, starting, downloading, processing, cancelling, done, cancelled, error
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    // -1 while the amount is indeterminate, 0-100 during the download.
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString detail READ detail NOTIFY detailChanged)
    Q_PROPERTY(QString outputPath READ outputPath NOTIFY outputPathChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY folderChanged)
    // idle, checking, current, available, none, error
    Q_PROPERTY(QString updateStatus READ updateStatus NOTIFY updateStatusChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY updateStatusChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY updateStatusChanged)
    // Folder picker failures, kept apart from the download's detail.
    Q_PROPERTY(QString pickerError READ pickerError NOTIFY pickerErrorChanged)

public:
    // yt-dlp, ffmpeg, ffprobe and the JavaScript runtime YouTube needs.
    struct Tools {
        QString ytdlp;
        QString ffmpegDir;
        QString jsRuntime;   // absolute path, or empty
        QString jsKind;      // "node" or "deno"
        QString error;       // why a download can't start, empty when ready
    };

    explicit Backend(QObject *parent = nullptr);
    // Tests inject tool paths and a fake folder picker.
    Backend(const Tools &tools, FilePicker *picker, QObject *parent = nullptr);
    ~Backend() override;

    QString status() const { return m_status; }
    bool busy() const;
    QString title() const { return m_title; }
    double progress() const { return m_progress; }
    QString detail() const { return m_detail; }
    QString outputPath() const { return m_outputPath; }
    QString folder() const { return m_folder; }
    QString updateStatus() const { return m_updateStatus; }
    bool checking() const { return m_updateStatus == QLatin1String("checking"); }
    QString latestVersion() const { return m_latestVersion; }
    QString pickerError() const { return m_pickerError; }

    // The GUI remembers the folder once a download starts from it; the CLI
    // and tests never write settings.
    void setPersistFolder(bool persist) { m_persistFolder = persist; }

    static Tools resolveTools(const QString &applicationDir);
    static QStringList qualities();
    // "" when the link is a supported public video URL, else why not.
    static QString linkError(const QString &link);
    // Builds the yt-dlp argument list; the tests replay it verbatim.
    static QStringList downloadArgs(const Tools &tools, const QString &quality,
                                    const QString &folder, const QString &link);
    // "v1.2.3" / "1.2.3": negative when a<b, 0 equal, positive a>b.
    static int compareVersions(const QString &a, const QString &b);
    // The digits of a strict v?X.Y.Z release tag, "" otherwise.
    static QString releaseVersion(const QString &tag);
    static QString defaultFolder();

    Q_INVOKABLE bool start(const QString &link, const QString &quality, const QString &folder);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE void chooseFolder(const QString &current);
    Q_INVOKABLE void openFolder();              // the result's folder
    Q_INVOKABLE void openFile();                // a successful local media file only
    Q_INVOKABLE void openRelease();             // the releases page, on click only
    Q_INVOKABLE void clearPickerError();

signals:
    void statusChanged();
    void titleChanged();
    void progressChanged();
    void detailChanged();
    void outputPathChanged();
    void folderChanged();
    void updateStatusChanged();
    void finished(bool success);
    void folderSelected(const QString &path);
    void pickerErrorChanged();

private:
    void setStatus(const QString &status);
    void setDetail(const QString &detail);
    void setProgress(double progress);
    void setFolder(const QString &folder);
    void setUpdateStatus(const QString &status, const QString &latest = {});
    void fail(const QString &detail);
    void handleLine(const QString &line);
    static QString decodeJson(const QString &payload);
    static QString hostMatch(const QString &host);
    void wirePicker();

    Tools m_tools;
    FilePicker *m_picker = nullptr;
    bool m_persistFolder = false;

    QProcess m_process;
    std::unique_ptr<QEventLoopLocker> m_locker;
    QByteArray m_stdoutBuffer;
    QByteArray m_stderr;
    bool m_cancelled = false;
    QString m_status = QStringLiteral("idle");
    QString m_title;
    double m_progress = -1;
    QString m_detail;
    QString m_outputPath;
    QString m_folder;
    QString m_activeFolder;
    QString m_pickerError;

    QNetworkAccessManager *m_network = nullptr;
    QNetworkReply *m_releaseReply = nullptr;
    QString m_updateStatus = QStringLiteral("idle");
    QString m_latestVersion;
};
