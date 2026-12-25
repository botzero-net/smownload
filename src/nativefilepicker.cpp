// The Windows folder picker: IFileOpenDialog with FOS_PICKFOLDERS, the same
// dialog Explorer itself uses, so there is no non-native fallback.
#include "filepicker.h"

#ifdef Q_OS_WIN

#include <QDir>

#include <shobjidl.h>
#include <windows.h>

namespace {

class NativeFilePicker : public FilePicker {
public:
    using FilePicker::FilePicker;

    void pickFolder(const QString &current) override {
        IFileOpenDialog *dialog = nullptr;
        HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                                      IID_IFileOpenDialog, reinterpret_cast<void **>(&dialog));
        if (FAILED(hr) || !dialog) {
            emit failed(tr("Could not open the folder picker."));
            return;
        }

        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(reinterpret_cast<LPCWSTR>(tr("Choose Download Folder").utf16()));

        IShellItem *start = nullptr;
        const QString folder = QDir(current).exists() ? QDir::toNativeSeparators(current) : QString();
        if (!folder.isEmpty()
            && SUCCEEDED(SHCreateItemFromParsingName(reinterpret_cast<LPCWSTR>(folder.utf16()),
                                                   nullptr, IID_IShellItem,
                                                   reinterpret_cast<void **>(&start)))) {
            dialog->SetFolder(start);
            start->Release();
        }

        hr = dialog->Show(nullptr);
        if (SUCCEEDED(hr)) {
            IShellItem *result = nullptr;
            if (SUCCEEDED(dialog->GetResult(&result)) && result) {
                PWSTR path = nullptr;
                if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                    emit folderSelected(QDir::fromNativeSeparators(QString::fromWCharArray(path)));
                    CoTaskMemFree(path);
                }
                result->Release();
            }
        }
        dialog->Release();
        // A cancelled dialog (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) says nothing.
    }
};

} // namespace

FilePicker *createFilePicker(QObject *parent) {
    return new NativeFilePicker();
}

#endif
