// FolderPicker.cpp - see FolderPicker.h.
#include "FolderPicker.h"
#include "Platform/Platform.h"
#include "imgui.h"
#include <filesystem>
#include <thread>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace BE {
namespace fs = std::filesystem;

static std::string HomeFolder()
{
#if defined(_WIN32)
    const char* h = getenv("USERPROFILE");
#else
    const char* h = getenv("HOME");
#endif
    return h && *h ? std::string(h) : fs::current_path().string();
}

std::string StartFolderFor(const std::string& path)
{
    std::error_code ec;
    if (!path.empty()) {
        fs::path p = fs::absolute(path, ec);
        for (int i = 0; i < 64 && !p.empty(); ++i) {
            if (fs::is_directory(p, ec)) return p.lexically_normal().string();
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
    }
    return HomeFolder();
}

bool FolderPicker::Button(const char* label, char* buf, size_t size, const char* title)
{
    bool picked = false;
    const bool waiting = m_job && m_job->state == 1;
    ImGui::BeginDisabled(waiting || m_builtInOpen);
    if (ImGui::Button(waiting ? "Choosing..." : label)) {
        m_title = title;
        m_popupId = std::string(title) + "##builtInFolderBrowser";
        auto job = std::make_shared<Job>();
        job->state = 1;
        m_job = job;
        std::string titleCopy = title, start = StartFolderFor(buf), filterName = m_filterName, ext = m_ext, suggested = m_suggested;
        Platform::PickKind kind = m_kind;
        std::thread([job, titleCopy, start, kind, filterName, ext, suggested] {
            std::string out;
            Platform::PickResult r = Platform::PickPath(kind, titleCopy, start, out, filterName, ext, suggested);
            job->picked = out;
            job->state = r == Platform::PickResult::Picked ? 2 : r == Platform::PickResult::Cancelled ? 3 : 4;
        }).detach();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(waiting ? "The window is open (it may be behind this one)"
                                  : m_kind == Platform::PickKind::Folder ? "Pick the folder in a window" : "Pick the file in a window");

    if (m_job && m_job->state >= 2) {
        int state = m_job->state;
        if (state == 2) {
            std::snprintf(buf, size, "%s", fs::path(m_job->picked).generic_string().c_str());
            picked = true;
        } else if (state == 4) {                       // no system dialog here: the editor's own browser
            List(StartFolderFor(buf));
            std::snprintf(m_fileName, sizeof(m_fileName), "%s", m_suggested.c_str());
            m_builtInOpen = true;
            ImGui::OpenPopup(m_popupId.c_str());
        }
        m_job.reset();
    }
    if (m_builtInOpen) picked |= DrawBuiltIn(buf, size);
    return picked;
}

void FolderPicker::List(const std::string& dir)
{
    m_dir = fs::path(dir).lexically_normal().string();
    std::snprintf(m_pathEdit, sizeof(m_pathEdit), "%s", fs::path(m_dir).generic_string().c_str());
    m_entries.clear();
    m_files.clear();
    std::error_code ec;
    for (auto it = fs::directory_iterator(m_dir, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (name.empty() || name[0] == '.') continue;         // hidden folders
        std::error_code e2;
        if (it->is_directory(e2)) m_entries.push_back(name);
        else if (m_kind != Platform::PickKind::Folder && it->is_regular_file(e2)) {
            std::string ext = it->path().extension().string();
            for (char& c : ext) c = (char)tolower((unsigned char)c);
            if (m_ext.empty() || ext == m_ext) m_files.push_back(name);
        }
    }
    std::sort(m_files.begin(), m_files.end());
    std::sort(m_entries.begin(), m_entries.end(), [](const std::string& a, const std::string& b) {
        std::string x = a, y = b;
        for (char& c : x) c = (char)tolower((unsigned char)c);
        for (char& c : y) c = (char)tolower((unsigned char)c);
        return x < y;
    });
}

// The editor's own folder browser (a desktop with no folder dialog): folders only, Up / Home, type a path
bool FolderPicker::DrawBuiltIn(char* buf, size_t size)
{
    bool picked = false;
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 36, ImGui::GetFontSize() * 28), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(m_popupId.c_str(), &m_builtInOpen)) { if (!ImGui::IsPopupOpen(m_popupId.c_str())) m_builtInOpen = false; return false; }
    if (ImGui::Button("Up")) List(fs::path(m_dir).parent_path().string());
    ImGui::SameLine();
    if (ImGui::Button("Home")) List(HomeFolder());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##path", m_pathEdit, sizeof(m_pathEdit), ImGuiInputTextFlags_EnterReturnsTrue)) {
        std::error_code ec;
        if (fs::is_directory(m_pathEdit, ec)) List(m_pathEdit);
    }
    float footer = ImGui::GetFrameHeightWithSpacing() * 1.4f;
    ImGui::BeginChild("##folders", ImVec2(0, -footer), ImGuiChildFlags_Borders);
    std::string enter;
    for (const std::string& name : m_entries)
        if (ImGui::Selectable((name + "/").c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) ) enter = name;
    std::string chosenFile;
    for (const std::string& name : m_files)
        if (ImGui::Selectable(name.c_str(), name == m_fileName, ImGuiSelectableFlags_AllowDoubleClick)) {
            std::snprintf(m_fileName, sizeof(m_fileName), "%s", name.c_str());
            if (ImGui::IsMouseDoubleClicked(0)) chosenFile = name;
        }
    if (m_entries.empty() && m_files.empty()) ImGui::TextDisabled(m_kind == Platform::PickKind::Folder ? "(no folders in here)" : "(nothing to pick in here)");
    ImGui::EndChild();
    if (!enter.empty()) List((fs::path(m_dir) / enter).string());
    if (m_kind != Platform::PickKind::Folder) {                 // files: a name, then Open / Save
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
        bool enterPressed = ImGui::InputText("##file", m_fileName, sizeof(m_fileName), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        bool save = m_kind == Platform::PickKind::SaveFile;
        bool exists = m_fileName[0] && fs::is_regular_file(fs::path(m_dir) / m_fileName);
        ImGui::BeginDisabled(!m_fileName[0] || (!save && !exists));
        if (ImGui::Button(save ? "Save" : "Open") || enterPressed || !chosenFile.empty()) {
            std::string name = chosenFile.empty() ? std::string(m_fileName) : chosenFile;
            if (save && !m_ext.empty() && fs::path(name).extension().string() != m_ext) name += m_ext;
            if (!name.empty() && (save || fs::is_regular_file(fs::path(m_dir) / name))) {
                std::snprintf(buf, size, "%s", (fs::path(m_dir) / name).generic_string().c_str());
                picked = true;
                m_builtInOpen = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) { m_builtInOpen = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
        return picked;
    }
    if (ImGui::Button("Use this folder")) {
        std::snprintf(buf, size, "%s", fs::path(m_dir).generic_string().c_str());
        picked = true;
        m_builtInOpen = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) { m_builtInOpen = false; ImGui::CloseCurrentPopup(); }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", fs::path(m_dir).generic_string().c_str());
    ImGui::EndPopup();
    return picked;
}

} // namespace BE
