// =============================================================================
//  AssetInspector.cpp  -  the Inspector when a FILE is selected in the Project panel.
//
//    images        preview + import settings (filter, wrap, mipmaps, max size, compression)
//    models        import settings (scale, up axis, flip faces) + triangle count
//    .stex / .sf / other JSON files   their values, edited directly in the file
//    scenes, scripts, shaders         info + Open buttons
//  Import settings are saved in <file>.meta and the file reloads immediately.
// =============================================================================
#include "EditorApp.h"
#include "Core/Files.h"
#include "InspectorReflector.h"
#include "Graphics/ImportSettings.h"
#include "Graphics/Assets.h"
#include "Graphics/Texture.h"
#include "Graphics/Mesh.h"
#include "Platform/Platform.h"
#include "Media/Media.h"
#include "Audio/Audio.h"
#include "Core/Log.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <filesystem>
#include <fstream>
#include <sstream>

namespace BE {
namespace fs = std::filesystem;

static std::string Lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }

static std::string HumanBytes(uintmax_t b)
{
    char buf[32];
    if (b < 1024) snprintf(buf, sizeof(buf), "%ju B", b);
    else if (b < 1024 * 1024) snprintf(buf, sizeof(buf), "%.1f KB", b / 1024.0);
    else snprintf(buf, sizeof(buf), "%.2f MB", b / (1024.0 * 1024.0));
    return buf;
}

// Draws import settings with the normal Inspector widgets; saves + reloads on change
template<class T>
static void ImportSettingsUI(EditorApp& app, const std::string& path, const char* id)
{
    T settings = AssetMeta::Load<T>(path);
    InspectorReflector r(&app.scene, nullptr);
    r.Begin(id);
    settings.Reflect(r);
    r.End();
    if (r.changed) {
        AssetMeta::Save(path, settings);
        Assets::Reload(path);
    }
    if (fs::exists(AssetMeta::PathFor(path))) {
        if (ImGui::SmallButton("Reset to defaults")) { std::error_code ec; fs::remove(AssetMeta::PathFor(path), ec); Assets::Reload(path); }
        ImGui::SameLine();
        ImGui::TextDisabled("saved in %s", fs::path(AssetMeta::PathFor(path)).filename().string().c_str());
    }
}

// Small JSON files (.stex, .sf, Project.brick ...): every top-level value as a field
static void JsonFileUI(const std::string& path, std::string& cache)
{
    Json j;
    try { j = Json::parse(cache); } catch (...) { ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "Not valid JSON"); return; }
    if (!j.is_object()) return;
    bool changed = false;
    if (ImGui::BeginTable("##json", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthStretch, 0.4f);
        ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch, 0.6f);
        for (auto it = j.begin(); it != j.end(); ++it) {
            const std::string& key = it.key();
            if (key == "format" || key == "version" || key == "notes") continue;
            ImGui::PushID(key.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(key.c_str());
            ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-FLT_MIN);
            Json& v = it.value();
            if (v.is_boolean()) { bool b = v.get<bool>(); if (ImGui::Checkbox("##v", &b)) { v = b; changed = true; } }
            else if (v.is_number_integer()) { int x = v.get<int>(); if (ImGui::DragInt("##v", &x, 1.0f)) { v = x; } if (ImGui::IsItemDeactivatedAfterEdit()) changed = true; }
            else if (v.is_number()) { float x = v.get<float>(); if (ImGui::DragFloat("##v", &x, 0.01f)) { v = x; } if (ImGui::IsItemDeactivatedAfterEdit()) changed = true; }
            else if (v.is_string()) { std::string s = v.get<std::string>(); if (ImGui::InputText("##v", &s)) v = s; if (ImGui::IsItemDeactivatedAfterEdit()) changed = true; }
            else ImGui::TextDisabled("(%s)", v.type_name());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (j.contains("notes") && j["notes"].is_string()) ImGui::TextWrapped("%s", j["notes"].get<std::string>().c_str());
    cache = j.dump(2);
    if (changed) {
        Files::WriteAtomic(path, cache + "\n");
        Assets::Reload(path);
    }
}

void AssetInspectorPanel::Draw(EditorApp& app)
{
    const std::string& path = app.selectedAsset;
    std::error_code ec;
    if (!fs::exists(path, ec)) { app.selectedAsset.clear(); return; }
    bool isDir = fs::is_directory(path, ec);
    std::string ext = Lower(fs::path(path).extension().string());

    if (path != m_path) {            // newly selected: read what we need once
        m_path = path;
        m_bytes = isDir ? 0 : fs::file_size(path, ec);
        m_jsonText.clear();
        m_lines = 0;
        if (!isDir && m_bytes < 4 * 1024 * 1024) {
            std::ifstream in(path, std::ios::binary);
            std::stringstream ss; ss << in.rdbuf();
            std::string text = ss.str();
            for (char c : text) if (c == '\n') ++m_lines;
            if (!text.empty() && text[0] == '{') m_jsonText = text;
            // Older .stex files have no frameRate yet: show the field anyway (written on the first edit)
            if (ext == ".stex" && !m_jsonText.empty()) {
                try {
                    Json j = Json::parse(m_jsonText);
                    if (j.is_object() && !j.contains("frameRate")) { j["frameRate"] = 0.0; m_jsonText = j.dump(2); }
                } catch (...) {}
            }
        }
    }

    // ---- header ----
    ImGui::TextUnformatted(fs::path(path).filename().string().c_str());
    ImGui::TextDisabled("%s%s", path.c_str(), isDir ? "" : ("   " + HumanBytes(m_bytes)).c_str());
    if (!isDir) {
        if (ImGui::SmallButton("Open Externally")) Platform::OpenExternally(fs::absolute(path).string());
        ImGui::SameLine();
        if (ImGui::SmallButton("Show in Folder")) Platform::OpenExternally(fs::absolute(fs::path(path).parent_path()).string());
    }
    ImGui::Separator();

    if (isDir) {
        int files = 0, dirs = 0;
        for (auto& e : fs::directory_iterator(path, ec)) (e.is_directory(ec) ? dirs : files)++;
        ImGui::Text("Folder: %d files, %d folders", files, dirs);
        return;
    }

    // ---- sounds, videos, GIFs ----
    if (Media::IsAudioFile(path) || Media::IsVideoFile(path) || Media::IsGif(path)) {
        Media::Info info = Media::Probe(path);
        if (!info.ok) ImGui::TextColored(ImVec4(1, 0.55f, 0.4f, 1), "Can't read it: %s", info.error.c_str());
        else {
            if (info.hasVideo) ImGui::Text("%s: %d x %d, %.2f fps%s", info.isGif ? "GIF" : "Video", info.width, info.height, info.fps,
                                           info.frames > 0 ? (", " + std::to_string(info.frames) + " frames").c_str() : "");
            if (info.hasAudio) ImGui::Text("Sound: %d Hz, %d channel%s", info.sampleRate, info.channels, info.channels == 1 ? "" : "s");
            else if (info.hasVideo) ImGui::TextDisabled("No sound%s", info.isGif ? " (GIFs never have sound)" : " track");
            ImGui::Text("Length: %.2f s", info.duration);
        }
        if (Media::IsAudioFile(path)) {
            static Audio::VoiceId preview = 0;
            static std::string previewPath;
            bool playing = preview && Audio::IsPlaying(preview) && previewPath == path;
            if (ImGui::Button(playing ? "Stop" : "Listen")) {
                if (preview) Audio::Stop(preview);
                preview = 0;
                if (!playing) {
                    std::string err;
                    if (auto clip = Media::LoadClip(path, err)) { preview = Audio::Play(clip, AssetMeta::Load<AudioImport>(path).volume); previewPath = path; }
                    else Log::Error("%s: %s", path.c_str(), err.c_str());
                }
            }
            ImGui::SameLine();
            ImGui::TextDisabled("output: %s", Audio::DeviceName());
            ImGui::SeparatorText("Import Settings");
            ImportSettingsUI<AudioImport>(app, path, "##audio");
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Drag it onto a brick to %s.", Media::IsAudioFile(path) ? "add a Sound" : "play it there (Animated Texture)");
        return;
    }

    // ---- images ----
    if (Texture::IsImageFile(path) && !Media::IsGif(path)) {
        Texture* t = Assets::GetTexture(path);
        if (t) {
            float w = ImGui::GetContentRegionAvail().x;
            float h = w * (float)t->height / (float)std::max(1, t->width);
            if (h > 260.0f) { w *= 260.0f / h; h = 260.0f; }
            ImGui::Image((ImTextureID)(intptr_t)t->Id(), ImVec2(w, h), ImVec2(0, 1), ImVec2(1, 0));
            ImGui::Text("In the file: %d x %d", t->sourceWidth, t->sourceHeight);
            ImGui::Text("On the GPU:  %d x %d, %s%s", t->width, t->height, HumanBytes(t->gpuBytes).c_str(), t->compressed ? " (compressed)" : "");
        }
        ImGui::Spacing();
        ImGui::SeparatorText("Import Settings");
        ImportSettingsUI<TextureImport>(app, path, "##tex");
        return;
    }

    // ---- models ----
    if (ext == ".obj" || ext == ".fbx") {
        if (Mesh* m = Assets::GetMesh(path)) {
            vec3 size = m->boundsMax - m->boundsMin;
            ImGui::Text("%zu triangles, %zu vertices", m->TriangleCount(), m->vertices.size());
            ImGui::Text("Size: %.2f x %.2f x %.2f m", size.x, size.y, size.z);
        }
        ImGui::SeparatorText("Import Settings");
        ImportSettingsUI<ModelImport>(app, path, "##model");
        ImGui::Spacing();
        if (ImGui::Button("Add to Scene")) app.DropAsset(path, nullptr);
        return;
    }

    // ---- material files: edited with the Material's own Inspector ----
    if (ext == ".mat" || ext == ".pmat") {
        int users = 0;
        for (Brick* b : app.scene.AllBricks())
            for (auto& c : b->GetComponents())
                if (std::string(c->TypeName()) == "Material") {
                    Json d; JsonWriter w(d); c->Reflect(w);
                    if (d.value("Material File", std::string()) == path) ++users;
                }
        ImGui::Text("%s - %d brick%s in this scene use%s it", ext == ".pmat" ? "Particle Material" : "Material file",
                    users, users == 1 ? "" : "s", users == 1 ? "s" : "");
        ImGui::TextDisabled("Drag it onto bricks to share it. Changes save to the file.");
        ImGui::Separator();
        std::unique_ptr<Component> temp = ComponentRegistry::Create("Material");   // made fresh each frame (survives Plugins reloads)
        if (!temp) { ImGui::TextDisabled("Waiting for Plugins to compile..."); return; }
        Json link = { {"Material File", path} };
        JsonReader rd(link);
        temp->Reflect(rd);
        InspectorReflector r(&app.scene, nullptr);
        r.Begin("##matfile");
        temp->Reflect(r);
        r.End();
        return;
    }

    if (ext == ".anim" || ext == ".controller") {
        bool anim = ext == ".anim";
        try {
            Json j = Json::parse(m_jsonText);
            if (anim) ImGui::Text("Animation: %.2f s, %zu tracks%s", j.value("length", 0.0f), j.value("tracks", Json::array()).size(), j.value("loop", true) ? ", loops" : "");
            else ImGui::Text("Animation Controller: %zu states, %zu parameters, %zu transitions", j.value("states", Json::array()).size(),
                             j.value("parameters", Json::array()).size(), j.value("transitions", Json::array()).size());
        } catch (...) {}
        if (ImGui::Button("Open in the Animation Controller tab")) {
            if (anim) app.animationPanel.OpenClip(path); else app.animationPanel.OpenController(path);
            app.showAnimation = true;
            ImGui::SetWindowFocus("Animation Controller");
        }
        ImGui::TextDisabled(anim ? "Select a brick first: the animation is previewed / recorded on it."
                                 : "Select a brick with an Animator using it to see it live while playing.");
        return;
    }

    if (ext == ".scene") {
        try { Json j = Json::parse(m_jsonText); ImGui::Text("Scene '%s': %zu bricks", j.value("name", std::string("?")).c_str(), j.contains("bricks") ? j["bricks"].size() : 0); } catch (...) {}
        if (ImGui::Button("Open Scene")) app.AskToOpenScene(path);
        return;
    }

    // ---- code / text ----
    if (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".lua" || ext == ".glsl" || ext == ".md" || ext == ".txt" || ext == ".mk") {
        const char* kind = ext == ".lua" ? "Lua Script" : ext == ".glsl" ? "GLSL Shader" : (ext == ".md" || ext == ".txt") ? "Text" : "C++";
        ImGui::Text("%s, %d lines", kind, m_lines);
        if (ImGui::Button("Read in the Code tab")) app.codeViewer.Open(path);
        if (ext == ".lua") ImGui::TextDisabled("Drag it onto a brick to run it there.");
        if (ext == ".glsl")
            if (Shader* s = Assets::GetShader(path)) {
                ImGui::SeparatorText("Material values (uniforms)");
                if (s->Properties().empty()) ImGui::TextDisabled("none");
                for (auto& p : s->Properties()) ImGui::BulletText("%s", p.name.c_str());
            }
        return;
    }

    // ---- JSON files (.stex, .sf, ...) ----
    if (!m_jsonText.empty()) {
        ImGui::SeparatorText(ext == ".stex" ? "Stream Texture" : ext == ".sf" ? "Skinmesh Foundation" : "Values");
        JsonFileUI(path, m_jsonText);
        if (ext == ".stex")
            ImGui::TextDisabled("frameRate: pictures per second for cameras streaming here (0 = every frame).\n"
                                "A camera's own Frame Rate wins when it isn't 0.\n"
                                "A video or GIF (Animated Texture) always plays at its own frame rate.");
        return;
    }

    ImGui::TextDisabled("No settings for this kind of file.");
}

} // namespace BE
