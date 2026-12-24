// Project Settings window (Edit > Project Settings).  Changes save to Project.brick.
#include "EditorApp.h"
#include "InspectorReflector.h"
#include "Project/ProjectSettings.h"
#include "Graphics/GraphicsDevice.h"
#include "Platform/Platform.h"
#include "imgui.h"
#include <cstring>
#include <string>
#include <vector>

namespace BE {

void SettingsWindow::Draw(EditorApp& app, bool* open)
{
    ImGui::SetNextWindowSize(ImVec2(640, 420), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Project Settings", open)) { ImGui::End(); return; }

    ProjectSettings& s = ProjectSettings::Get();
    const bool onLinux = std::strcmp(Platform::Name(), "Linux") == 0;
    const char* categories[] = { "General", "Graphics", "Memory", "Physics", "Scripting",
                                 onLinux ? "Linux (this PC)" : "Linux",
                                 onLinux ? "Windows" : "Windows (this PC)", "Android", "Quality", "Steam" };

    ImGui::BeginChild("##cats", ImVec2(150, 0), ImGuiChildFlags_Borders);
    for (int i = 0; i < 10; ++i)
        if (ImGui::Selectable(categories[i], m_category == i)) m_category = i;
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("##page");
    ImGui::SeparatorText(categories[m_category]);
    bool otherPlatform = (m_category == 5 && !onLinux) || (m_category == 6 && onLinux);
    if (otherPlatform)
        ImGui::TextDisabled("These settings are used when the project is opened on that OS.");

    if (m_category == 1) {        // Graphics: these need a restart, so show what's waiting + Apply
        std::vector<std::string> waiting = s.GraphicsChangesWaiting();
        if (waiting.empty()) {
            ImGui::BeginDisabled();
            ImGui::Button("Apply");
            ImGui::EndDisabled();
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("Nothing to apply - the editor is running with these settings.");
            ImGui::PopStyleColor();
        } else {
            std::string list;
            for (size_t i = 0; i < waiting.size(); ++i) list += (i ? ", " : "") + waiting[i];
            if (ImGui::Button("Apply (restarts the editor)")) app.RequestRestart();
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Saves the settings, closes the editor (asking to save your scene if it changed)\n"
                                  "and opens it again on this project with the new graphics settings.");
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.35f, 1.0f));
            ImGui::TextWrapped("Waiting for a restart: %s", list.c_str());
            ImGui::PopStyleColor();
        }
        // What the editor is drawing with right now (may differ from the setting until Apply)
        const GraphicsDevice* running = GraphicsDevice::Active();
        bool runningVulkan = running && running->Info().backend == GraphicsBackend::Vulkan;
        if (s.graphicsApi == GraphicsAPI::Vulkan && running && !runningVulkan && waiting.empty()) {
            // Vulkan was chosen and applied, but it couldn't start on this PC
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.55f, 0.35f, 1.0f));
            ImGui::TextWrapped("Vulkan couldn't start on this PC, so the editor is using OpenGL instead. "
                               "The reason is in Logs (a missing Vulkan driver, or the shader compiler library "
                               "%s next to the editor).",
#ifdef _WIN32
                               "brick_glslang.dll");
#else
                               "libbrick_glslang.so");
#endif
            ImGui::PopStyleColor();
        } else if (s.graphicsApi == GraphicsAPI::Vulkan || runningVulkan) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("Vulkan uses the same GLSL shaders as OpenGL - they're turned into SPIR-V when loaded, "
                               "so nothing in your project needs changing. Scripts can check with GPU::API() / GPU.API().");
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();
    }

    InspectorReflector r(&app.scene, nullptr);
    r.Begin("##settings");
    switch (m_category) {
        case 0: s.ReflectGeneral(r); break;
        case 1: s.ReflectGraphics(r); break;
        case 2: s.ReflectMemory(r); break;
        case 3: s.ReflectPhysics(r); break;
        case 4: s.ReflectScripting(r); break;
        case 5: s.ReflectLinux(r); break;
        case 6: s.ReflectWindows(r); break;
        case 7: s.ReflectAndroid(r); break;
        case 8: s.ReflectQuality(r); break;
        case 9: s.ReflectSteam(r); break;
    }
    r.End();

    if (m_category == 4) {
        ImGui::Spacing();
        ImGui::TextDisabled("Make command in use: %s", s.EffectiveMakeCommand().c_str());
        if (ImGui::Button("Recompile now")) app.Recompile();
    }

    if (r.changed) {
        s.Save();
        if (m_category == 1 && app.setVSync) app.setVSync(s.vsync);
        if (m_category == 1) GraphicsDevice::SetFrameRateLimit(s.FrameRateLimit());
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace BE
