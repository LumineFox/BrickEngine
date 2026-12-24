// =============================================================================
//  Hardware.h  -  what this computer has (processor threads, memory, graphics card) and how many
//  quality points (-2 .. 10, see Project/QualityLevels.h) that's worth.
//
//  Header-only and engine-free: the game launcher (Tools/GameLauncher) uses it before the game starts,
//  the editor shows it in Project Settings > Quality, and scripts can ask for it (Quality::DetectPoints).
//  It asks the OS only - no graphics device is started:
//    Linux:   /proc/meminfo, /sys/class/drm (vendor, AMD video memory), nvidia-smi for NVIDIA video memory
//    Windows: GlobalMemoryStatusEx, DXGI (dxgi.dll, loaded when needed) for the card and its video memory
// =============================================================================
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <dxgi.h>
#else
  #include <dirent.h>
  #include <cstring>
#endif

namespace BE {

struct HardwareInfo {
    int         threads = 0;            // processor threads
    int         memoryMB = 0;           // system memory
    std::string gpuName;                // e.g. "NVIDIA (10de:28e1)" or the DXGI description
    unsigned    gpuVendor = 0;          // PCI vendor: 0x10de NVIDIA, 0x1002 AMD, 0x8086 Intel
    bool        gpuDiscrete = false;    // its own video memory (a graphics card), not built into the processor
    bool        gpuSoftware = false;    // drawn by the processor (no real GPU, or a virtual machine's)
    int         videoMemoryMB = 0;      // 0 = unknown
};

namespace HardwareDetail {
#if !defined(_WIN32)
    inline std::string ReadLine(const std::string& path)
    {
        std::string s;
        if (FILE* f = std::fopen(path.c_str(), "r")) {
            char buf[256];
            if (std::fgets(buf, sizeof(buf), f)) s = buf;
            std::fclose(f);
        }
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
        return s;
    }
    inline bool IsIntelArc(unsigned device) { return (device & 0xff00) == 0x5600 || (device & 0xfff0) == 0xe200 || (device & 0xff00) == 0x4f00; }
#endif
}

inline HardwareInfo DetectHardware()
{
    HardwareInfo h;
    h.threads = (int)std::thread::hardware_concurrency();
#if defined(_WIN32)
    MEMORYSTATUSEX ms {};
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) h.memoryMB = (int)(ms.ullTotalPhys / (1024ull * 1024ull));
    // DXGI: the adapter with the most video memory of its own (skipping the software one)
    if (HMODULE dxgi = LoadLibraryW(L"dxgi.dll")) {
        typedef HRESULT (WINAPI *CreateFactory1)(REFIID, void**);
        auto create = (CreateFactory1)(void*)GetProcAddress(dxgi, "CreateDXGIFactory1");
        IDXGIFactory1* factory = nullptr;
        static const GUID iidFactory1 = { 0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 } };
        if (create && SUCCEEDED(create(iidFactory1, (void**)&factory)) && factory) {
            IDXGIAdapter1* adapter = nullptr;
            SIZE_T best = 0;
            bool any = false;
            for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
                DXGI_ADAPTER_DESC1 d {};
                if (SUCCEEDED(adapter->GetDesc1(&d))) {
                    bool software = (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0 || d.VendorId == 0x1414;   // Microsoft Basic Render
                    if (!software && (!any || d.DedicatedVideoMemory > best)) {
                        any = true;
                        best = d.DedicatedVideoMemory;
                        char name[128] = {};
                        WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, name, sizeof(name) - 1, nullptr, nullptr);
                        h.gpuName = name;
                        h.gpuVendor = d.VendorId;
                        h.videoMemoryMB = (int)(d.DedicatedVideoMemory / (1024 * 1024));
                        // integrated graphics report a small "dedicated" carve-out (128 - 512 MB)
                        h.gpuDiscrete = h.videoMemoryMB >= 1536;
                    }
                }
                adapter->Release();
            }
            factory->Release();
            if (!any) { h.gpuSoftware = true; h.gpuName = "Microsoft Basic Render Driver (no graphics driver)"; }
        }
        FreeLibrary(dxgi);
    }
#else
    using namespace HardwareDetail;
    if (FILE* f = std::fopen("/proc/meminfo", "r")) {
        char line[256];
        while (std::fgets(line, sizeof(line), f)) {
            unsigned long long kb = 0;
            if (std::sscanf(line, "MemTotal: %llu kB", &kb) == 1) { h.memoryMB = (int)(kb / 1024); break; }
        }
        std::fclose(f);
    }
    // /sys/class/drm/cardN/device: the graphics devices; the best one counts
    int bestRank = -1;
    if (DIR* dir = opendir("/sys/class/drm")) {
        while (dirent* e = readdir(dir)) {
            const char* n = e->d_name;
            if (std::strncmp(n, "card", 4) != 0 || std::strchr(n, '-')) continue;   // card0, not card0-HDMI-A-1
            std::string dev = std::string("/sys/class/drm/") + n + "/device/";
            unsigned vendor = (unsigned)std::strtoul(ReadLine(dev + "vendor").c_str(), nullptr, 16);
            unsigned device = (unsigned)std::strtoul(ReadLine(dev + "device").c_str(), nullptr, 16);
            if (!vendor) continue;
            bool discrete = false;
            int vram = 0;
            if (vendor == 0x1002) {                                    // AMD: the driver says how much video memory
                long long bytes = std::atoll(ReadLine(dev + "mem_info_vram_total").c_str());
                vram = (int)(bytes / (1024 * 1024));
                discrete = vram >= 1536;                               // APUs report a small carve-out
            } else if (vendor == 0x10de) {                             // NVIDIA: always a card of its own
                discrete = true;
            } else if (vendor == 0x8086) {                             // Intel: built in, except Arc cards
                discrete = IsIntelArc(device);
                if (discrete) vram = 8192;
            }
            bool known = vendor == 0x1002 || vendor == 0x10de || vendor == 0x8086;
            int rank = !known ? 0 : (discrete ? 2 : 1);
            if (rank > bestRank) {
                bestRank = rank;
                char name[64];
                std::snprintf(name, sizeof(name), "%s (%04x:%04x)",
                              vendor == 0x10de ? "NVIDIA" : vendor == 0x1002 ? "AMD" : vendor == 0x8086 ? "Intel" : "Other", vendor, device);
                h.gpuName = name;
                h.gpuVendor = vendor;
                h.gpuDiscrete = discrete;
                h.videoMemoryMB = vram;
                h.gpuSoftware = !known;                                // a virtual machine's graphics (virtio, VMware, ...)
            }
        }
        closedir(dir);
    }
    if (bestRank < 0) { h.gpuSoftware = true; h.gpuName = "none found (drawn by the processor)"; }
    if (h.gpuVendor == 0x10de && h.videoMemoryMB == 0) {               // NVIDIA's own tool knows the video memory
        const char* smi = "/usr/bin/nvidia-smi";
        if (FILE* p = popen((std::string(smi) + " --query-gpu=memory.total --format=csv,noheader,nounits 2>/dev/null").c_str(), "r")) {
            char buf[64] = {};
            if (std::fgets(buf, sizeof(buf), p)) h.videoMemoryMB = std::atoi(buf);
            pclose(p);
        }
    }
#endif
    return h;
}

// Quality points for this hardware: graphics 0..6 + processor -1..2 + memory -1..2, from -2 up to 10.
// No real GPU (software drawing) is always -2.
inline int HardwareScore(const HardwareInfo& h)
{
    if (h.gpuSoftware) return -2;
    int gpu;
    if (h.gpuDiscrete) {
        int v = h.videoMemoryMB ? h.videoMemoryMB : 4096;              // unknown: a typical card
        gpu = v >= 7900 ? 6 : v >= 5900 ? 5 : v >= 3900 ? 4 : v >= 1900 ? 3 : 2;
    } else {
        gpu = 1;                                                       // built into the processor
    }
    int cpu = h.threads >= 12 ? 2 : h.threads >= 8 ? 1 : h.threads >= 4 ? 0 : -1;
    int mem = h.memoryMB >= 15000 ? 2 : h.memoryMB >= 7500 ? 1 : h.memoryMB >= 3500 ? 0 : -1;
    int p = gpu + cpu + mem;
    return p < -2 ? -2 : (p > 10 ? 10 : p);
}

// One line for Settings.json / the editor: "Intel (8086:a7a0), 16 threads, 15 GB" ...
inline std::string HardwareSummary(const HardwareInfo& h)
{
    std::string out = h.gpuName;
    if (h.videoMemoryMB) out += " " + std::to_string(h.videoMemoryMB >= 1024 ? (h.videoMemoryMB + 512) / 1024 : 1) + " GB";
    out += ", " + std::to_string(h.threads) + " threads, " + std::to_string((h.memoryMB + 512) / 1024) + " GB memory";
    for (char& c : out) if (c == '"' || c == '\\' || (unsigned char)c < 32) c = '\'';   // safe inside JSON
    return out;
}

} // namespace BE
