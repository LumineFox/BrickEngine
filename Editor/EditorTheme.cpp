#include "EditorTheme.h"
#include "Platform/Platform.h"
#include "imgui.h"
#include <filesystem>

namespace BE {

void ApplyEditorTheme(float uiScale)
{
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark(&s);
    s.WindowRounding = 2.0f;
    s.FrameRounding = 2.0f;
    s.TabRounding = 2.0f;
    s.ScrollbarRounding = 2.0f;
    s.GrabRounding = 2.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 0.0f;
    s.WindowPadding = ImVec2(8, 6);
    s.FramePadding = ImVec2(6, 3);
    s.ItemSpacing = ImVec2(6, 4);
    s.IndentSpacing = 14.0f;

    ImVec4* c = s.Colors;
    const ImVec4 bg      (0.22f, 0.22f, 0.22f, 1.00f);   // Unity's dark gray
    const ImVec4 bgDark  (0.16f, 0.16f, 0.16f, 1.00f);
    const ImVec4 frame   (0.15f, 0.15f, 0.15f, 1.00f);
    const ImVec4 header  (0.27f, 0.27f, 0.27f, 1.00f);
    const ImVec4 accent  (0.17f, 0.36f, 0.53f, 1.00f);   // selection blue
    const ImVec4 accentHi(0.23f, 0.46f, 0.66f, 1.00f);
    c[ImGuiCol_Text]                 = ImVec4(0.86f, 0.86f, 0.86f, 1.0f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.52f, 0.52f, 0.52f, 1.0f);
    c[ImGuiCol_WindowBg]             = bg;
    c[ImGuiCol_ChildBg]              = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg]              = ImVec4(0.19f, 0.19f, 0.19f, 0.98f);
    c[ImGuiCol_Border]               = ImVec4(0.10f, 0.10f, 0.10f, 1.0f);
    c[ImGuiCol_FrameBg]              = frame;
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.20f, 0.20f, 0.20f, 1.0f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.24f, 0.24f, 0.24f, 1.0f);
    c[ImGuiCol_TitleBg]              = bgDark;
    c[ImGuiCol_TitleBgActive]        = bgDark;
    c[ImGuiCol_MenuBarBg]            = ImVec4(0.18f, 0.18f, 0.18f, 1.0f);
    c[ImGuiCol_Header]               = header;
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.32f, 0.32f, 0.32f, 1.0f);
    c[ImGuiCol_HeaderActive]         = accent;
    c[ImGuiCol_Button]               = ImVec4(0.30f, 0.30f, 0.30f, 1.0f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.38f, 0.38f, 0.38f, 1.0f);
    c[ImGuiCol_ButtonActive]         = accent;
    c[ImGuiCol_CheckMark]            = ImVec4(0.75f, 0.85f, 1.0f, 1.0f);
    c[ImGuiCol_SliderGrab]           = accentHi;
    c[ImGuiCol_SliderGrabActive]     = accentHi;
    c[ImGuiCol_Tab]                  = bgDark;
    c[ImGuiCol_TabHovered]           = header;
    c[ImGuiCol_TabSelected]          = bg;
    c[ImGuiCol_TabDimmed]            = bgDark;
    c[ImGuiCol_TabDimmedSelected]    = bg;
    c[ImGuiCol_TabSelectedOverline]  = accentHi;
    c[ImGuiCol_DockingPreview]       = ImVec4(accentHi.x, accentHi.y, accentHi.z, 0.6f);
    c[ImGuiCol_Separator]            = ImVec4(0.12f, 0.12f, 0.12f, 1.0f);
    c[ImGuiCol_ResizeGrip]           = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableBorderLight]     = ImVec4(0.18f, 0.18f, 0.18f, 1.0f);

    s.ScaleAllSizes(uiScale);
}

void LoadEditorFont(float uiScale)
{
    ImGuiIO& io = ImGui::GetIO();
    std::error_code ec;
    for (const std::string& path : Platform::UIFontCandidates()) {
        if (std::filesystem::exists(path, ec) && io.Fonts->AddFontFromFileTTF(path.c_str(), 15.0f * uiScale)) return;
    }
    // Fallback: ImGui's built-in pixel font
    ImFontConfig cfg;
    cfg.SizePixels = 13.0f * uiScale;
    io.Fonts->AddFontDefault(&cfg);
}

} // namespace BE
