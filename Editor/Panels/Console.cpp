// Logs window (bottom): every message the engine and your code print.
//   Error (red)    Log::Error, std::cerr / stderr, compiler errors, exceptions
//   Warn  (yellow) Log::Warn, compiler warnings
//   Info  (white)  Log::Info, printf, std::cout - any normal print
// Everything shown here is also written to the project's Log/ file.
#include "EditorApp.h"
#include "Project/Project.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include "imgui.h"
#include <cstring>
#include <map>

namespace BE {

void ConsolePanel::Draw(EditorApp& app)
{
    if (!ImGui::Begin("Logs", &app.showConsole)) { ImGui::End(); return; }

    std::vector<LogEntry> entries = Log::GetEntries();
    int infos = 0, warns = 0, errors = 0;
    for (auto& e : entries) {
        if (e.level == LogLevel::Info) ++infos; else if (e.level == LogLevel::Warning) ++warns; else ++errors;
    }

    if (ImGui::Button("Clear")) { Log::Clear(); m_selected = -1; }
    ImGui::SameLine(); ImGui::Checkbox("Collapse", &m_collapse);
    ImGui::SameLine(); ImGui::Checkbox("Clear on Play", &clearOnPlay);
    ImGui::SameLine(); ImGui::Checkbox("Auto-scroll", &m_autoScroll);
    ImGui::SameLine(); if (ImGui::Button("Open Log File")) Platform::OpenExternally(Project::Directory() + "/" + Log::FilePath());
    ImGui::SameLine();
    char label[32];
    std::snprintf(label, sizeof(label), "Info %d", infos);   ImGui::Checkbox(label, &m_showInfo);  ImGui::SameLine();
    std::snprintf(label, sizeof(label), "Warn %d", warns);   ImGui::Checkbox(label, &m_showWarn);  ImGui::SameLine();
    std::snprintf(label, sizeof(label), "Error %d", errors); ImGui::Checkbox(label, &m_showError); ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "Filter...", m_filter, sizeof(m_filter));
    ImGui::Separator();

    float detailH = m_selected >= 0 ? ImGui::GetTextLineHeightWithSpacing() * 5 : 0.0f;
    ImGui::BeginChild("##log", ImVec2(0, -detailH), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

    std::map<std::string, int> counts;   // for Collapse
    if (m_collapse) for (auto& e : entries) counts[e.message]++;
    std::map<std::string, bool> shown;

    for (int i = 0; i < (int)entries.size(); ++i) {
        const LogEntry& e = entries[(size_t)i];
        if ((e.level == LogLevel::Info && !m_showInfo) || (e.level == LogLevel::Warning && !m_showWarn) ||
            (e.level == LogLevel::Error && !m_showError)) continue;
        if (m_filter[0] && e.message.find(m_filter) == std::string::npos) continue;
        if (m_collapse) { if (shown[e.message]) continue; shown[e.message] = true; }

        ImVec4 color = e.level == LogLevel::Error   ? ImVec4(1.0f, 0.45f, 0.42f, 1.0f)
                     : e.level == LogLevel::Warning ? ImVec4(1.0f, 0.82f, 0.35f, 1.0f)
                                                    : ImVec4(0.85f, 0.85f, 0.85f, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        const char* tag = e.level == LogLevel::Error ? "Error" : e.level == LogLevel::Warning ? "Warn " : "Info ";
        char line[64];
        std::snprintf(line, sizeof(line), "%s  %7.2fs   ", tag, e.time);
        std::string first = e.message.substr(0, e.message.find('\n'));
        std::string text = std::string(line) + first;
        if (m_collapse && counts[e.message] > 1) text += "   (x" + std::to_string(counts[e.message]) + ")";
        ImGui::PushID(i);
        if (ImGui::Selectable(text.c_str(), m_selected == i)) m_selected = i;
        if (ImGui::BeginPopupContextItem()) {
            if (ImGui::MenuItem("Copy")) ImGui::SetClipboardText(e.message.c_str());
            ImGui::EndPopup();
        }
        ImGui::PopID();
        ImGui::PopStyleColor();
    }
    if (m_autoScroll && entries.size() != m_lastCount) ImGui::SetScrollHereY(1.0f);
    m_lastCount = entries.size();
    ImGui::EndChild();

    // Full text of the selected message (multi-line compiler errors)
    if (m_selected >= 0 && m_selected < (int)entries.size()) {
        ImGui::Separator();
        ImGui::BeginChild("##detail");
        ImGui::TextWrapped("%s", entries[(size_t)m_selected].message.c_str());
        ImGui::EndChild();
    } else m_selected = -1;

    ImGui::End();
}

} // namespace BE
