// Launcher.h - the project picker shown at startup (like Unity Hub).
//
//   left:   your projects (search, details, open / settings / show folder / remove)
//   right:  New Project (template, name, folder + its settings) | Open Folder | Project Settings
//           (edit a project's Project.brick before opening it: graphics API, display server ...)
#pragma once
#include "Project/ProjectSettings.h"
#include "FolderPicker.h"
#include "Templates.h"
#include <vector>
#include <string>
#include <memory>

namespace BE {

class Launcher {
public:
    // Draws the launcher. Returns true once a project folder was chosen
    // (created or opened) -> its path is in chosenProject.
    bool Draw();
    std::string chosenProject;

private:
    void DrawProjectList(bool& chosen);
    void DrawNewProject(bool& chosen);
    void DrawOpenFolder(bool& chosen);
    void DrawSettingsOf(bool& chosen);
    // the settings pages (same as Edit > Project Settings); true if something changed
    bool DrawSettingsPages(ProjectSettings& s, int& category);
    void SelectProject(const std::string& path);
    void LoadNewProjectSettings();         // remembered between runs (user folder)
    void SaveNewProjectSettings();
    void DrawTemplates();                  // the template cards (New Project)
    void ReloadTemplates();
    const Templates::Template* SelectedTemplate() const;

    char m_name[128] = "MyGame";
    char m_location[1024] = "";
    char m_openPath[1024] = "";
    FolderPicker m_locationPicker, m_openPicker;   // the Browse... buttons
    char m_search[128] = "";
    std::string m_error;
    bool m_init = false;
    int  m_tab = 0;                       // 0 new, 1 open folder, 2 settings of the selected project
    int  m_forceTab = 0;                  // frames left of switching tabs from code (Settings button)

    std::vector<Templates::Template> m_templates;   // built-in + the user's (New Project)
    bool m_templatesLoaded = false;
    int  m_template = 0;                  // the selected card
    bool m_newerOk = false;               // "use it anyway" for a template from a newer engine
    char m_addPath[1024] = "";
    FolderPicker m_addPicker;             // Add template... (a .zip)

    ProjectSettings m_newSettings;        // what a new project starts with
    int m_newCategory = 0;

    std::string m_selected;               // project whose settings are shown
    ProjectSettings m_selectedSettings;
    int m_selectedCategory = 0;
    std::string m_saved;                  // "Saved" note
    double m_savedTime = 0;
};

} // namespace BE
