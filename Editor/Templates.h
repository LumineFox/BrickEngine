// Project templates in the editor: the built-in ones (Project::BuiltInTemplates) plus the user's own, which are
// plain project zips in the user templates folder (UserConfigDirectory()/Templates/*.zip). Anyone can share a
// template: File > Save as Template... zips a project, and New Project > Add template... copies a zip into that
// folder (dropping zips there by hand works too).
#pragma once
#include "Project/Project.h"
#include <string>
#include <vector>

namespace BE {
namespace Templates {

struct Template {
    Project::TemplateInfo info;
    std::string zip;               // a user template: its .zip ("" = built in)
    bool newerEngine = false;      // made with a newer engine than this editor
    bool ownSettings = false;      // brings its own Project.brick (its settings win over the launcher's)
    bool usable = true;            // false: the zip isn't a project
};

std::string           UserDirectory();             // where user template zips live (made when needed)
std::vector<Template> All();                       // built-in first, then the user's, by name

// Unpacks a user template into a scratch folder (the built-in ones are already folders). Returns its folder.
bool Prepare(const Template& t, std::string& folder, std::string& error);

// Copies a zip into the user templates folder after checking it looks like a project. added: its new path.
bool Add(const std::string& zipPath, std::string& added, std::string& error);
bool Remove(const Template& t, std::string& error);  // user templates only (deletes the zip)

// File > Save as Template...: zips the project folder without tmp/, Builds/, Log/, Backups/ and key files, with a
// Template.json (name, description, this engine's version). TemplatePreview.png in the project folder, if there is
// one, becomes the card's picture.
bool SaveProject(const std::string& projectDir, const std::string& zipPath, const std::string& name,
                 const std::string& description, std::string& error);
// The files SaveProject leaves out (relative path, '/'-separated)
bool LeftOutOfTemplate(const std::string& relativePath);

} // namespace Templates
} // namespace BE
