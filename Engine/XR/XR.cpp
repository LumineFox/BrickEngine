// XR.cpp - the engine's door for VR headsets (see XR.h).
#include "XR/XR.h"
#include "Graphics/VulkanLoader.h"
#include "Graphics/VulkanDevice.h"
#include "Graphics/VulkanGL.h"
#include "Graphics/GL.h"
#include "Project/Project.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <filesystem>
#include <cstring>
#include <algorithm>

#define XR_USE_GRAPHICS_API_VULKAN
#if defined(__ANDROID__)
  #include <jni.h>
  #include <android/native_activity.h>
  #include <android_native_app_glue.h>
  #include "Platform/Android/AndroidApp.h"
  #define XR_USE_PLATFORM_ANDROID
#endif
#include "openxr/include/openxr/openxr_platform.h"

#if !defined(_WIN32) && !defined(__ANDROID__)
  #include <dlfcn.h>
#endif

namespace fs = std::filesystem;

namespace BE {
namespace XR {

namespace {
    // OpenGL structures, written out here so the engine needs no GLX / WGL headers (same layout as openxr_platform.h)
    struct BindingGLXlib  { XrStructureType type; const void* next; void* xDisplay; uint32_t visualid; void* glxFBConfig; unsigned long glxDrawable; void* glxContext; };
    struct BindingGLWin32 { XrStructureType type; const void* next; void* hDC; void* hGLRC; };
    struct RequirementsGL { XrStructureType type; void* next; XrVersion minApiVersionSupported; XrVersion maxApiVersionSupported; };
    struct SwapchainImageGL { XrStructureType type; void* next; uint32_t image; };
    typedef XrResult (XRAPI_PTR* PFN_GetGLRequirements)(XrInstance, XrSystemId, RequirementsGL*);

    State       g_state = State::Off;
    bool        g_requested = false;
    std::string g_status = "VR is off (start with --VR to use a headset)";
    GraphicsBackend g_backend = GraphicsBackend::OpenGL;
    void*       g_lib = nullptr;
    PFN_xrGetInstanceProcAddr g_gipa = nullptr;
    XrInstance  g_instance = XR_NULL_HANDLE;
    XrSystemId  g_system = XR_NULL_SYSTEM_ID;
    std::vector<std::string> g_extensions;
    std::string g_runtime, g_systemName;

#if defined(_WIN32)
    BindingGLWin32 g_wgl {};
#elif !defined(__ANDROID__)
    BindingGLXlib  g_glx {};
#endif
    XrGraphicsBindingVulkan2KHR g_vk { XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR };
    const void* g_binding = nullptr;

    template<class F> F Proc(const char* name)
    {
        PFN_xrVoidFunction fn = nullptr;
        if (g_gipa) g_gipa(g_instance, name, &fn);
        return reinterpret_cast<F>(fn);
    }

    void Desktop(const std::string& why)
    {
        g_state = State::Desktop;
        g_status = "Desktop mode: " + why;
        Log::Warn("VR: %s - running in desktop mode (mouse + keyboard)", why.c_str());
    }

    // The OpenXR loader: next to the program (make / the Build window put it there), the engine's ThirdParty/openxr/bin, the system's
    bool LoadLoader(std::string& why)
    {
        std::vector<std::string> tries;
#if defined(_WIN32)
        tries = { Platform::ExecutableDirectory() + "/openxr_loader.dll",
                  Project::EngineDirectory() + "/ThirdParty/openxr/bin/windows-x64/openxr_loader.dll", "openxr_loader.dll" };
#elif defined(__ANDROID__)
        tries = { "libopenxr_loader.so" };
#else
        tries = { Platform::ExecutableDirectory() + "/libopenxr_loader.so.1",
                  Project::EngineDirectory() + "/ThirdParty/openxr/bin/linux-x64/libopenxr_loader.so.1", "libopenxr_loader.so.1" };
#endif
        std::string errors;
        for (const std::string& path : tries) {
            std::error_code ec;
            bool bare = path.find('/') == std::string::npos;
            if (!bare && !fs::exists(path, ec)) continue;
            std::string err;
            g_lib = Platform::OpenLibrary(path, err);
            if (!g_lib) { errors += "\n  " + path + ": " + err; continue; }
            g_gipa = (PFN_xrGetInstanceProcAddr)Platform::GetSymbol(g_lib, "xrGetInstanceProcAddr");
            if (g_gipa) { Log::Info("VR: OpenXR loader %s", path.c_str()); return true; }
            Platform::CloseLibrary(g_lib);
            g_lib = nullptr;
        }
        why = "the OpenXR loader isn't there (turn on Project Settings > Include VR Libraries for games)" + errors;
        return false;
    }

    // ---- Vulkan start-up through the runtime (XR_KHR_vulkan_enable2) ----
    VkResult HookInstance(const VkInstanceCreateInfo* info, VkInstance* out)
    {
        auto create = Proc<PFN_xrCreateVulkanInstanceKHR>("xrCreateVulkanInstanceKHR");
        if (!create) return VK_ERROR_INITIALIZATION_FAILED;
        XrVulkanInstanceCreateInfoKHR ci { XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR };
        ci.systemId = g_system;
        ci.pfnGetInstanceProcAddr = Vk::vkGetInstanceProcAddr;
        ci.vulkanCreateInfo = info;
        VkResult vr = VK_SUCCESS;
        XrResult r = create(g_instance, &ci, out, &vr);
        if (XR_FAILED(r)) { Log::Error("VR: the runtime couldn't make the Vulkan instance (%s)", ResultName(r).c_str()); return VK_ERROR_INITIALIZATION_FAILED; }
        return vr;
    }
    VkResult HookGpu(VkInstance instance, VkPhysicalDevice* out)
    {
        auto get = Proc<PFN_xrGetVulkanGraphicsDevice2KHR>("xrGetVulkanGraphicsDevice2KHR");
        if (!get) return VK_ERROR_INITIALIZATION_FAILED;
        XrVulkanGraphicsDeviceGetInfoKHR gi { XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR };
        gi.systemId = g_system;
        gi.vulkanInstance = instance;
        return XR_SUCCEEDED(get(g_instance, &gi, out)) ? VK_SUCCESS : VK_ERROR_INITIALIZATION_FAILED;
    }
    VkResult HookDevice(VkPhysicalDevice gpu, const VkDeviceCreateInfo* info, VkDevice* out)
    {
        auto create = Proc<PFN_xrCreateVulkanDeviceKHR>("xrCreateVulkanDeviceKHR");
        if (!create) return VK_ERROR_INITIALIZATION_FAILED;
        XrVulkanDeviceCreateInfoKHR ci { XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR };
        ci.systemId = g_system;
        ci.pfnGetInstanceProcAddr = Vk::vkGetInstanceProcAddr;
        ci.vulkanPhysicalDevice = gpu;
        ci.vulkanCreateInfo = info;
        VkResult vr = VK_SUCCESS;
        XrResult r = create(g_instance, &ci, out, &vr);
        if (XR_FAILED(r)) { Log::Error("VR: the runtime couldn't make the Vulkan device (%s)", ResultName(r).c_str()); return VK_ERROR_INITIALIZATION_FAILED; }
        return vr;
    }

    void DestroyInstance()
    {
        if (g_instance) { auto destroy = Proc<PFN_xrDestroyInstance>("xrDestroyInstance"); if (destroy) destroy(g_instance); }
        g_instance = XR_NULL_HANDLE;
        g_system = XR_NULL_SYSTEM_ID;
        VulkanHooks() = VulkanStartHooks();
    }
}

void Start(bool want, GraphicsBackend backend)
{
    g_requested = want;
    g_backend = backend;
    if (!want) { g_state = State::Off; return; }
    std::string why;
    if (!LoadLoader(why)) { Desktop(why); return; }

#if defined(__ANDROID__)
    // Android: the loader needs the app's Java VM and activity first
    if (auto init = Proc<PFN_xrInitializeLoaderKHR>("xrInitializeLoaderKHR")) {
        android_app* app = AndroidApp::App();
        XrLoaderInitInfoAndroidKHR li { XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR };
        li.applicationVM = app ? app->activity->vm : nullptr;
        li.applicationContext = app ? app->activity->clazz : nullptr;
        init((const XrLoaderInitInfoBaseHeaderKHR*)&li);
    }
#endif

    // which extensions the runtime has
    auto enumExt = Proc<PFN_xrEnumerateInstanceExtensionProperties>("xrEnumerateInstanceExtensionProperties");
    uint32_t count = 0;
    if (!enumExt || XR_FAILED(enumExt(nullptr, 0, &count, nullptr))) { Desktop("no OpenXR runtime is installed (SteamVR, Meta Quest Link, Monado / WiVRn ...)"); return; }
    std::vector<XrExtensionProperties> props(count, { XR_TYPE_EXTENSION_PROPERTIES });
    enumExt(nullptr, count, &count, props.data());
    auto has = [&](const char* n) { for (auto& p : props) if (!std::strcmp(p.extensionName, n)) return true; return false; };

    const char* gfx = backend == GraphicsBackend::Vulkan ? XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME : "XR_KHR_opengl_enable";
    if (!has(gfx)) { Desktop(std::string("the VR runtime can't draw with ") + BackendName(backend) + " (no " + gfx + ")"); return; }
    std::vector<const char*> enable = { gfx };
    for (const char* opt : { XR_EXT_HAND_TRACKING_EXTENSION_NAME, "XR_FB_display_refresh_rate", "XR_EXT_hand_interaction",
                             "XR_KHR_composition_layer_depth" })
        if (has(opt)) enable.push_back(opt);
#if defined(__ANDROID__)
    if (has(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME)) enable.push_back(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME);
#endif

    XrInstanceCreateInfo ci { XR_TYPE_INSTANCE_CREATE_INFO };
    std::snprintf(ci.applicationInfo.applicationName, sizeof(ci.applicationInfo.applicationName), "%s", "Brick Engine Game");
    std::snprintf(ci.applicationInfo.engineName, sizeof(ci.applicationInfo.engineName), "%s", "Brick Engine");
    ci.applicationInfo.applicationVersion = 1;
    ci.applicationInfo.engineVersion = 1;
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;      // 1.0: every runtime takes it
    ci.enabledExtensionCount = (uint32_t)enable.size();
    ci.enabledExtensionNames = enable.data();
#if defined(__ANDROID__)
    XrInstanceCreateInfoAndroidKHR android { XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR };
    if (android_app* app = AndroidApp::App()) {
        android.applicationVM = app->activity->vm;
        android.applicationActivity = app->activity->clazz;
        ci.next = &android;
    }
#endif
    auto create = Proc<PFN_xrCreateInstance>("xrCreateInstance");
    XrResult r = create ? create(&ci, &g_instance) : XR_ERROR_FUNCTION_UNSUPPORTED;
    if (XR_FAILED(r)) { g_instance = XR_NULL_HANDLE; Desktop("the VR runtime didn't start (" + ResultName(r) + ") - is it running?"); return; }
    for (const char* e : enable) g_extensions.push_back(e);

    XrInstanceProperties ip { XR_TYPE_INSTANCE_PROPERTIES };
    if (auto getProps = Proc<PFN_xrGetInstanceProperties>("xrGetInstanceProperties"); getProps && XR_SUCCEEDED(getProps(g_instance, &ip)))
        g_runtime = ip.runtimeName;

    XrSystemGetInfo si { XR_TYPE_SYSTEM_GET_INFO };
    si.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    r = Proc<PFN_xrGetSystem>("xrGetSystem")(g_instance, &si, &g_system);
    if (XR_FAILED(r)) {
        std::string runtime = g_runtime;
        DestroyInstance();
        Desktop(r == XR_ERROR_FORM_FACTOR_UNAVAILABLE ? "no headset found (" + runtime + " is running, but no headset is connected)"
                                                     : "the VR runtime has no headset (" + ResultName(r) + ")");
        return;
    }
    XrSystemProperties sp { XR_TYPE_SYSTEM_PROPERTIES };
    if (XR_SUCCEEDED(Proc<PFN_xrGetSystemProperties>("xrGetSystemProperties")(g_instance, g_system, &sp))) g_systemName = sp.systemName;

    // the GPU must start the way the runtime says
    if (backend == GraphicsBackend::Vulkan) {
        XrGraphicsRequirementsVulkan2KHR req { XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR };
        auto getReq = Proc<PFN_xrGetVulkanGraphicsRequirements2KHR>("xrGetVulkanGraphicsRequirements2KHR");
        if (!getReq || XR_FAILED(getReq(g_instance, g_system, &req))) { DestroyInstance(); Desktop("the VR runtime's Vulkan requirements are unavailable"); return; }
        std::string err;
        if (!Vk::OpenLoader(err)) { DestroyInstance(); Desktop("Vulkan isn't there: " + err); return; }
        VulkanHooks().createInstance = &HookInstance;
        VulkanHooks().pickGpu = &HookGpu;
        VulkanHooks().createDevice = &HookDevice;
    } else {
        RequirementsGL req { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR };
        auto getReq = Proc<PFN_GetGLRequirements>("xrGetOpenGLGraphicsRequirementsKHR");
        if (!getReq || XR_FAILED(getReq(g_instance, g_system, &req))) { DestroyInstance(); Desktop("the VR runtime's OpenGL requirements are unavailable"); return; }
    }
    g_state = State::Ready;
    g_status = "VR: " + g_runtime + (g_systemName.empty() ? "" : " (" + g_systemName + ")");
    Log::Info("%s", g_status.c_str());
}

// GLFW's native handles, looked up at run time (a GLFW without X11 / GLX simply doesn't have them)
#if defined(_WIN32)
extern "C" void* glfwGetWin32Window(GLFWwindow* window);
extern "C" void* glfwGetWGLContext(GLFWwindow* window);
extern "C" __declspec(dllimport) void* __stdcall GetDC(void* hwnd);
#endif

void GpuReady(GLFWwindow* window, GraphicsDevice& device)
{
    if (g_state != State::Ready) return;
    if (device.Backend() != g_backend) {          // e.g. Vulkan didn't start and the editor fell back to OpenGL
        DestroyInstance();
        Desktop(std::string("the GPU started with ") + BackendName(device.Backend()) + ", not " + BackendName(g_backend) + " as VR needs here");
        return;
    }
    if (g_backend == GraphicsBackend::Vulkan) {
        void *instance = nullptr, *gpu = nullptr, *dev = nullptr;
        uint32_t family = 0;
        if (!VulkanGL::XRHandles(instance, gpu, dev, family)) { DestroyInstance(); Desktop("the Vulkan renderer isn't running"); return; }
        g_vk.instance = (VkInstance)instance;
        g_vk.physicalDevice = (VkPhysicalDevice)gpu;
        g_vk.device = (VkDevice)dev;
        g_vk.queueFamilyIndex = family;
        g_vk.queueIndex = 0;
        g_binding = &g_vk;
        return;
    }
#if defined(_WIN32)
    g_wgl.type = XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR;
    g_wgl.hDC = GetDC(glfwGetWin32Window(window));
    g_wgl.hGLRC = glfwGetWGLContext(window);
    g_binding = &g_wgl;
#elif defined(__ANDROID__)
    (void)window;
    DestroyInstance();
    Desktop("Android games use Vulkan for VR");
#else
    using GetDisplay = void* (*)();
    using GetContext = void* (*)(GLFWwindow*);
    using GetDrawable = unsigned long (*)(GLFWwindow*);
    auto getDisplay = (GetDisplay)dlsym(RTLD_DEFAULT, "glfwGetX11Display");
    auto getContext = (GetContext)dlsym(RTLD_DEFAULT, "glfwGetGLXContext");
    auto getDrawable = (GetDrawable)dlsym(RTLD_DEFAULT, "glfwGetGLXWindow");
    void* display = getDisplay ? getDisplay() : nullptr;
    void* context = getContext ? getContext(window) : nullptr;
    if (!display || !context) {
        DestroyInstance();
        Desktop("VR with OpenGL needs the X11 window system - pick X11 in Project Settings > Linux, or Vulkan as the Graphics API");
        return;
    }
    g_glx.type = XR_TYPE_GRAPHICS_BINDING_OPENGL_XLIB_KHR;
    g_glx.xDisplay = display;
    g_glx.glxContext = context;
    g_glx.glxDrawable = getDrawable ? getDrawable(window) : 0;
    // the visual and frame buffer config of the context, if libGL tells us
    if (void* gl = dlopen("libGL.so.1", RTLD_NOW | RTLD_NOLOAD)) {
        using QueryContext = int (*)(void*, void*, int, int*);
        using ChooseConfig = void** (*)(void*, int, const int*, int*);
        using GetVisual = void* (*)(void*, void*);
        auto query = (QueryContext)dlsym(gl, "glXQueryContext");
        auto choose = (ChooseConfig)dlsym(gl, "glXChooseFBConfig");
        auto visualOf = (GetVisual)dlsym(gl, "glXGetVisualFromFBConfig");
        int id = 0, screen = 0, n = 0;
        const int GLX_FBCONFIG_ID = 0x8013, GLX_SCREEN = 0x800C;
        if (query && choose && query(display, context, GLX_FBCONFIG_ID, &id) == 0) {
            query(display, context, GLX_SCREEN, &screen);
            int attrs[] = { GLX_FBCONFIG_ID, id, 0 };
            if (void** configs = choose(display, screen, attrs, &n); configs && n > 0) {
                g_glx.glxFBConfig = configs[0];
                if (visualOf) if (void* vi = visualOf(display, configs[0])) g_glx.visualid = (uint32_t)*(unsigned long*)((char*)vi + sizeof(void*));
            }
        }
    }
    g_binding = &g_glx;
#endif
}

void Shutdown()
{
    DestroyInstance();
    if (g_lib) Platform::CloseLibrary(g_lib);
    g_lib = nullptr;
    g_gipa = nullptr;
    if (g_state == State::Ready) g_state = State::Off;
}

void ForceDesktop(const std::string& why)
{
    if (g_state == State::Ready) Desktop(why);
}

State              Current()       { return g_state; }
bool               Requested()     { return g_requested; }
const std::string& Status()        { return g_status; }
XrInstance         Instance()      { return g_instance; }
XrSystemId         System()        { return g_system; }
PFN_xrGetInstanceProcAddr GetProcAddr() { return g_gipa; }
GraphicsBackend    Backend()       { return g_backend; }
const void*        GraphicsBinding() { return g_binding; }
const std::string& RuntimeName()   { return g_runtime; }
const std::string& SystemName()    { return g_systemName; }
bool HasExtension(const char* name)
{
    return std::find(g_extensions.begin(), g_extensions.end(), std::string(name)) != g_extensions.end();
}

int64_t PickSwapchainFormat(const std::vector<int64_t>& offered)
{
    // the engine's pictures are 8-bit RGBA, already in display (sRGB) colours: an sRGB RGBA8 image takes them as they are
    std::vector<int64_t> order = g_backend == GraphicsBackend::Vulkan
        ? std::vector<int64_t>{ VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM }
        : std::vector<int64_t>{ 0x8C43 /*GL_SRGB8_ALPHA8*/, 0x8058 /*GL_RGBA8*/ };
    for (int64_t f : order) if (std::find(offered.begin(), offered.end(), f) != offered.end()) return f;
    return offered.empty() ? 0 : offered[0];
}

XrStructureType SwapchainImageType()
{
    return g_backend == GraphicsBackend::Vulkan ? XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR : XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
}
size_t SwapchainImageSize()
{
    return g_backend == GraphicsBackend::Vulkan ? sizeof(XrSwapchainImageVulkan2KHR) : sizeof(SwapchainImageGL);
}
uint64_t SwapchainImageHandle(const void* images, uint32_t index)
{
    if (g_backend == GraphicsBackend::Vulkan) return (uint64_t)(uintptr_t)((const XrSwapchainImageVulkan2KHR*)images)[index].image;
    return ((const SwapchainImageGL*)images)[index].image;
}

bool CopyToSwapchainImage(unsigned int texture, int width, int height, uint64_t image, int64_t format)
{
    if (g_backend == GraphicsBackend::Vulkan)
        return VulkanGL::CopyToImage(texture, image, width, height, format == VK_FORMAT_R8G8B8A8_SRGB || format == VK_FORMAT_R8G8B8A8_UNORM);
    // OpenGL: a framebuffer blit, with sRGB writes off so the bytes go in unchanged (both pictures start at the bottom)
    static GLuint read = 0, draw = 0;
    if (!read) { glGenFramebuffers(1, &read); glGenFramebuffers(1, &draw); }
    GLint oldRead = 0, oldDraw = 0;
    glGetIntegerv(0x8CAA /*GL_READ_FRAMEBUFFER_BINDING*/, &oldRead);
    glGetIntegerv(0x8CA6 /*GL_DRAW_FRAMEBUFFER_BINDING*/, &oldDraw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glBindFramebuffer(0x8CA9 /*GL_DRAW_FRAMEBUFFER*/, draw);
    glFramebufferTexture2D(0x8CA9, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, (GLuint)image, 0);
    glDisable(0x8DB9 /*GL_FRAMEBUFFER_SRGB*/);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glFramebufferTexture2D(0x8CA9, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)oldRead);
    glBindFramebuffer(0x8CA9, (GLuint)oldDraw);
    return true;
}

std::string ResultName(XrResult r)
{
    char buf[XR_MAX_RESULT_STRING_SIZE] = "";
    if (g_instance) if (auto toString = Proc<PFN_xrResultToString>("xrResultToString")) { toString(g_instance, r, buf); return buf; }
    return "XrResult " + std::to_string((int)r);
}

} // namespace XR
} // namespace BE
