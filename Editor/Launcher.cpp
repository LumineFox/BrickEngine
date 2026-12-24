#include "Launcher.h"
#include "Docs.h"
#include "InspectorReflector.h"
#include "Project/Project.h"
#include "Graphics/Assets.h"
#include "Graphics/Texture.h"
#include "Project/ProjectVersion.h"
#include "Platform/Platform.h"
#include "Core/Files.h"
#include "imgui.h"
#include <filesystem>
#include <unordered_map>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace fs = std::filesystem;

namespace BE {

namespace {
    // What the list shows about a project (read from its Project.brick, re-read when the file changes)
    struct ProjectInfo {
        fs::file_time_type time {};
        bool ok = false;
        std::string product, api, display, lastOpened;
        bool luaFull = false;
    };
    std::unordered_map<std::string, ProjectInfo> g_info;

    std::string Ago(fs::file_time_type t)
    {
        using namespace std::chrono;
        auto age = duration_cast<seconds>(fs::file_time_type::clock::now() - t).count();
        if (age < 60) return "just now";
        if (age < 3600) return std::to_string(age / 60) + " min ago";
        if (age < 86400) return std::to_string(age / 3600) + " h ago";
        if (age < 86400 * 60) return std::to_string(age / 86400) + " days ago";
        return std::to_string(age / (86400 * 30)) + " months ago";
    }

    const ProjectInfo& InfoFor(const std::string& dir)
    {
        ProjectInfo& info = g_info[dir];
        std::error_code ec;
        fs::path file = fs::path(dir) / "Project.brick";
        auto t = fs::last_write_time(file, ec);
        if (ec) { info.ok = false; return info; }
        if (info.ok && info.time == t) return info;
        ProjectSettings s;
        info.ok = s.Load(file.string());
        info.time = t;
        info.product = s.productName;
        info.api = s.graphicsApi == GraphicsAPI::Vulkan ? "Vulkan" : "OpenGL";
        info.display = s.linuxDisplay == LinuxDisplay::Wayland ? "Wayland" : "X11";
        info.luaFull = s.luaSystemAccess;
        // "last opened": the newest session log
        fs::file_time_type newest = fs::file_time_type::min();
        for (auto& e : fs::directory_iterator(fs::path(dir) / "Log", ec))
            if (e.path().extension() == ".log") newest = std::max(newest, e.last_write_time(ec));
        info.lastOpened = newest == fs::file_time_type::min() ? "never opened" : "opened " + Ago(newest);
        return info;
    }

    bool Contains(const std::string& text, const char* needle)
    {
        if (!needle[0]) return true;
        std::string a = text, b = needle;
        std::transform(a.begin(), a.end(), a.begin(), ::tolower);
        std::transform(b.begin(), b.end(), b.begin(), ::tolower);
        return a.find(b) != std::string::npos;
    }

    float Em(float x) { return x * ImGui::GetFontSize() / 15.0f; }
}

void Launcher::SelectProject(const std::string& path)
{
    m_selected = path;
    m_selectedSettings = ProjectSettings();
    m_selectedSettings.Load((fs::path(path) / "Project.brick").string());
    m_saved.clear();
    m_tab = 2;
    m_forceTab = 3;   // ImGui switches tabs a frame later
}

bool Launcher::DrawSettingsPages(ProjectSettings& s, int& category)
{
    const bool onLinux = std::strcmp(Platform::Name(), "Linux") == 0;
    const char* categories[] = { "General", "Graphics", "Memory", "Physics", "Scripting",
                                 onLinux ? "Linux (this PC)" : "Linux", onLinux ? "Windows" : "Windows (this PC)", "Android" };
    ImGui::BeginChild("##cats", ImVec2(Em(140), 0), ImGuiChildFlags_Borders);
    for (int i = 0; i < 8; ++i)
        if (ImGui::Selectable(categories[i], category == i)) category = i;
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##page");
    ImGui::SeparatorText(categories[category]);
    InspectorReflector r(nullptr, nullptr);
    r.Begin("##launcherSettings");
    switch (category) {
        case 0: s.ReflectGeneral(r); break;
        case 1: s.ReflectGraphics(r); break;
        case 2: s.ReflectMemory(r); break;
        case 3: s.ReflectPhysics(r); break;
        case 4: s.ReflectScripting(r); break;
        case 5: s.ReflectLinux(r); break;
        case 6: s.ReflectWindows(r); break;
        case 7: s.ReflectAndroid(r); break;
    }
    r.End();
    ImGui::EndChild();
    return r.changed;
}

void Launcher::DrawProjectList(bool& chosen)
{
    ImGui::SeparatorText("Projects");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", "Search projects...", m_search, sizeof(m_search));
    ImGui::Spacing();

    auto recent = Project::RecentProjects();
    if (recent.empty()) ImGui::TextDisabled("No projects yet - create one on the right.");
    ImGui::BeginChild("##list");
    for (const std::string& path : recent) {
        bool exists = Project::IsProjectFolder(path);
        std::string name = fs::path(path).filename().string();
        const ProjectInfo* info = exists ? &InfoFor(path) : nullptr;
        if (!Contains(name + " " + path + " " + (info ? info->product : ""), m_search)) continue;

        ImGui::PushID(path.c_str());
        bool selected = m_tab == 2 && m_selected == path;
        float rowH = ImGui::GetTextLineHeightWithSpacing() * 3.2f;
        ImVec2 start = ImGui::GetCursorScreenPos();
        if (!exists) ImGui::BeginDisabled();
        if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, rowH))) {
            if (ImGui::IsMouseDoubleClicked(0)) { chosenProject = path; chosen = true; }
            else SelectProject(path);
        }
        if (!exists) ImGui::EndDisabled();
        bool hovered = ImGui::IsItemHovered();

        // text over the row
        ImGui::SetCursorScreenPos(ImVec2(start.x + Em(8), start.y + Em(4)));
        ImGui::BeginGroup();
        ImGui::Text("%s", name.c_str());
        ImGui::TextDisabled("%s", path.c_str());
        if (!exists) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "Folder missing");
        else if (info && info->ok)
            ImGui::TextDisabled("%s  |  %s  |  %s%s%s", info->api.c_str(), info->display.c_str(), info->lastOpened.c_str(),
                                Project::IsTrusted(path) ? "" : "  |  not trusted yet", info->luaFull ? "  |  Lua full access" : "");
        ImGui::EndGroup();

        // buttons on the right
        float bw = Em(70);
        ImGui::SetCursorScreenPos(ImVec2(start.x + ImGui::GetContentRegionAvail().x - bw * (exists ? 3.2f : 1.1f), start.y + rowH * 0.3f));
        if (exists) {
            if (ImGui::Button("Open", ImVec2(bw, 0))) { chosenProject = path; chosen = true; }
            ImGui::SameLine();
            if (ImGui::Button("Settings", ImVec2(bw, 0))) SelectProject(path);
            ImGui::SameLine();
        }
        if (ImGui::Button(exists ? "..." : "Remove", ImVec2(exists ? bw * 0.8f : bw, 0))) {
            if (exists) ImGui::OpenPopup("more");
            else Project::RemoveRecent(path);
        }
        if (ImGui::BeginPopup("more")) {
            if (ImGui::MenuItem("Show in File Manager")) Platform::OpenExternally(path);
            if (ImGui::MenuItem("Remove from list (keeps the files)")) {
                Project::RemoveRecent(path);
                if (m_selected == path) { m_selected.clear(); m_tab = 0; }
            }
            ImGui::EndPopup();
        }
        (void)hovered;
        ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + rowH + Em(4)));
        ImGui::Separator();
        ImGui::PopID();
    }
    ImGui::EndChild();
}

// The settings for new projects are remembered between runs (user folder, NewProjectSettings.brick) - except what
// names one particular game: Product Name (made from the project name) and the Android package.
static std::string NewProjectSettingsPath() { return Platform::UserConfigDirectory() + "/NewProjectSettings.brick"; }

void Launcher::LoadNewProjectSettings()
{
    std::error_code ec;
    if (!fs::exists(NewProjectSettingsPath(), ec)) return;       // never saved yet: the engine's defaults
    m_newSettings.Load(NewProjectSettingsPath());
    m_newSettings.productName = ProjectSettings().productName;
    m_newSettings.androidPackage.clear();
}

void Launcher::SaveNewProjectSettings()
{
    ProjectSettings s = m_newSettings;
    s.productName = ProjectSettings().productName;
    s.androidPackage.clear();
    s.Save(NewProjectSettingsPath());
}

void Launcher::ReloadTemplates()
{
    std::string keep = m_templates.empty() ? m_newSettings.templateName : SelectedTemplate() ? SelectedTemplate()->info.id : "";
    m_templates = Templates::All();
    m_templatesLoaded = true;
    m_template = 0;
    for (size_t i = 0; i < m_templates.size(); ++i)
        if (m_templates[i].info.id == keep) { m_template = (int)i; break; }
    if (keep.empty() || (m_template == 0 && !m_templates.empty() && m_templates[0].info.id != keep))   // default: Baseplate
        for (size_t i = 0; i < m_templates.size(); ++i) if (m_templates[i].info.id == "Baseplate") { m_template = (int)i; break; }
}

const Templates::Template* Launcher::SelectedTemplate() const
{
    return m_template >= 0 && m_template < (int)m_templates.size() ? &m_templates[(size_t)m_template] : nullptr;
}

void Launcher::DrawTemplates()
{
    if (!m_templatesLoaded) ReloadTemplates();
    const float cardW = Em(190), picH = cardW * 9.0f / 16.0f, lineH = ImGui::GetFontSize() * 0.9f + Em(1);
    const float cardH = picH + ImGui::GetTextLineHeight() + lineH * 3.0f + Em(12);
    ImGui::BeginChild("##templates", ImVec2(0, cardH + ImGui::GetStyle().ScrollbarSize + Em(6)), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    int remove = -1;
    for (size_t i = 0; i < m_templates.size(); ++i) {
        const Templates::Template& t = m_templates[i];
        ImGui::PushID((int)i);
        if (i > 0) ImGui::SameLine();
        ImVec2 at = ImGui::GetCursorScreenPos();
        bool selected = (int)i == m_template;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (ImGui::InvisibleButton("##card", ImVec2(cardW, cardH)) && t.usable) {
            if (m_template != (int)i) m_newerOk = false;
            m_template = (int)i;
            m_newSettings.templateName = t.info.id;           // remembered with the other new-project settings
            SaveNewProjectSettings();
        }
        bool hovered = ImGui::IsItemHovered();
        if (!t.zip.empty() && ImGui::BeginPopupContextItem("##cardmenu")) {
            if (ImGui::MenuItem("Show in folder")) Platform::OpenExternally(Templates::UserDirectory());
            if (ImGui::MenuItem("Remove template")) remove = (int)i;
            ImGui::EndPopup();
        }
        if (hovered) ImGui::SetTooltip("%s%s", t.info.description.c_str(), t.zip.empty() ? "" : "\n\nRight-click: show in folder / remove");
        ImU32 frame = ImGui::GetColorU32(selected ? ImGuiCol_ButtonActive : hovered ? ImGuiCol_ButtonHovered : ImGuiCol_FrameBg);
        dl->AddRectFilled(at, ImVec2(at.x + cardW, at.y + cardH), ImGui::GetColorU32(ImGuiCol_ChildBg), Em(6));
        dl->AddRect(at, ImVec2(at.x + cardW, at.y + cardH), frame, Em(6), 0, selected ? 3.0f : 1.0f);
        ImVec2 p0(at.x + Em(6), at.y + Em(6)), p1(at.x + cardW - Em(6), at.y + Em(6) + picH - Em(8));
        Texture* tex = t.info.preview.empty() ? nullptr : Assets::GetTexture(t.info.preview);
        if (tex && tex->Id()) dl->AddImage((ImTextureID)(intptr_t)tex->Id(), p0, p1, ImVec2(0, 1), ImVec2(1, 0));
        else {
            dl->AddRectFilled(p0, p1, ImGui::GetColorU32(ImGuiCol_FrameBg), Em(4));
            std::string letterText = t.info.name.empty() ? std::string("?") : t.info.name.substr(0, 1);
            const char* letter = letterText.c_str();
            ImGui::SetWindowFontScale(2.4f);
            ImVec2 ls = ImGui::CalcTextSize(letter);
            ImGui::SetWindowFontScale(1.0f);
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 2.4f, ImVec2((p0.x + p1.x - ls.x) * 0.5f, (p0.y + p1.y - ls.y) * 0.5f),
                        ImGui::GetColorU32(ImGuiCol_TextDisabled), letter);
        }
        float ty = p1.y + Em(6);
        dl->AddText(ImVec2(p0.x, ty), ImGui::GetColorU32(t.usable ? ImGuiCol_Text : ImGuiCol_TextDisabled), t.info.name.c_str());
        const char* tag = !t.usable ? "not a project" : t.newerEngine ? "newer engine" : t.zip.empty() ? "built in" : "yours";
        ImVec2 tagSize = ImGui::CalcTextSize(tag);
        dl->AddText(ImVec2(p1.x - tagSize.x, ty), ImGui::GetColorU32(t.newerEngine || !t.usable ? ImVec4(1.0f, 0.7f, 0.3f, 1.0f) : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)), tag);
        // the description
        float descY = ty + ImGui::GetTextLineHeight() + Em(2);
        ImVec4 clip(p0.x, descY, p1.x, descY + lineH * 3.0f);          // three lines at most
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.9f, ImVec2(p0.x, descY),
                    ImGui::GetColorU32(ImGuiCol_TextDisabled), t.info.description.c_str(), nullptr, p1.x - p0.x, &clip);
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (remove >= 0) {
        std::string err;
        if (!Templates::Remove(m_templates[(size_t)remove], err)) m_error = "Remove template: " + err;
        ReloadTemplates();
    }

    if (m_addPicker.Button("Add template...", m_addPath, sizeof(m_addPath), "Add a template (a project .zip)")) {
        std::string added, err;
        if (Templates::Add(m_addPath, added, err)) {
            m_templates = Templates::All();
            for (size_t i = 0; i < m_templates.size(); ++i) if (m_templates[i].zip == added) { m_template = (int)i; m_newerOk = false; }
            m_error.clear();
        } else m_error = "Add template: " + err;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("A template is a project zip - from File > Save as Template..., or a project folder zipped by hand.\n"
                                                  "It's copied to %s", Templates::UserDirectory().c_str());
    ImGui::SameLine();
    if (ImGui::Button("Open templates folder")) Platform::OpenExternally(Templates::UserDirectory());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Zips dropped in here show up as templates");
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) ReloadTemplates();

    const Templates::Template* t = SelectedTemplate();
    if (!t) return;
    if (!t->zip.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.35f, 1.0f));
        ImGui::TextWrapped("Templates from other people can carry C++ and Lua code. The new project asks whether you trust it "
                           "before any of that code runs.");
        ImGui::PopStyleColor();
    }
    if (t->newerEngine) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.6f, 0.35f, 1.0f));
        ImGui::TextWrapped("Made with Brick Engine %s, newer than this editor (%s): parts of it may not work here.",
                           t->info.engine.c_str(), ProjectVersion::EngineVersion());
        ImGui::PopStyleColor();
        ImGui::Checkbox("Use it anyway", &m_newerOk);
    }
}

void Launcher::DrawNewProject(bool& chosen)
{
    ImGui::SeparatorText("Template");
    DrawTemplates();
    const Templates::Template* templ = SelectedTemplate();
    ImGui::SeparatorText("Project");

    ImGui::InputText("Name", m_name, sizeof(m_name));
    ImGui::InputText("Location", m_location, sizeof(m_location));
    ImGui::SameLine();
    m_locationPicker.Button("Browse...##location", m_location, sizeof(m_location), "Where to create the project");
    std::string problem = Files::CheckFileName(m_name);
    std::error_code ec;
    fs::path target = fs::path(m_location) / m_name;
    if (problem.empty() && fs::exists(target, ec) && !fs::is_empty(target, ec)) problem = "That folder already exists and isn't empty.";
    if (problem.empty() && !templ) problem = "Pick a template.";
    if (problem.empty() && templ && !templ->usable) problem = "That template isn't a Brick Engine project.";
    if (!problem.empty() && m_name[0]) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", problem.c_str());
    else ImGui::TextDisabled("Creates %s from %s", target.generic_string().c_str(), templ ? templ->info.name.c_str() : "?");

    ImGui::BeginDisabled(!problem.empty() || (templ && templ->newerEngine && !m_newerOk));
    if (ImGui::Button("Create Project", ImVec2(Em(180), 0)) && templ) {
        std::string dir, err, folder;
        if (m_newSettings.productName.empty() || m_newSettings.productName == ProjectSettings().productName) m_newSettings.productName = m_name;
        m_newSettings.templateName = templ->info.id;
        if (Templates::Prepare(*templ, folder, err) &&
            Project::Create(m_location, m_name, dir, err, &m_newSettings, folder, templ->info.id, /*trust*/ templ->zip.empty())) {
            chosenProject = dir; chosen = true; m_error.clear();
        }
        else m_error = err;
        SaveNewProjectSettings();                       // the next new project starts with these too
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Reset settings")) {
        std::string keep = m_newSettings.templateName;
        m_newSettings = ProjectSettings();
        m_newSettings.templateName = keep;
        SaveNewProjectSettings();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Back to the engine's defaults (for this and later new projects)");

    ImGui::Spacing();
    ImGui::SeparatorText("Settings for the new project");
    if (templ && templ->ownSettings)
        ImGui::TextWrapped("This template brings its own project settings, so it keeps them (with the new name). "
                           "The settings below are for templates without their own.");
    else if (templ && !templ->info.settings.empty())
        ImGui::TextWrapped("%s sets a few settings it needs on top of these (e.g. the VR template turns on Vulkan and Include VR Libraries).",
                           templ->info.name.c_str());
    ImGui::TextDisabled("Remembered for your next new projects (except Product Name and the Android package, which are per game). "
                        "Everything can be changed later in Edit > Project Settings.");
    ImGui::BeginChild("##newsettings", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (DrawSettingsPages(m_newSettings, m_newCategory)) SaveNewProjectSettings();
    ImGui::EndChild();
}

void Launcher::DrawOpenFolder(bool& chosen)
{
    ImGui::InputText("Folder", m_openPath, sizeof(m_openPath));
    ImGui::SameLine();
    m_openPicker.Button("Browse...##open", m_openPath, sizeof(m_openPath), "Open a project folder (the one with Project.brick)");
    bool ok = Project::IsProjectFolder(m_openPath);
    if (m_openPath[0] && !ok) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "No Project.brick in that folder.");
    else ImGui::TextDisabled("A folder that contains Project.brick (a project from git, a zip, another PC ...)");
    ImGui::BeginDisabled(!ok);
    if (ImGui::Button("Open", ImVec2(Em(140), 0))) { chosenProject = m_openPath; chosen = true; }
    ImGui::SameLine();
    if (ImGui::Button("Settings first", ImVec2(Em(140), 0))) {
        std::string dir = fs::absolute(m_openPath).lexically_normal().generic_string();
        SelectProject(dir);
    }
    ImGui::EndDisabled();
    ImGui::Spacing();
    ImGui::TextWrapped("A project from someone else asks whether you trust it before any of its code runs. "
                       "\"Settings first\" lets you look at and change its Project.brick without opening it.");
}

void Launcher::DrawSettingsOf(bool& chosen)
{
    if (m_selected.empty() || !Project::IsProjectFolder(m_selected)) {
        ImGui::TextDisabled("Pick a project on the left (Settings) to change its settings before opening it.");
        return;
    }
    ImGui::Text("%s", fs::path(m_selected).filename().string().c_str());
    ImGui::TextDisabled("%s", m_selected.c_str());
    if (ImGui::Button("Open", ImVec2(Em(140), 0))) { chosenProject = m_selected; chosen = true; }
    ImGui::SameLine();
    if (ImGui::Button("Reload from disk")) SelectProject(m_selected);
    if (!m_saved.empty() && ImGui::GetTime() - m_savedTime < 2.0) { ImGui::SameLine(); ImGui::TextDisabled("%s", m_saved.c_str()); }
    if (!Project::IsTrusted(m_selected)) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.35f, 1.0f));
        ImGui::TextWrapped("Not opened on this PC yet: opening it asks whether you trust it first. Changing settings here doesn't run any of its code.");
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    ImGui::BeginChild("##selsettings", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (DrawSettingsPages(m_selectedSettings, m_selectedCategory)) {
        if (m_selectedSettings.Save((fs::path(m_selected) / "Project.brick").string())) { m_saved = "Saved"; m_savedTime = ImGui::GetTime(); }
        g_info.erase(m_selected);
    }
    ImGui::EndChild();
}

bool Launcher::Draw()
{
    if (!m_init) {
        // Default: a "BrickProjects" folder next to the engine folder
        std::string def = (fs::path(Project::EngineDirectory()).parent_path() / "BrickProjects").generic_string();
        std::snprintf(m_location, sizeof(m_location), "%s", def.c_str());
        LoadNewProjectSettings();
        m_addPicker.ForFiles(Platform::PickKind::OpenFile, "Project templates (.zip)", ".zip");
        m_init = true;
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("##Launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking);
    bool chosen = false;

    ImGui::SetWindowFontScale(1.6f);
    ImGui::Text("Brick Engine");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + Em(8));
    ImGui::TextDisabled("Engine: %s  |  %s", Project::EngineDirectory().c_str(), Platform::Name());
    {   // top right: the documentation, in the web browser
        const char* label = "Documentation";
        float w = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - w);
        if (ImGui::Button(label)) { std::string err; if (!OpenDocumentation(err)) m_error = "Documentation: " + err; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("The scripting reference and guides, in your web browser");
    }
    ImGui::Separator();
    ImGui::Spacing();

    float left = ImGui::GetContentRegionAvail().x * 0.45f;
    ImGui::BeginChild("##projects", ImVec2(left, 0), ImGuiChildFlags_Borders);
    DrawProjectList(chosen);
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("##right", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (ImGui::BeginTabBar("##launcherTabs")) {
        auto tab = [&](const char* label, int id) {
            ImGuiTabItemFlags f = (m_tab == id && m_forceTab) ? ImGuiTabItemFlags_SetSelected : 0;
            bool open = ImGui::BeginTabItem(label, nullptr, f);
            if (open && !m_forceTab) m_tab = id;
            return open;
        };
        if (tab("New Project", 0))      { DrawNewProject(chosen); ImGui::EndTabItem(); }
        if (tab("Open Folder", 1))      { DrawOpenFolder(chosen); ImGui::EndTabItem(); }
        if (tab("Project Settings", 2)) { DrawSettingsOf(chosen); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    if (m_forceTab > 0) --m_forceTab;
    if (!m_error.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", m_error.c_str());
    }
    ImGui::EndChild();
    ImGui::End();
    return chosen;
}

} // namespace BE
