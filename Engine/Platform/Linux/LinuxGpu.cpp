// Linux: which graphics cards are in the computer, and running OpenGL on a chosen one.
//   Mesa drivers (AMD, Intel, nouveau): DRI_PRIME=pci-0000_01_00_0
//   NVIDIA's own driver:                PRIME render offload (__NV_PRIME_RENDER_OFFLOAD=1)
// Both are read when OpenGL / Vulkan start, so this runs before glfwInit. Variables the
// user already set (e.g. "DRI_PRIME=1 ./BrickEditor") are left alone.
#if !defined(_WIN32)
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cstdlib>

namespace BE {
namespace Platform {

static std::string ReadLine(const std::filesystem::path& p)
{
    std::ifstream f(p);
    std::string s;
    std::getline(f, s);
    return s;
}

std::vector<PciGpu> ListGpus()
{
    namespace fs = std::filesystem;
    std::vector<PciGpu> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/sys/class/drm", ec)) {
        std::string name = e.path().filename().string();      // card0, card1 (not card0-HDMI-A-1)
        if (name.rfind("card", 0) != 0 || name.find('-') != std::string::npos) continue;
        fs::path dev = e.path() / "device";
        PciGpu g;
        g.vendorId = (unsigned)std::strtoul(ReadLine(dev / "vendor").c_str(), nullptr, 16);
        g.deviceId = (unsigned)std::strtoul(ReadLine(dev / "device").c_str(), nullptr, 16);
        if (!g.vendorId) continue;
        std::ifstream uevent(dev / "uevent");
        for (std::string line; std::getline(uevent, line);)
            if (line.rfind("PCI_SLOT_NAME=", 0) == 0) g.slot = line.substr(14);
        g.driver = fs::read_symlink(dev / "driver", ec).filename().string();
        g.primary = ReadLine(dev / "boot_vga") == "1";
        if (g.slot.empty()) continue;                          // not a PCI card (e.g. virtual display)
        if (std::none_of(out.begin(), out.end(), [&](const PciGpu& o) { return o.slot == g.slot; })) out.push_back(g);
    }
    std::sort(out.begin(), out.end(), [](const PciGpu& a, const PciGpu& b) { return a.slot < b.slot; });
    return out;
}

void PreferGpu(int preference, const PciGpu* card)
{
    std::vector<PciGpu> gpus = ListGpus();
    if (gpus.size() < 2) return;                               // only one card: nothing to choose
    const PciGpu* target = nullptr;
    if (card) {
        for (const PciGpu& g : gpus) if (g.slot == card->slot) target = &g;
    } else if (preference == 1) {                              // power saving: Intel, or the one the PC started on
        for (const PciGpu& g : gpus) if (g.vendorId == 0x8086) target = &g;
        if (!target) for (const PciGpu& g : gpus) if (g.primary) target = &g;
    } else if (preference == 2) {                              // high performance: not Intel, not the boot card
        for (const PciGpu& g : gpus) if (g.vendorId != 0x8086 && !g.primary) { target = &g; break; }
        if (!target) for (const PciGpu& g : gpus) if (g.vendorId != 0x8086) { target = &g; break; }
    }
    if (!target) return;
    if (std::getenv("DRI_PRIME") || std::getenv("__NV_PRIME_RENDER_OFFLOAD")) {
        Log::Info("Graphics card: DRI_PRIME / __NV_PRIME_RENDER_OFFLOAD already set outside the editor - using that");
        return;
    }
    if (target->primary && target->driver != "nvidia") return;  // the default card already
    if (target->driver == "nvidia") {
        if (target->primary) return;
        setenv("__NV_PRIME_RENDER_OFFLOAD", "1", 0);
        setenv("__GLX_VENDOR_LIBRARY_NAME", "nvidia", 0);
        setenv("__VK_LAYER_NV_optimus", "NVIDIA_only", 0);
        Log::Info("Graphics card: NVIDIA %04x:%04x at %s (PRIME render offload)", target->vendorId, target->deviceId, target->slot.c_str());
    } else {
        std::string tag = "pci-" + target->slot;              // 0000:01:00.0 -> pci-0000_01_00_0
        std::replace(tag.begin(), tag.end(), ':', '_');
        std::replace(tag.begin(), tag.end(), '.', '_');
        setenv("DRI_PRIME", tag.c_str(), 0);
        Log::Info("Graphics card: %04x:%04x at %s (DRI_PRIME=%s)", target->vendorId, target->deviceId, target->slot.c_str(), tag.c_str());
    }
}

} // namespace Platform
} // namespace BE
#endif
