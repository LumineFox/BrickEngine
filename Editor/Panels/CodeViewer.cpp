// =============================================================================
//  Code window (middle, next to Scene / Game): read any script, plugin, shader
//  or engine header without leaving the editor.  Each open file is a tab.
//  Edit files in your own code editor ("Open Externally"); the view reloads
//  automatically when the file changes on disk.
// =============================================================================
#include "EditorApp.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include "imgui.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstring>
#include <algorithm>

namespace fs = std::filesystem;

namespace BE {

void CodeViewerPanel::Open(const std::string& path, int line)
{
    std::string p = fs::path(path).generic_string();
    for (size_t i = 0; i < m_files.size(); ++i) {
        if (m_files[i].path == p) { m_files[i].scrollToLine = line; m_selectTab = (int)i; m_focus = true; return; }
    }
    File f;
    f.path = p;
    f.scrollToLine = line;
    Load(f);
    m_files.push_back(f);
    m_selectTab = (int)m_files.size() - 1;
    m_focus = true;
}

void CodeViewerPanel::Load(File& f)
{
    f.lines.clear();
    std::ifstream in(f.path);
    if (!in) { f.lines.push_back("(could not open " + f.path + ")"); return; }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        for (size_t t; (t = line.find('\t')) != std::string::npos;) line.replace(t, 1, "    ");
        f.lines.push_back(line);
    }
    std::error_code ec;
    f.fileTime = fs::last_write_time(f.path, ec);
}

// Very small highlighter: comments, preprocessor lines, strings, a few keywords (C++/GLSL or Lua)
static void DrawCodeLine(const std::string& line, bool lua)
{
    const ImVec4 normal(0.86f, 0.86f, 0.86f, 1), comment(0.45f, 0.70f, 0.40f, 1), preproc(0.78f, 0.55f, 0.95f, 1),
                 keyword(0.40f, 0.65f, 1.00f, 1), str(0.90f, 0.65f, 0.45f, 1);
    size_t first = line.find_first_not_of(' ');
    const char* commentStart = lua ? "--" : "//";
    if (first != std::string::npos && line.compare(first, 2, commentStart) == 0) { ImGui::TextColored(comment, "%s", line.c_str()); return; }
    if (!lua && first != std::string::npos && line[first] == '#') { ImGui::TextColored(preproc, "%s", line.c_str()); return; }

    static const char* keywords[] = { "class", "struct", "public", "private", "protected", "void", "float", "int", "bool",
        "return", "if", "else", "for", "while", "const", "override", "virtual", "static", "auto", "true", "false",
        "nullptr", "this", "namespace", "using", "uniform", "in", "out", "vec2", "vec3", "vec4", "mat4", "template", "std" };
    static const char* luaKeywords[] = { "local", "function", "end", "if", "then", "else", "elseif", "for", "in", "do",
        "while", "repeat", "until", "return", "break", "and", "or", "not", "nil", "true", "false", "goto", "self",
        "vec2", "vec3", "vec4", "color", "props", "brick" };

    // split into tokens, keep the separators; color strings / comments at end of line / keywords
    size_t i = 0;
    bool firstToken = true;
    auto emit = [&](const std::string& text, const ImVec4& col) {
        if (text.empty()) return;
        if (!firstToken) ImGui::SameLine(0, 0);
        ImGui::TextColored(col, "%s", text.c_str());
        firstToken = false;
    };
    while (i < line.size()) {
        if (line.compare(i, 2, commentStart) == 0) { emit(line.substr(i), comment); return; }
        if (line[i] == '"' || (lua && line[i] == '\'')) {
            char quote = line[i];
            size_t end = i + 1;
            while (end < line.size() && line[end] != quote) { if (line[end] == '\\') ++end; ++end; }
            end = std::min(end + 1, line.size());
            emit(line.substr(i, end - i), str);
            i = end;
            continue;
        }
        if (std::isalpha((unsigned char)line[i]) || line[i] == '_') {
            size_t end = i;
            while (end < line.size() && (std::isalnum((unsigned char)line[end]) || line[end] == '_')) ++end;
            std::string word = line.substr(i, end - i);
            bool kw = false;
            if (lua) { for (const char* k : luaKeywords) if (word == k) { kw = true; break; } }
            else     { for (const char* k : keywords)    if (word == k) { kw = true; break; } }
            emit(word, kw ? keyword : normal);
            i = end;
            continue;
        }
        size_t end = i;
        while (end < line.size() && !(std::isalpha((unsigned char)line[end]) || line[end] == '_' || line[end] == '"' ||
                                      (lua && line[end] == '\'') || line.compare(end, 2, commentStart) == 0)) ++end;
        emit(line.substr(i, end - i), normal);
        i = end;
    }
    if (firstToken) ImGui::TextUnformatted("");
}

void CodeViewerPanel::Draw(EditorApp& app)
{
    if (m_focus) { ImGui::SetNextWindowFocus(); m_focus = false; }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
    bool visible = ImGui::Begin("Code", &app.showCode);
    ImGui::PopStyleVar();
    if (!visible) { ImGui::End(); return; }

    if (m_files.empty()) {
        ImGui::TextDisabled("Double-click a script, shader or header in the Project window to read it here.");
        ImGui::TextDisabled("Or right-click a component in the Inspector > View Script.");
        ImGui::End();
        return;
    }

    // auto-reload files that changed on disk (once a second)
    if (ImGui::GetTime() - m_lastCheck > 1.0) {
        m_lastCheck = ImGui::GetTime();
        for (File& f : m_files) {
            std::error_code ec;
            auto t = fs::last_write_time(f.path, ec);
            if (!ec && t != f.fileTime) Load(f);
        }
    }

    int closeIndex = -1;
    if (ImGui::BeginTabBar("##codeTabs", ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll)) {
        for (int i = 0; i < (int)m_files.size(); ++i) {
            File& f = m_files[(size_t)i];
            bool open = true;
            ImGuiTabItemFlags flags = (m_selectTab == i) ? ImGuiTabItemFlags_SetSelected : 0;
            std::string label = fs::path(f.path).filename().string() + "###" + f.path;
            if (ImGui::BeginTabItem(label.c_str(), &open, flags)) {
                ImGui::TextDisabled("%s", f.path.c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton("Open Externally")) Platform::OpenExternally(fs::absolute(f.path).string());
                ImGui::SameLine();
                if (ImGui::SmallButton("Reload")) Load(f);
                ImGui::SameLine();
                ImGui::TextDisabled("(read-only view, %zu lines)", f.lines.size());
                ImGui::Separator();

                ImGui::BeginChild("##code", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
                float lineH = ImGui::GetTextLineHeightWithSpacing();
                const bool isLua = fs::path(f.path).extension() == ".lua";
                if (f.scrollToLine > 0) { ImGui::SetScrollY(std::max(0.0f, (f.scrollToLine - 5) * lineH)); }
                ImGuiListClipper clipper;
                clipper.Begin((int)f.lines.size());
                while (clipper.Step()) {
                    for (int n = clipper.DisplayStart; n < clipper.DisplayEnd; ++n) {
                        bool highlight = (n + 1 == f.highlightLine);
                        if (highlight) {
                            ImVec2 p = ImGui::GetCursorScreenPos();
                            ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x + 2000, p.y + lineH),
                                                                      ImGui::GetColorU32(ImVec4(0.25f, 0.35f, 0.55f, 0.45f)));
                        }
                        ImGui::TextDisabled("%4d ", n + 1);
                        ImGui::SameLine(0, 8);
                        DrawCodeLine(f.lines[(size_t)n], isLua);
                    }
                }
                if (f.scrollToLine > 0) { f.highlightLine = f.scrollToLine; f.scrollToLine = 0; }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (!open) closeIndex = i;
        }
        ImGui::EndTabBar();
    }
    m_selectTab = -1;
    if (closeIndex >= 0) m_files.erase(m_files.begin() + closeIndex);
    ImGui::End();
}

// Finds the .cpp/.h that contains REGISTER_COMPONENT(TypeName ...) in Plugins/ or Assets/
bool CodeViewerPanel::FindComponentSource(const std::string& typeName, std::string& outPath, int& outLine)
{
    std::error_code ec;
    std::string needle = "REGISTER_COMPONENT(" + typeName;
    std::string classNeedle = "BRICK_COMPONENT(" + typeName + ")";
    for (const char* root : { "Assets", "Plugins" }) {
        for (auto& e : fs::recursive_directory_iterator(root, ec)) {
            if (!e.is_regular_file(ec)) continue;
            std::string ext = e.path().extension().string();
            if (ext != ".cpp" && ext != ".h" && ext != ".hpp") continue;
            std::ifstream in(e.path());
            std::string line;
            int n = 0, classLine = 0;
            bool registered = false;
            while (std::getline(in, line)) {
                ++n;
                if (!classLine && line.find(classNeedle) != std::string::npos) classLine = n;
                if (line.find(needle) != std::string::npos && (line.size() == line.find(needle) + needle.size() ||
                    !std::isalnum((unsigned char)line[line.find(needle) + needle.size()]))) registered = true;
            }
            if (classLine) { outPath = e.path().generic_string(); outLine = classLine; return true; }   // the class itself
            if (registered && outPath.empty()) { outPath = e.path().generic_string(); outLine = 1; }
        }
    }
    return !outPath.empty();
}

} // namespace BE
