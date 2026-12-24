// WindowsFolderPicker.cpp - Platform::PickFolder / PickPath on Windows: Explorer's "Select Folder", Open and Save As
// windows (IFileOpenDialog / IFileSaveDialog).
#include "Platform/Platform.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shobjidl.h>
#include <string>

namespace BE {
namespace Platform {

static std::wstring WidenPath(const std::string& s)
{
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    for (wchar_t& c : w) if (c == L'/') c = L'\\';
    return w;
}

static std::string NarrowPath(const wchar_t* w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return "";
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

PickResult PickPath(PickKind kind, const std::string& title, const std::string& startFolder, std::string& picked,
                    const std::string& filterName, const std::string& extension, const std::string& suggestedName)
{
    // (runs on a worker thread: COM is set up for this thread only)
    HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    PickResult result = PickResult::Unavailable;
    IFileDialog* dialog = nullptr;
    HRESULT made = kind == PickKind::SaveFile
        ? CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileSaveDialog, (void**)&dialog)
        : CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void**)&dialog);
    if (SUCCEEDED(made)) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        options |= FOS_FORCEFILESYSTEM;
        if (kind == PickKind::Folder) options |= FOS_PICKFOLDERS | FOS_PATHMUSTEXIST;
        else if (kind == PickKind::OpenFile) options |= FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST;
        else options |= FOS_OVERWRITEPROMPT;
        dialog->SetOptions(options);
        dialog->SetTitle(WidenPath(title).c_str());
        std::wstring filterLabel, filterSpec;
        if (kind != PickKind::Folder && !extension.empty()) {
            filterLabel = WidenPath(filterName.empty() ? extension : filterName);
            filterSpec = L"*" + WidenPath(extension);
            COMDLG_FILTERSPEC specs[2] = { { filterLabel.c_str(), filterSpec.c_str() }, { L"All files", L"*.*" } };
            dialog->SetFileTypes(2, specs);
            dialog->SetFileTypeIndex(1);
            std::wstring ext = WidenPath(extension[0] == '.' ? extension.substr(1) : extension);
            dialog->SetDefaultExtension(ext.c_str());
        }
        if (kind == PickKind::SaveFile && !suggestedName.empty()) dialog->SetFileName(WidenPath(suggestedName).c_str());
        if (!startFolder.empty()) {
            IShellItem* folder = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(WidenPath(startFolder).c_str(), nullptr, IID_IShellItem, (void**)&folder))) {
                dialog->SetFolder(folder);
                folder->Release();
            }
        }
        // the editor's window (still in front: the button was just clicked) owns the dialog, so it stays on top
        HRESULT shown = dialog->Show(GetForegroundWindow());
        if (SUCCEEDED(shown)) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    picked = NarrowPath(path);
                    CoTaskMemFree(path);
                    result = picked.empty() ? PickResult::Cancelled : PickResult::Picked;
                }
                item->Release();
            }
        } else {
            result = PickResult::Cancelled;                       // closed (ERROR_CANCELLED) or failed
        }
        dialog->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return result;
}

PickResult PickFolder(const std::string& title, const std::string& startFolder, std::string& picked)
{
    return PickPath(PickKind::Folder, title, startFolder, picked);
}

} // namespace Platform
} // namespace BE
