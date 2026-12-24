// Project window: browse Assets/ and Plugins/, create scripts / shaders / scenes,
// drag files into the Scene, Hierarchy or Inspector fields.
#include "EditorApp.h"
#include "Core/Files.h"
#include "Core/JsonReflect.h"
#include "Media/Media.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include "Project/Project.h"
#include "Graphics/SkinmeshFoundation.h"
#include "Graphics/StreamTexture.h"
#include "Graphics/Texture.h"
#include "Graphics/Assets.h"
#include "imgui.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>

namespace fs = std::filesystem;

namespace BE {

static const char* TypeTag(const fs::path& p, bool isDir)
{
    if (isDir) return "[Folder]";
    std::string e = p.extension().string();
    if (e == ".cpp" || e == ".h" || e == ".hpp") return "[C++]";
    if (e == ".glsl") return "[GLSL]";
    if (e == ".lua") return "[Lua]";
    if (e == ".mat") return "[Mat]";
    if (e == ".pmat") return "[PMat]";
    if (e == ".anim") return "[Anim]";
    if (e == ".controller") return "[Ctrl]";
    if (e == ".gif") return "[GIF]";
    if (Media::IsVideoFile(p.string())) return "[Video]";
    if (Media::IsAudioFile(p.string())) return "[Sound]";
    if (e == ".scene") return "[Scene]";
    if (e == ".obj" || e == ".fbx" || e == ".FBX") return "[Model]";
    if (e == ".sf") return "[Skin]";
    if (e == ".stex") return "[Stream]";
    if (Texture::IsImageFile(p.string())) return "[Image]";
    return "[File]";
}

static ImVec4 TypeColor(const char* tag)
{
    std::string t = tag;
    if (t == "[Folder]") return ImVec4(0.95f, 0.80f, 0.40f, 1);
    if (t == "[C++]")    return ImVec4(0.45f, 0.70f, 1.00f, 1);
    if (t == "[GLSL]")   return ImVec4(0.75f, 0.55f, 1.00f, 1);
    if (t == "[Scene]")  return ImVec4(0.50f, 0.90f, 0.55f, 1);
    if (t == "[Model]")  return ImVec4(1.00f, 0.60f, 0.40f, 1);
    if (t == "[Skin]")   return ImVec4(1.00f, 0.45f, 0.75f, 1);
    if (t == "[Stream]") return ImVec4(0.45f, 1.00f, 0.90f, 1);
    if (t == "[Image]")  return ImVec4(0.90f, 0.90f, 0.55f, 1);
    return ImVec4(0.7f, 0.7f, 0.7f, 1);
}

// Turns "my cool script" into "MyCoolScript" (a valid C++ class name)
std::string ScriptClassName(const std::string& s)
{
    std::string out;
    bool upper = true;
    for (char c : s) {
        if (std::isalnum((unsigned char)c)) { out += upper ? (char)std::toupper((unsigned char)c) : c; upper = false; }
        else upper = true;
    }
    if (out.empty() || std::isdigit((unsigned char)out[0])) out = "Script" + out;
    return out;
}

static std::string LuaScriptTemplate(const std::string& name)
{
    return
"-- " + name + ".lua - a Lua Script.\n"
"-- Put it on a brick: drag this file onto the brick (Foundation Explorer or Scene),\n"
"-- or Add Component > Scripting > Lua Script and pick it.  Save = reloads, even while playing.\n"
"-- Every Brickgamelibs table works here: Transforms, Bricks, Materials, Bodies, Input, Timers ...\n"
"-- (see Plugins/Brickgamelibs/Lua/ for the full list).  'brick' is the brick this script is on.\n"
"\n"
"-- Values in props show up in the Inspector and are saved with the scene\n"
"props = {\n"
"    speed = 90.0,\n"
"}\n"
"\n"
"function Start()\n"
"    print(\"Hello from \" .. brick.name)\n"
"end\n"
"\n"
"function Update(dt)\n"
"    brick:Rotate(vec3(0, props.speed * dt, 0))\n"
"end\n";
}

std::string CppScriptTemplate(const std::string& cls)
{
    return
"// " + cls + ".cpp - a component script.\n"
"// Attach it with: Inspector > Add Component > Scripts > " + cls + "\n"
"// (it's added there once the editor has compiled it - saving the file recompiles)\n"
"#include \"Engine.h\"\n"
"using namespace BE;\n\n"
"class " + cls + " : public Component {\n"
"    BRICK_COMPONENT(" + cls + ")\n"
"public:\n"
"    float speed = 1.0f;   // shown in the Inspector because Reflect() lists it\n\n"
"    void Reflect(Reflector& r) override {\n"
"        r.Field(\"Speed\", speed);\n"
"    }\n\n"
"    void Start() override {\n"
"        Log::Info(\"" + cls + " started on %s\", GetBrick()->name.c_str());\n"
"    }\n\n"
"    void Update(float dt) override {\n"
"        // called every frame while playing\n"
"    }\n"
"};\n\n"
"REGISTER_COMPONENT(" + cls + ", \"Scripts/" + cls + "\")\n";
}

static const char* kShaderTemplate =
R"(// New shader. Uniforms that don't start with be_ show up in the Material component
// (sampler2D uniforms become texture slots). Works on Mesh Renderer and Skinmesh.

#type vertex
#version 330 core
#include "Include/BrickVertex.glsl"
out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
void main()
{
    mat4 M = BE_ModelMatrix();
    vec4 world = M * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(transpose(inverse(M))) * aNormal;
    vUV = aUV;
    gl_Position = be_Projection * be_View * world;
}

#type fragment
#version 330 core
#include "Include/BrickLighting.glsl"
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
out vec4 FragColor;
uniform vec4      u_Color = vec4(0.2, 0.8, 0.6, 1.0);
uniform sampler2D u_Texture;
void main()
{
    vec3 N = normalize(vNormal);
    vec3 L = normalize(-be_LightDir);
    float light = max(dot(N, L), 0.0) * BE_Shadow(vWorldPos, N, L);
    vec3 albedo = texture(u_Texture, vUV).rgb * u_Color.rgb;
    FragColor = vec4(albedo * (be_LightColor * light + be_Ambient), 1.0);
}
)";

void ProjectPanel::Refresh()
{
    m_entries.clear();
    std::error_code ec;
    if (!fs::exists(m_currentDir, ec)) m_currentDir = "Assets";
    for (auto& e : fs::directory_iterator(m_currentDir, ec)) {
        std::string name = e.path().filename().string();
        if (!name.empty() && name[0] == '.') continue;
        if (e.path().extension() == ".meta") continue;     // import settings: shown in the Inspector, not as files
        m_entries.push_back({ name, e.path().generic_string(), e.is_directory(ec) });
    }
    std::sort(m_entries.begin(), m_entries.end(), [](const Entry& a, const Entry& b) {
        if (a.isDir != b.isDir) return a.isDir;
        return a.name < b.name;
    });
    m_lastRefresh = ImGui::GetTime();
}

bool ProjectPanel::IsReadOnly(const std::string& path) const
{
    const std::string& engine = Project::EngineDirectory();
    return !engine.empty() && path.compare(0, engine.size(), engine) == 0;
}

static bool IsTextFile(const std::string& path)
{
    std::string e = fs::path(path).extension().string();
    return e == ".cpp" || e == ".h" || e == ".hpp" || e == ".cc" || e == ".glsl" || e == ".md" ||
           e == ".txt" || e == ".scene" || e == ".json" || e == ".mk" || e == ".brick" || e == ".sf" || e == ".stex" || e == ".lua";
}

void ProjectPanel::DrawFolderTree(EditorApp& app, const std::string& dir, const char* label)
{
    std::error_code ec;
    std::vector<fs::path> subdirs;
    for (auto& e : fs::directory_iterator(dir, ec))
        if (e.is_directory(ec) && e.path().filename().string()[0] != '.') subdirs.push_back(e.path());
    std::sort(subdirs.begin(), subdirs.end());

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (subdirs.empty()) flags |= ImGuiTreeNodeFlags_Leaf;
    if (dir == m_currentDir) flags |= ImGuiTreeNodeFlags_Selected;
    if (dir == "Assets" || dir == "Plugins" || dir == "Shaders") flags |= ImGuiTreeNodeFlags_DefaultOpen;

    std::string name = label ? std::string(label) : fs::path(dir).filename().string();
    bool open = ImGui::TreeNodeEx(dir.c_str(), flags, "%s", name.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) { m_currentDir = dir; Refresh(); }
    if (open) {
        for (auto& s : subdirs) DrawFolderTree(app, s.generic_string());
        ImGui::TreePop();
    }
}

void ProjectPanel::CreateMenu(EditorApp& app)
{
    (void)app;
    if (ImGui::MenuItem("Folder"))           { m_createKind = 1; std::snprintf(m_createName, sizeof(m_createName), "New Folder"); }
    if (ImGui::MenuItem("C++ Script"))       { m_createKind = 2; std::snprintf(m_createName, sizeof(m_createName), "NewScript"); }
    if (ImGui::MenuItem("Lua Script"))       { m_createKind = 6; std::snprintf(m_createName, sizeof(m_createName), "NewLuaScript"); }
    if (ImGui::MenuItem("Material"))         { m_createKind = 7; std::snprintf(m_createName, sizeof(m_createName), "NewMaterial"); }
    if (ImGui::MenuItem("Particle Material")) { m_createKind = 8; std::snprintf(m_createName, sizeof(m_createName), "NewParticleMaterial"); }
    if (ImGui::MenuItem("GLSL Shader"))      { m_createKind = 3; std::snprintf(m_createName, sizeof(m_createName), "NewShader"); }
    if (ImGui::MenuItem("Scene"))            { m_createKind = 4; std::snprintf(m_createName, sizeof(m_createName), "NewScene"); }
    if (ImGui::MenuItem("Stream Texture (.stex)")) { m_createKind = 5; std::snprintf(m_createName, sizeof(m_createName), "NewStream"); }
}

void ProjectPanel::Draw(EditorApp& app)
{
    if (!ImGui::Begin("Project", &app.showProject)) { ImGui::End(); return; }
    if (ImGui::GetTime() - m_lastRefresh > 1.5) Refresh();   // pick up files changed outside

    // ---- Left: folders ----
    ImGui::BeginChild("##folders", ImVec2(200, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    DrawFolderTree(app, "Assets");
    DrawFolderTree(app, "Shaders");
    DrawFolderTree(app, "Plugins");
    ImGui::Spacing();
    std::string engineApi = Project::EngineDirectory() + "/Engine";
    std::error_code ec;
    if (fs::exists(engineApi, ec)) DrawFolderTree(app, engineApi, "Engine API (read-only)");
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- Right: contents ----
    ImGui::BeginChild("##files");
    bool readOnly = IsReadOnly(m_currentDir);
    bool atRoot = m_currentDir == "Assets" || m_currentDir == "Plugins" || m_currentDir == "Shaders" ||
                  m_currentDir == Project::EngineDirectory() + "/Engine";
    ImGui::BeginDisabled(atRoot);
    if (ImGui::Button("Up")) { m_currentDir = fs::path(m_currentDir).parent_path().generic_string(); Refresh(); }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(readOnly);
    if (ImGui::Button("Create")) ImGui::OpenPopup("CreateAsset");
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("CreateAsset")) { CreateMenu(app); ImGui::EndPopup(); }
    ImGui::SameLine();
    if (ImGui::Button("Show in File Manager")) Platform::OpenExternally(fs::absolute(m_currentDir).string());
    ImGui::SameLine();
    ImGui::TextDisabled("%s", m_currentDir.c_str());
    ImGui::Separator();

    ImGui::BeginChild("##list");
    for (const Entry& e : m_entries) {
        const char* tag = TypeTag(e.path, e.isDir);
        ImGui::PushID(e.path.c_str());
        ImGui::TextColored(TypeColor(tag), "%-8s", tag);
        ImGui::SameLine(80);
        bool selected = (m_selected == e.path);
        if (ImGui::Selectable(e.name.c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick)) {
            m_selected = e.path;
            app.SelectAsset(e.path);                  // the Inspector shows its settings
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                std::string ext = fs::path(e.path).extension().string();
                if (e.isDir) { m_currentDir = e.path; Refresh(); ImGui::PopID(); break; }
                else if (ext == ".scene" && !readOnly) app.AskToOpenScene(e.path);
                else if (ext == ".fbx" || ext == ".FBX") { /* binary: nothing to read */ }
                else if (IsTextFile(e.path)) app.codeViewer.Open(e.path);              // read it in the Code tab
                else Platform::OpenExternally(fs::absolute(e.path).string());
            }
        }
        if (ImGui::IsItemHovered() && !e.isDir) {
            std::string ext = fs::path(e.path).extension().string();
            if (Media::IsVideoFile(e.path) || Media::IsGif(e.path)) ImGui::SetTooltip("Video / GIF: drag it onto a brick to play it there (Animated Texture).");
            else if (Media::IsAudioFile(e.path)) ImGui::SetTooltip("Sound: drag it onto a brick (Sound component), or click it to listen.");
            else if (ext == ".pmat") ImGui::SetTooltip("Particle Material: drag it onto a Particle System (or into its Renderer > Particle Material slot).\nClick it to edit it in the Inspector.");
            else if (ext == ".mat") ImGui::SetTooltip("Material file: drag it onto bricks - they share it.\nClick it to edit it in the Inspector.");
            else if (ext == ".lua") ImGui::SetTooltip("Lua Script: drag it onto a brick to run it there.\nDouble-click to read it in the Code tab.");
            else if (IsTextFile(e.path) && ext != ".scene" && ext != ".stex") ImGui::SetTooltip("Double-click to read it in the Code tab. Right-click > Open Externally to edit.");
            else if (ext == ".obj") ImGui::SetTooltip("Drag into the Scene or Foundation Explorer");
            else if (ext == ".stex") ImGui::SetTooltip("Stream Texture: set a Camera's 'Stream To' to it,\nthen drag it into a Material texture slot.");
            else if (Texture::IsImageFile(e.path)) ImGui::SetTooltip("Drag onto a Material texture slot");
            else if (ext == ".fbx" || ext == ".FBX") ImGui::SetTooltip("Drag into the Scene for a static model.\nRight-click > Create Skinmesh Foundation for a skinned one.");
        }
        // Drag files into the scene / inspector fields
        if (!e.isDir && ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("ASSET_PATH", e.path.c_str(), e.path.size() + 1);
            ImGui::Text("%s", e.name.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginPopupContextItem("##fctx")) {
            if (!e.isDir && IsTextFile(e.path) && ImGui::MenuItem("Read in Code tab")) app.codeViewer.Open(e.path);
            std::string ext = fs::path(e.path).extension().string();
            for (auto& ch : ext) ch = (char)std::tolower((unsigned char)ch);
            if (!readOnly && ext == ".fbx" && ImGui::MenuItem("Create Skinmesh Foundation (.sf)")) {
                fs::path sf = fs::path(e.path).replace_extension(".sf");
                std::error_code ec;
                if (fs::exists(sf, ec)) Log::Warn("%s already exists", sf.generic_string().c_str());
                else if (SkinmeshFoundation::CreateFoundationFile(sf.generic_string(), e.path)) {
                    Log::Info("Created %s - drag it into the Scene to get a Skinmesh + Skin Skeleton", sf.generic_string().c_str());
                    m_selected = sf.generic_string();
                    Refresh();
                }
            }
            if (ext == ".sf" && ImGui::MenuItem("Add to Scene")) app.DropAsset(e.path, nullptr);
            if (ext == ".lua" && ImGui::MenuItem("Add to Selected Brick")) app.DropAsset(e.path, app.Selected());
            if (ImGui::MenuItem("Open Externally")) Platform::OpenExternally(fs::absolute(e.path).string());
            if (!readOnly && ImGui::MenuItem("Delete...")) m_deletePath = e.path;
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    // Right-click empty space -> Create
    if (!readOnly && ImGui::BeginPopupContextWindow("##listctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
        if (ImGui::BeginMenu("Create")) { CreateMenu(app); ImGui::EndMenu(); }
        if (ImGui::MenuItem("Refresh")) Refresh();
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::EndChild();

    // ---- "Create" name dialog ----
    if (m_createKind) ImGui::OpenPopup("New Asset");
    if (ImGui::BeginPopupModal("New Asset", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const char* what[] = { "", "Folder", "C++ Script", "GLSL Shader", "Scene", "Stream Texture", "Lua Script", "Material", "Particle Material" };
        ImGui::Text("New %s in %s", what[m_createKind], m_currentDir.c_str());
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputText("Name", m_createName, sizeof(m_createName), ImGuiInputTextFlags_EnterReturnsTrue);
        // just a name: no folders, "..", or a path that would put the file somewhere else on the computer
        std::string nameProblem = Files::CheckFileName(m_createName);
        if (m_createName[0] && !nameProblem.empty()) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", nameProblem.c_str());
        if ((ImGui::Button("Create", ImVec2(100, 0)) || enter) && m_createName[0] && nameProblem.empty()) {
            std::error_code ec;
            fs::path base(m_currentDir);
            std::string created;
            if (m_createKind == 1) { fs::create_directories(base / m_createName, ec); created = (base / m_createName).generic_string(); }
            if (m_createKind == 2) {
                std::string cls = ScriptClassName(m_createName);
                fs::path p = base / (cls + ".cpp");
                if (fs::exists(p, ec)) Log::Error("%s already exists", p.generic_string().c_str());
                else { std::ofstream(p) << CppScriptTemplate(cls); created = p.generic_string(); }
            }
            if (m_createKind == 7) {
                fs::path p = base / (std::string(m_createName) + ".mat");
                if (fs::exists(p, ec)) Log::Error("%s already exists", p.generic_string().c_str());
                else {
                    std::ofstream(p) << "{\n  \"format\": \"Material\",\n  \"Shader\": \"Shaders/Cornerstone.glsl\",\n  \"Blend Mode\": 0,\n"
                                        "  \"Transparency Layer\": 0,\n  \"Values\": {},\n  \"Textures\": {}\n}\n";
                    created = p.generic_string();
                }
            }
            if (m_createKind == 8) {
                fs::path p = base / (std::string(m_createName) + ".pmat");
                if (fs::exists(p, ec)) Log::Error("%s already exists", p.generic_string().c_str());
                else {
                    std::ofstream(p) << "{\n  \"format\": \"ParticleMaterial\",\n  \"Shader\": \"Shaders/Particles/Unlit.glsl\",\n  \"Blend Mode\": 3,\n"
                                        "  \"Transparency Layer\": 0,\n  \"Values\": {},\n  \"Textures\": {}\n}\n";
                    created = p.generic_string();
                }
            }
            if (m_createKind == 6) {
                fs::path p = base / (std::string(m_createName) + ".lua");
                if (fs::exists(p, ec)) Log::Error("%s already exists", p.generic_string().c_str());
                else { std::ofstream(p) << LuaScriptTemplate(m_createName); created = p.generic_string(); }
            }
            if (m_createKind == 5) {
                fs::path p = base / (std::string(m_createName) + ".stex");
                if (!fs::exists(p, ec) && StreamTexture::CreateStreamFile(p.generic_string(), 512, 512)) created = p.generic_string();
            }
            if (m_createKind == 3) {
                if (base.generic_string().rfind("Shaders", 0) != 0) base = "Shaders";   // shaders live in Shaders/
                fs::path p = base / (std::string(m_createName) + ".glsl");
                if (!fs::exists(p, ec)) { std::ofstream(p) << kShaderTemplate; created = p.generic_string(); }
            }
            if (m_createKind == 4) {
                fs::path p = base / (std::string(m_createName) + ".scene");
                if (!fs::exists(p, ec)) {
                    Json scene = { {"format", "BrickScene"}, {"version", 1}, {"name", std::string(m_createName)}, {"bricks", Json::array()} };
                    std::ofstream(p) << scene.dump(2) << "\n";      // quotes etc. in the name stay valid JSON
                    created = p.generic_string();
                }
            }
            if (!created.empty()) { Log::Info("Created %s", created.c_str()); m_selected = created; }
            m_createKind = 0;
            Refresh();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0))) { m_createKind = 0; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }

    // ---- Delete confirmation ----
    if (!m_deletePath.empty()) ImGui::OpenPopup("Delete Asset?");
    if (ImGui::BeginPopupModal("Delete Asset?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete '%s'?", m_deletePath.c_str());
        ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "This can't be undone.");
        if (ImGui::Button("Delete", ImVec2(100, 0))) {
            std::error_code ec;
            fs::remove_all(m_deletePath, ec);
            fs::remove(m_deletePath + ".meta", ec);            // its import settings go too
            if (app.selectedAsset == m_deletePath) app.selectedAsset.clear();
            if (ec) Log::Error("Could not delete: %s", ec.message().c_str());
            else Log::Info("Deleted %s", m_deletePath.c_str());
            m_deletePath.clear();
            Refresh();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0))) { m_deletePath.clear(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::End();
}

} // namespace BE
