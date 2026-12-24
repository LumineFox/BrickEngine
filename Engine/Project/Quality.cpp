#include "Project/Quality.h"
#include "Platform/Hardware.h"
#include "Scripting/LuaApi.h"
#include "Core/JsonReflect.h"
#include "Core/Files.h"
#include "Core/Log.h"
#include "Graphics/GraphicsDevice.h"
#include "Project/ProjectSettings.h"
#include <algorithm>
#include <filesystem>

namespace BE {
namespace Quality {

namespace {
    QualityLevel g_q;              // all allowed (QualityLevel's defaults) until a game loads its settings
    bool g_active = false;
    int  g_projectFpsLimit = -1;   // the game's own FPS Limit (Project Settings), remembered at Load
    bool g_projectSync = true;     // ... and its Triple Buffering
    std::string g_detected;

    // name in Settings.json -> the value (bools as 0/1)
    struct Entry { const char* name; float* f; int* i; bool* b; float lo, hi; };
    std::vector<Entry> Entries(QualityLevel& q)
    {
        return {
            { "Render Scale",          &q.renderScale, nullptr, nullptr, 0.25f, 1.0f },
            { "Shadows",               nullptr, nullptr, &q.shadows, 0, 1 },
            { "Shadow Resolution",     nullptr, &q.shadowResolution, nullptr, 0, 2 },
            { "Shadow Distance",       &q.shadowDistance, nullptr, nullptr, 0.1f, 4.0f },
            { "Post Processing",       nullptr, nullptr, &q.postProcessing, 0, 1 },
            { "Anti-aliasing",         nullptr, nullptr, &q.fxaa, 0, 1 },
            { "Bloom",                 nullptr, nullptr, &q.bloom, 0, 1 },
            { "Motion Blur",           nullptr, nullptr, &q.motionBlur, 0, 1 },
            { "Depth of Field",        nullptr, nullptr, &q.depthOfField, 0, 1 },
            { "Ambient Occlusion",     nullptr, nullptr, &q.ambientOcclusion, 0, 1 },
            { "Anisotropic Filtering", nullptr, nullptr, &q.anisotropic, 0, 1 },
            { "Triple Buffering",      nullptr, nullptr, &q.vsync, 0, 1 },
            { "FPS Limit",             nullptr, &q.frameRateLimit, nullptr, 0, 1000 },
        };
    }
    void Put(const Entry& e, double v)
    {
        v = std::max((double)e.lo, std::min((double)e.hi, v));
        if (e.f) *e.f = (float)v;
        if (e.i) *e.i = (int)v;
        if (std::string(e.name) == "FPS Limit" && *e.i > 0) *e.i = std::max(*e.i, +GraphicsDevice::kMinFrameRateLimit);   // 0 = none
        if (e.b) *e.b = v != 0.0;
    }
    // names from older versions (Settings.json files and scripts still use them)
    std::string NameNow(const std::string& name) { return name == "VSync" ? "Triple Buffering" : name; }
}

const QualityLevel& Get() { return g_q; }
QualityLevel& Edit() { return g_q; }
bool Active() { return g_active; }
int  Points() { return g_q.points; }

void SetPoints(int points) { g_q = QualityForPoints(points); }

bool Set(const std::string& asked, double value)
{
    const std::string name = NameNow(asked);
    if (name == "Points") { SetPoints((int)value); return true; }
    for (const Entry& e : Entries(g_q)) if (name == e.name) { Put(e, value); return true; }
    return false;
}

bool GetValue(const std::string& asked, double& value)
{
    const std::string name = NameNow(asked);
    if (name == "Points") { value = g_q.points; return true; }
    for (const Entry& e : Entries(g_q)) if (name == e.name) {
        value = e.f ? (double)*e.f : e.i ? (double)*e.i : (*e.b ? 1.0 : 0.0);
        return true;
    }
    return false;
}

std::vector<std::string> Names()
{
    std::vector<std::string> n { "Points" };
    for (const Entry& e : Entries(g_q)) n.push_back(e.name);
    return n;
}

std::string FilePath() { return LuaApi::SaveFolder() + "/Settings.json"; }

bool Load(int defaultPoints)
{
    g_active = true;
    if (g_projectFpsLimit < 0) {
        g_projectFpsLimit = ProjectSettings::Get().FrameRateLimit();
        g_projectSync = ProjectSettings::Get().vsync;
    }
    std::string text;
    std::error_code ec;
    if (std::filesystem::exists(FilePath(), ec) && Files::ReadAll(FilePath(), text, 1 << 20)) {
        try {
            Json j = Json::parse(text);
            QualityLevel q = QualityForPoints(j.value("Points", defaultPoints));
            for (const Entry& e : Entries(q)) {
                auto it = j.find(e.name);
                if (it == j.end() && e.b == &q.vsync) it = j.find("VSync");
                if (it == j.end()) continue;
                if (it->is_boolean()) Put(e, it->get<bool>() ? 1.0 : 0.0);
                else if (it->is_number()) Put(e, it->get<double>());
            }
            g_q = q;
            g_detected = j.value("Detected", std::string());
            Log::Info("Quality: %d points (%s) from Settings.json%s%s", g_q.points, QualityPointsName(g_q.points),
                      g_detected.empty() ? "" : " - ", g_detected.c_str());
            return true;
        } catch (const std::exception& e) {
            Log::Warn("Settings.json is broken (%s) - making it again", e.what());
        }
    }
    // no Settings.json yet: a game without a launcher uses the points set in the editor
    g_q = QualityForPoints(defaultPoints);
    Log::Info("Quality: %d points (%s), the game's default - written to %s", g_q.points, QualityPointsName(g_q.points), FilePath().c_str());
    return Save();
}

bool Save()
{
    std::error_code ec;
    std::filesystem::create_directories(LuaApi::SaveFolder(), ec);
    return Files::WriteAtomic(FilePath(), QualityToJson(g_q, g_detected));
}

void ApplyNow()
{
    int game = g_projectFpsLimit < 0 ? ProjectSettings::Get().FrameRateLimit() : g_projectFpsLimit;
    int limit = g_q.frameRateLimit > 0 && (game == 0 || g_q.frameRateLimit < game) ? g_q.frameRateLimit : game;
    GraphicsDevice::ApplyVSync(g_q.vsync && g_projectSync);      // (off in Project Settings stays off, like the rest)
    GraphicsDevice::SetFrameRateLimit(limit);
}

int DetectPoints() { return HardwareScore(DetectHardware()); }
std::string DetectSummary() { return HardwareSummary(DetectHardware()); }

} // namespace Quality
} // namespace BE
