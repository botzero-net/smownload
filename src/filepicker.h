#pragma once

#include <QObject>
#include <QString>

// The "Browse…" dialog behind the backend: the XDG portal on Linux, the
// native IFileOpenDialog on Windows, a fake in tests.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~FilePicker() = default;

    // Ask for a directory, showing current when the dialog supports it.
    virtual void pickFolder(const QString &current) = 0;

signals:
    void folderSelected(const QString &path);
    void failed(const QString &message);
};

// The picker for this platform.
FilePicker *createFilePicker(QObject *parent = nullptr);
