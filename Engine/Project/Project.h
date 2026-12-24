// =============================================================================
//  Project.h  -  Creating and opening projects.
//
//  The ENGINE (this Gameengine folder: editor, core, build rules) is installed
//  once.  Each GAME is a project folder somewhere else:
//
//      MyGame/
//        Assets/        scenes, models, textures, C++ scripts
//        Shaders/       GLSL shaders (+ Include/ files they share)
//        Plugins/       component code (Mesh Renderer, Material, Camera, physics ...)
//        Log/           Editor_<date>_<time>.log  (+ _crash.txt / dump on a crash)
//        tmp/           compiled Plugins + scripts, scene backups, editor layout
//        Project.brick  project settings (open this folder in the editor)
// =============================================================================
#pragma once
#include <string>
#include <vector>

namespace BE {
struct ProjectSettings;
namespace Project {
    // Where the engine is installed (folder of the BrickEditor executable)
    void               SetEngineDirectory(const std::string& dir);
    const std::string& EngineDirectory();
    // ---- Templates ----
    // A template is a project folder that new projects are copied from. The built-in ones (Templates/Baseplate,
    // Showcase, VRInteractionLab) are built into the editor and unpacked on first use to Templates/ next to the
    // editor (or, if that folder isn't writable, to UserConfigDirectory()/Templates). A newer editor with changed
    // templates moves the old folders aside (<Name>.old-<date>) and unpacks its own. Each has a Template.json:
    //   { "name", "description", "preview": "TemplatePreview.png", "engine": "1.1.0", "order": 1,
    //     "settings": { ...Project.brick entries the template needs... } }
    struct TemplateInfo {
        std::string id;            // folder name ("Baseplate"); for a user template, its zip's name
        std::string name, description;
        std::string preview;       // full path of the picture, "" = none
        std::string engine;        // the engine version it was made with ("" = unknown)
        std::string folder;        // the template's files
        std::string settings;      // Template.json "settings" (JSON text), "" = none
        int  order = 100;
        bool builtIn = false;
    };
    std::string               BuiltInTemplatesDirectory();
    std::vector<TemplateInfo> BuiltInTemplates();
    bool                      ReadTemplateInfo(const std::string& folder, TemplateInfo& info);
    // A built-in template's folder by id; "" or unknown = Showcase (the template with every engine part).
    std::string               TemplateDirectory(const std::string& id = "");
    // The template the open project was made from (Project.brick's Template), for "update project files".
    std::string               ProjectTemplateDirectory();
    const unsigned char* EmbeddedTemplate(size_t& size);   // the built-in copies (a tar archive)

    bool IsProjectFolder(const std::string& dir);

    // Makes <parentDir>/<name> from a template. Returns the new folder.
    // settings: the new project's Project.brick (from the launcher); nullptr = defaults. A template with its own
    //   Project.brick (made from a project) keeps its settings instead.
    // templateDir: the template's files ("" = the built-in one named templateName, or settings->templateName)
    // trust: projects from your own engine's templates are trusted; one from someone else's template is not.
    bool Create(const std::string& parentDir, const std::string& name, std::string& outDir, std::string& error,
                const ProjectSettings* settings = nullptr, const std::string& templateDir = "",
                const std::string& templateName = "", bool trust = true);

    // Switches the working directory to the project, loads Project.brick,
    // starts the session log in Log/ and installs crash reporting.
    bool Open(const std::string& dir, std::string& error);

    // A built game: no project folder. The "project folder" is the player's save folder
    // (<user config>/Saves/<game>): logs, save files and anything scripts write go there, while the
    // game's own files come from its archive. Trusted (it's the game you chose to run).
    bool OpenGame(const std::string& gameName, std::string& error);

    bool               IsOpen();
    const std::string& Directory();
    std::string        Name();

    // ---- Trust ----
    // A project contains code (C++ Plugins, Lua scripts) that runs as soon as it's loaded, so a
    // project from someone else is only loaded after you say you trust it (like VS Code / Unity).
    // Projects you create here, and the ones you had opened before this check existed, are trusted.
    bool IsTrusted(const std::string& dir);
    void Trust(const std::string& dir);
    bool Trusted();          // the open project
    void TrustCurrent();

    std::vector<std::string> RecentProjects();
    void AddRecent(const std::string& dir);
    void RemoveRecent(const std::string& dir);
}
}
