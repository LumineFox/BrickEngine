// Windows: which graphics cards are in the computer, and the per-app GPU preference
// (the same switch as Settings > System > Display > Graphics). Windows applies it when a
// program starts, so a change in Project Settings works from the next editor start.
// NVIDIA Control Panel / AMD Software settings for BrickEditor.exe take priority over it.
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace BE {
namespace Platform {

std::vector<PciGpu> ListGpus()
{
    std::vector<PciGpu> out;
    DISPLAY_DEVICEA dd;
    dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesA(nullptr, i, &dd, 0); ++i, dd.cb = sizeof(dd)) {
        PciGpu g;
        g.slot = dd.DeviceString;                               // adapter name, e.g. "NVIDIA GeForce RTX 3060"
        std::string id = dd.DeviceID;                           // "PCI\VEN_10DE&DEV_2504&SUBSYS_..."
        size_t v = id.find("VEN_"), d = id.find("DEV_");
        if (v != std::string::npos) g.vendorId = (unsigned)std::strtoul(id.substr(v + 4, 4).c_str(), nullptr, 16);
        if (d != std::string::npos) g.deviceId = (unsigned)std::strtoul(id.substr(d + 4, 4).c_str(), nullptr, 16);
        g.primary = (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0;
        if (!g.vendorId || g.vendorId == 0x1414) continue;      // 0x1414: Microsoft Basic Display
        auto same = std::find_if(out.begin(), out.end(), [&](const PciGpu& o) { return o.slot == g.slot; });
        if (same == out.end()) out.push_back(g);
        else same->primary = same->primary || g.primary;        // one entry per monitor output: merge
    }
    return out;
}

void PreferGpu(int preference, const PciGpu* card)
{
    if (card) preference = card->vendorId == 0x8086 ? 1 : 2;   // Windows can only pick "power saving" or "high performance"
    char exe[MAX_PATH] = {};
    if (!GetModuleFileNameA(nullptr, exe, MAX_PATH)) return;
    HKEY key = nullptr;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\Microsoft\\DirectX\\UserGpuPreferences", 0, nullptr, 0,
                        KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
    char current[64] = {};
    DWORD size = sizeof(current) - 1, type = 0;
    bool had = RegQueryValueExA(key, exe, nullptr, &type, (BYTE*)current, &size) == ERROR_SUCCESS;
    std::string want = preference == 0 ? "" : "GpuPreference=" + std::to_string(preference) + ";";
    if (want.empty()) { if (had) RegDeleteValueA(key, exe); }
    else if (!had || want != current) {
        RegSetValueExA(key, exe, 0, REG_SZ, (const BYTE*)want.c_str(), (DWORD)want.size() + 1);
        Log::Info("Graphics card: Windows GPU preference set to %s (applies from the next editor start)",
                  preference == 1 ? "power saving" : "high performance");
    }
    RegCloseKey(key);
}

} // namespace Platform
} // namespace BE
#endif
