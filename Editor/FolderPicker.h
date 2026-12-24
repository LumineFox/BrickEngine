// =============================================================================
//  FolderPicker.h  -  a "Browse..." button for a folder (or file: ForFiles) path field.
//
//  Opens the system's own folder dialog (Windows: Explorer's "Select Folder"; Linux: the desktop's picker,
//  see Platform::PickFolder) on a worker thread, so the editor keeps drawing while it's open. A desktop
//  without such a dialog gets the editor's own small folder browser instead.
//
//      ImGui::InputText("Location", buf, sizeof(buf));
//      ImGui::SameLine();
//      if (m_locationPicker.Button("Browse...##location", buf, sizeof(buf), "Where to create the project")) ...
// =============================================================================
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include "Platform/Platform.h"

namespace BE {

class FolderPicker {
public:
    // Picks a file instead of a folder: OpenFile (an existing one) or SaveFile (a new name). extension: ".zip"
    void ForFiles(Platform::PickKind kind, const char* filterName, const char* extension, const char* suggestedName = "")
    { m_kind = kind; m_filterName = filterName; m_ext = extension; m_suggested = suggestedName; }
    void SetSuggestedName(const std::string& name) { m_suggested = name; }
    // Draws the button (and the editor's own browser when needed). True on the frame a folder was picked -
    // it's already written into `buf`.
    bool Button(const char* label, char* buf, size_t size, const char* title);
private:
    struct Job {                                  // shared with the worker thread (it may outlive this picker)
        std::atomic<int> state { 0 };             // 1 waiting, 2 picked, 3 cancelled, 4 no system dialog
        std::string picked;
    };
    std::shared_ptr<Job> m_job;
    bool m_builtInOpen = false;                   // the editor's own browser
    std::string m_dir, m_title, m_popupId;
    char m_pathEdit[1024] = "";
    std::vector<std::string> m_entries;           // sub-folders of m_dir
    std::vector<std::string> m_files;             // files in m_dir with the extension (file modes)
    Platform::PickKind m_kind = Platform::PickKind::Folder;
    std::string m_filterName, m_ext, m_suggested;
    char m_fileName[256] = "";
    void List(const std::string& dir);
    bool DrawBuiltIn(char* buf, size_t size);
};

// The folder to start a dialog in: `path` if it's a folder, else its nearest existing parent, else home.
std::string StartFolderFor(const std::string& path);

} // namespace BE
