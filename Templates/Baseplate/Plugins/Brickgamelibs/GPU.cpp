#include "Brickgamelibs/GPU.h"
#include "Graphics/GraphicsDevice.h"
#include "Graphics/GpuCaps.h"

namespace BE {

// What the engine is drawing with. Before the device starts (or in tools without a window)
// fall back to what the OpenGL detection found, else "unknown".
static GraphicsDeviceInfo Current()
{
    if (GraphicsDevice* device = GraphicsDevice::Active()) return device->Info();
    GraphicsDeviceInfo info;
    const GpuCaps& caps = GpuCaps::Get();
    if (caps.major > 0) {
        info.backend = GraphicsBackend::OpenGL;
        info.api = caps.VersionString();
        info.deviceName = caps.renderer;
        info.driver = caps.vendor;
    }
    return info;
}

std::string GPU::API()
{
    GraphicsDeviceInfo info = Current();
    return info.api.empty() ? "unknown" : BackendName(info.backend);
}

std::string GPU::Version()
{
    std::string v = Current().api;
    return v.empty() ? "unknown" : v;
}

std::string GPU::Name()
{
    std::string name = Current().deviceName;
    size_t slash = name.find('/');             // OpenGL adds "/PCIe/SSE2" on NVIDIA
    if (slash != std::string::npos) name.erase(slash);
    while (!name.empty() && name.back() == ' ') name.pop_back();
    return name.empty() ? "unknown GPU" : name;
}

std::string GPU::Type()     { return Current().deviceType; }
std::string GPU::Driver()   { return Current().driver; }
bool GPU::IsVulkan()        { GraphicsDeviceInfo i = Current(); return !i.api.empty() && i.backend == GraphicsBackend::Vulkan; }
bool GPU::IsOpenGL()        { GraphicsDeviceInfo i = Current(); return !i.api.empty() && i.backend == GraphicsBackend::OpenGL; }
std::string GPU::Summary()  { return Version() + " on " + Name(); }

void GPU::SetTripleBuffering(bool on)  { GraphicsDevice::ApplyVSync(on); }
bool GPU::TripleBuffering()            { return GraphicsDevice::VSyncOn(); }
void GPU::SetVSync(bool on)            { SetTripleBuffering(on); }
bool GPU::VSync()                      { return TripleBuffering(); }
void GPU::SetFrameRateLimit(int fps)   { GraphicsDevice::SetFrameRateLimit(fps); }
int  GPU::FrameRateLimit()             { return GraphicsDevice::FrameRateLimit(); }

} // namespace BE
