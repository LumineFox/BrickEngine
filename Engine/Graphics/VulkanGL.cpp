// VulkanGL.cpp - the engine's OpenGL function table carried out with Vulkan. See VulkanGL.h.
#include "Graphics/VulkanGL.h"
#include "Graphics/VulkanDevice.h"
#include "Graphics/VulkanGLShader.h"
#include "Graphics/GL.h"
#include "Core/Log.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

namespace BE {
namespace VulkanGL {
namespace {
using namespace Vk;

// ---- OpenGL constants the backend understands beyond the ones in GL.h --------------------------
enum : GLenum {
    X_NEVER = 0x0200, X_EQUAL = 0x0202, X_GREATER = 0x0204, X_NOTEQUAL = 0x0205, X_GEQUAL = 0x0206, X_ALWAYS = 0x0207,
    X_SRC_COLOR = 0x0300, X_ONE_MINUS_SRC_COLOR = 0x0301, X_DST_ALPHA = 0x0304, X_ONE_MINUS_DST_ALPHA = 0x0305,
    X_ONE_MINUS_DST_COLOR = 0x0307, X_SRC_ALPHA_SATURATE = 0x0308,
    X_FUNC_ADD = 0x8006, X_MIN = 0x8007, X_MAX = 0x8008, X_FUNC_SUBTRACT = 0x800A, X_FUNC_REVERSE_SUBTRACT = 0x800B,
    X_BLEND_DST_RGB = 0x80C8, X_BLEND_SRC_RGB = 0x80C9, X_BLEND_DST_ALPHA = 0x80CA, X_BLEND_SRC_ALPHA = 0x80CB,
    X_BLEND_EQUATION_RGB = 0x8009, X_BLEND_EQUATION_ALPHA = 0x883D,
    X_POINTS = 0x0000, X_LINE_STRIP = 0x0003, X_TRIANGLE_STRIP = 0x0005, X_TRIANGLE_FAN = 0x0006,
    X_POINT = 0x1B00, X_FRONT = 0x0404,
    X_SCISSOR_BOX = 0x0C10, X_SCISSOR_TEST = 0x0C11, X_STENCIL_TEST = 0x0B90, X_POLYGON_MODE = 0x0B40,
    X_CULL_FACE_MODE = 0x0B45, X_LINE_WIDTH = 0x0B21, X_DEPTH_WRITEMASK = 0x0B72, X_DEPTH_FUNC = 0x0B74,
    X_DEPTH_CLEAR_VALUE = 0x0B73,
    X_ACTIVE_TEXTURE = 0x84E0, X_CURRENT_PROGRAM = 0x8B8D, X_TEXTURE_BINDING_2D = 0x8069,
    X_ARRAY_BUFFER_BINDING = 0x8894, X_ELEMENT_ARRAY_BUFFER_BINDING = 0x8895, X_VERTEX_ARRAY_BINDING = 0x85B5,
    X_SAMPLER_BINDING = 0x8919, X_READ_FRAMEBUFFER_BINDING = 0x8CAA, X_RENDERBUFFER_BINDING = 0x8CA7,
    X_UNIFORM_BUFFER_BINDING = 0x8A28, X_PIXEL_UNPACK_BUFFER_BINDING = 0x88EF, X_PIXEL_PACK_BUFFER_BINDING = 0x88ED,
    X_UNPACK_ROW_LENGTH = 0x0CF2, X_UNPACK_SKIP_ROWS = 0x0CF3, X_UNPACK_SKIP_PIXELS = 0x0CF4,
    X_PACK_ROW_LENGTH = 0x0D02, X_PACK_ALIGNMENT = 0x0D05,
    X_CONTEXT_PROFILE_MASK = 0x9126, X_CONTEXT_FLAGS = 0x821E,
    X_MAX_TEXTURE_IMAGE_UNITS = 0x8872, X_MAX_COMBINED_TEXTURE_IMAGE_UNITS = 0x8B4D, X_MAX_VERTEX_ATTRIBS = 0x8869,
    X_MAX_UNIFORM_BUFFER_BINDINGS = 0x8A2F, X_MAX_UNIFORM_BLOCK_SIZE = 0x8A30, X_UNIFORM_BUFFER_OFFSET_ALIGNMENT = 0x8A34,
    X_MAX_RENDERBUFFER_SIZE = 0x84E8, X_MAX_VIEWPORT_DIMS = 0x0D3A, X_MAX_DRAW_BUFFERS = 0x8824, X_MAX_COLOR_ATTACHMENTS = 0x8CDF,
    X_VERTEX_ATTRIB_ARRAY_ENABLED = 0x8622, X_VERTEX_ATTRIB_ARRAY_SIZE = 0x8623, X_VERTEX_ATTRIB_ARRAY_STRIDE = 0x8624,
    X_VERTEX_ATTRIB_ARRAY_TYPE = 0x8625, X_VERTEX_ATTRIB_ARRAY_NORMALIZED = 0x886A, X_VERTEX_ATTRIB_ARRAY_POINTER = 0x8645,
    X_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING = 0x889F,
    X_TEXTURE_WIDTH = 0x1000, X_TEXTURE_HEIGHT = 0x1001, X_TEXTURE_INTERNAL_FORMAT = 0x1003,
    X_TEXTURE_COMPARE_MODE = 0x884C, X_TEXTURE_COMPARE_FUNC = 0x884D,
    X_TEXTURE_MIN_LOD = 0x813A, X_TEXTURE_MAX_LOD = 0x813B, X_TEXTURE_BASE_LEVEL = 0x813C, X_TEXTURE_MAX_LEVEL = 0x813D,
    X_NEAREST_MIPMAP_NEAREST = 0x2700, X_LINEAR_MIPMAP_NEAREST = 0x2701, X_NEAREST_MIPMAP_LINEAR = 0x2702,
    X_RED = 0x1903, X_ALPHA = 0x1906, X_RG = 0x8227, X_BGRA = 0x80E1, X_R8 = 0x8229, X_RG8 = 0x822B, X_R16F = 0x822D,
    X_R32F = 0x822E, X_RG16F = 0x822F, X_RG32F = 0x8230, X_RGB8 = 0x8051, X_RGB16F = 0x881B, X_RGB32F = 0x8815,
    X_SRGB8_ALPHA8 = 0x8C43, X_DEPTH_COMPONENT16 = 0x81A5, X_DEPTH_COMPONENT32F = 0x8CAC, X_DEPTH32F_STENCIL8 = 0x8CAD,
    X_BYTE = 0x1400, X_SHORT = 0x1402, X_UNSIGNED_SHORT = 0x1403,
    X_STENCIL_ATTACHMENT = 0x8D20, X_FRAMEBUFFER_INCOMPLETE_ATTACHMENT = 0x8CD6, X_FRAMEBUFFER_UNDEFINED = 0x8219,
    X_SHADER_TYPE = 0x8B4F, X_DELETE_STATUS = 0x8B80, X_ATTACHED_SHADERS = 0x8B85, X_ACTIVE_UNIFORM_MAX_LENGTH = 0x8B87,
    X_ACTIVE_ATTRIBUTES = 0x8B89, X_ACTIVE_UNIFORM_BLOCKS = 0x8A36,
    X_UNIFORM_TYPE = 0x8A37, X_UNIFORM_SIZE = 0x8A38, X_UNIFORM_NAME_LENGTH = 0x8A39, X_UNIFORM_BLOCK_INDEX = 0x8A3A,
    X_UNIFORM_ARRAY_STRIDE = 0x8A3C, X_UNIFORM_MATRIX_STRIDE = 0x8A3D, X_UNIFORM_IS_ROW_MAJOR = 0x8A3E,
    X_BOOL = 0x8B56, X_INT_VEC2 = 0x8B53, X_INT_VEC3 = 0x8B54, X_INT_VEC4 = 0x8B55, X_UNSIGNED_INT_VEC2 = 0x8DC6,
    X_UNSIGNED_INT_VEC4 = 0x8DC8, X_BOOL_VEC4 = 0x8B59, X_FLOAT_MAT2 = 0x8B5A, X_FLOAT_MAT3 = 0x8B5B,
    X_SAMPLER_3D = 0x8B5F, X_SAMPLER_CUBE = 0x8B60, X_SAMPLER_2D_SHADOW = 0x8B62,
    X_COLOR_ATTACHMENT0 = 0x8CE0, X_BACK_LEFT = 0x0402,
};

constexpr uint32_t kFrames = 2;
constexpr int kUnits = 32, kAttribs = 16, kUniformPoints = 16;

// ================================================================================ objects
struct BufferBlock {                 // one piece of GPU memory a GL buffer's contents live in
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint8_t* mapped = nullptr;
    VkDeviceSize size = 0;
    int sizeClass = -1;
    uint64_t lastUse = 0;            // frame number of the last command that read it
};

struct BufferObj {
    BufferBlock* block = nullptr;
    VkDeviceSize size = 0;
    // A copy of the contents in normal RAM, kept for buffers that get updated (glBufferSubData). When the GPU still
    // needs the old version, the new one is built from this copy: reading GPU memory back with the CPU is very slow
    // on real graphics cards (it's uncached video memory), so it's never read.
    std::vector<uint8_t> shadow;
    bool keepShadow = false;
    VkDeviceSize written = 0;        // bytes that hold real data (glBufferData(nullptr) leaves the contents undefined)
};

struct TextureObj {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView sampleView = VK_NULL_HANDLE, attachView = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    GLenum internalFormat = 0;
    int width = 0, height = 0;
    uint32_t levels = 1;
    bool depth = false, stencil = false;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint64_t lastUse = 0;            // frame number it was last used by the main command buffer
    uint32_t generation = 0;
    // sampler state (glTexParameter)
    GLenum minFilter = X_NEAREST_MIPMAP_LINEAR, magFilter = GL_LINEAR, wrapS = GL_REPEAT, wrapT = GL_REPEAT;
    float anisotropy = 1.0f;
    float border[4] = { 0, 0, 0, 0 };
    GLenum compareMode = GL_NONE, compareFunc = GL_LEQUAL;
    float minLod = -1000.0f, maxLod = 1000.0f;
};

struct Attachment { GLuint name = 0; bool renderbuffer = false; };
struct FramebufferObj {
    Attachment color, depth;
    GLenum drawBuffer = X_COLOR_ATTACHMENT0, readBuffer = X_COLOR_ATTACHMENT0;
    VkFramebuffer fb = VK_NULL_HANDLE;
    VkImageView fbColor = VK_NULL_HANDLE, fbDepth = VK_NULL_HANDLE;
    VkRenderPass fbPass = VK_NULL_HANDLE;
    int fbW = 0, fbH = 0;
};

struct ShaderObj { GLenum type = 0; std::string source, log; bool compiled = false; bool deleted = false; };

struct Location { int uniform; int element; uint32_t offset; };
struct ProgramObj {
    GLuint vs = 0, fs = 0;
    bool linked = false;
    std::string log;
    uint32_t generation = 0;
    VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkGL::CompiledProgram info;                 // reflection (SPIR-V dropped after the modules are made)
    std::vector<Location> locations;
    std::vector<std::vector<int>> units;        // per uniform: texture unit of each sampler element
    std::vector<GLuint> blockPoints;            // glUniformBlockBinding
    std::vector<uint8_t> data;                  // the loose uniforms (std140, like the shader sees them)
    bool dirty = true;
    uint64_t uploadFrame = 0;
    VkBuffer uploadBuffer = VK_NULL_HANDLE;
    uint32_t uploadOffset = 0;
    uint64_t setFrame = 0;
    VkDescriptorSet set = VK_NULL_HANDLE;
    std::vector<uint64_t> setKey;
};

struct Attrib {
    bool enabled = false;
    GLuint buffer = 0;
    GLint size = 4;
    GLenum type = GL_FLOAT;
    bool normalized = false;
    GLsizei stride = 0;
    uintptr_t offset = 0;
};
struct VertexArrayObj { Attrib attribs[kAttribs]; GLuint elements = 0; };

struct GLState {
    GLuint program = 0, vao = 0, arrayBuffer = 0, uniformBuffer = 0, renderbuffer = 0;
    GLuint drawFbo = 0, readFbo = 0;
    int unit = 0;
    GLuint textures[kUnits] = {};
    GLuint uniformPoints[kUniformPoints] = {};
    bool blend = false, depthTest = false, cull = false, scissorTest = false;
    GLenum srcRGB = GL_ONE, dstRGB = GL_ZERO, srcA = GL_ONE, dstA = GL_ZERO, eqRGB = X_FUNC_ADD, eqA = X_FUNC_ADD;
    GLenum depthFunc = GL_LESS, cullFace = GL_BACK, polygonMode = GL_FILL;
    bool depthMask = true;
    float lineWidth = 1.0f;
    int viewport[4] = { 0, 0, 0, 0 }, scissor[4] = { 0, 0, 0, 0 };
    float clearColor[4] = { 0, 0, 0, 0 };
    int unpackAlignment = 4, unpackRowLength = 0, unpackSkipRows = 0, unpackSkipPixels = 0, packAlignment = 4;
};

// A window the frame is shown in: the editor window or a popup window
struct Swapchain {
    GLFWwindow* window = nullptr;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    bool ownsSurface = false;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent2D extent { 0, 0 };
    std::vector<VkImage> images;
    std::vector<VkSemaphore> done;      // per image: "copy finished, OK to show"
    bool vsync = true, dirty = true;
    int madeForW = 0, madeForH = 0;     // the window size the images were made for (extent can differ: GPU limits)
};

// ---- performance counters: BRICK_VK_STATS=1 prints them to the Logs once a second ----
struct Stats {
    bool on = false;
    long frames = 0, draws = 0, passes = 0, pipelines = 0, sets = 0, flushes = 0, cow = 0, fresh = 0, newMemory = 0,
         images = 0, mips = 0, readPixels = 0, pipelineMs = 0;
    double cowMB = 0, uploadMB = 0, fenceMs = 0, acquireMs = 0, flushMs = 0, compileMs = 0;
    std::chrono::steady_clock::time_point since = std::chrono::steady_clock::now();
};
Stats g_stats;
double MsSince(std::chrono::steady_clock::time_point t)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

struct Ring {                          // per-frame upload memory (uniforms, texture uploads)
    struct Chunk { BufferBlock* block; VkDeviceSize used; };
    std::vector<Chunk> chunks;
    size_t current = 0;
};

struct Slot {                          // everything one frame in flight owns
    VkCommandPool pool = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> cmds;
    size_t cmdsUsed = 0;
    VkFence fence = VK_NULL_HANDLE;
    bool submitted = false;
    uint64_t frame = 0;
    std::vector<VkDescriptorPool> descriptorPools;
    size_t descriptorPool = 0;
    Ring uniforms, staging;
    std::vector<BufferBlock*> released;
    std::vector<std::function<void()>> destroy;
    std::vector<VkSemaphore> semaphores;
    size_t semaphoresUsed = 0;
};

struct PipelineKey {                   // all the state a Vulkan pipeline bakes in (zeroed, compared as bytes)
    uint64_t program;
    uint64_t renderPass;
    uint8_t topology, polygon, cull, depthTest, depthWrite, depthOp, blend, srcRGB, dstRGB, srcA, dstA, opRGB, opA, hasColor, hasDepth, pad;
    uint32_t attribFormat[kAttribs];
    uint32_t attribStride[kAttribs];
    bool operator==(const PipelineKey& o) const { return std::memcmp(this, &o, sizeof(PipelineKey)) == 0; }
};
// hashed as plain bytes (the key is zeroed first, so padding is always 0) - no std::string per draw
struct PipelineKeyHash {
    size_t operator()(const PipelineKey& k) const {
        const uint64_t* w = reinterpret_cast<const uint64_t*>(&k);
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 0; i < sizeof(PipelineKey) / 8; ++i) { h ^= w[i]; h *= 1099511628211ull; h ^= h >> 29; }
        return (size_t)h;
    }
};
static_assert(sizeof(PipelineKey) % 8 == 0, "PipelineKey is hashed 8 bytes at a time");

// ================================================================================ backend
struct Backend {
    VulkanDevice* dev = nullptr;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE, presentQueue = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memory {};
    VkPhysicalDeviceLimits limits {};
    VkPhysicalDeviceFeatures features {};
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT, depthStencilFormat = VK_FORMAT_D32_SFLOAT_S8_UINT;
    bool vsync = true;
    std::string versionString, rendererString;

    // objects by OpenGL name
    GLuint nextName = 1;
    std::unordered_map<GLuint, BufferObj> buffers;
    std::unordered_map<GLuint, std::unique_ptr<TextureObj>> textures, renderbuffers;
    std::unordered_map<GLuint, FramebufferObj> framebuffers;
    std::unordered_map<GLuint, ShaderObj> shaders;
    std::unordered_map<GLuint, std::unique_ptr<ProgramObj>> programs;
    std::unordered_map<GLuint, VertexArrayObj> vaos;
    GLState st;

    // the window's own framebuffer (OpenGL's framebuffer 0)
    FramebufferObj defaultFbo;
    TextureObj defaultColor, defaultDepth;
    TextureObj blackTexture;
    BufferBlock* zeroVertices = nullptr;   // (0,0,0,1) for shader inputs no buffer feeds
    BufferBlock* zeroUniforms = nullptr;   // for uniform blocks nothing is bound to

    // memory pools
    std::vector<std::vector<BufferBlock*>> freeBlocks;

    // frames
    Slot slots[kFrames];
    uint32_t slot = 0;
    uint64_t frame = 1;                   // frame being recorded
    uint64_t completed = 0;               // every frame up to this one has finished on the GPU
    VkCommandBuffer main = VK_NULL_HANDLE, upload = VK_NULL_HANDLE;
    VkFence flushFence = VK_NULL_HANDLE;

    // render pass in progress
    bool passActive = false;
    GLuint passFbo = 0;
    TextureObj* passColor = nullptr;
    TextureObj* passDepth = nullptr;
    int passW = 0, passH = 0;
    VkPipeline boundPipeline = VK_NULL_HANDLE;
    VkViewport boundViewport {};
    VkRect2D boundScissor {};
    float boundLineWidth = -1.0f;
    bool dynamicValid = false;
    // vertex / index buffers bound in the current command buffer (valid while dynamicValid is): skips binding
    // the same buffers again for the next draw of the same mesh
    VkBuffer boundVB[kAttribs] {};
    VkDeviceSize boundVBOffset[kAttribs] {};
    VkBuffer boundIB = VK_NULL_HANDLE;
    VkDeviceSize boundIBOffset = 0;
    VkIndexType boundIBType = VK_INDEX_TYPE_UINT16;

    // caches
    std::unordered_map<uint64_t, VkRenderPass> renderPasses;
    std::unordered_map<PipelineKey, VkPipeline, PipelineKeyHash> pipelines;
    std::unordered_map<std::string, VkSampler> samplers;

    // windows
    Swapchain mainSwapchain;
    std::vector<std::unique_ptr<Swapchain>> popupSwapchains;
    std::vector<std::pair<GLFWwindow*, GLuint>> pendingPresents;

    std::unordered_map<std::string, int> warned;
};
Backend* B = nullptr;

void WarnOnce(const std::string& text)
{
    if (B && B->warned[text]++ == 0) Log::Warn("Vulkan renderer: %s", text.c_str());
}

// ================================================================================ memory
uint32_t MemoryType(uint32_t bits, VkMemoryPropertyFlags want, VkMemoryPropertyFlags prefer = 0)
{
    for (int pass = 0; pass < 2; ++pass) {
        VkMemoryPropertyFlags need = pass == 0 ? (want | prefer) : want;
        for (uint32_t i = 0; i < B->memory.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (B->memory.memoryTypes[i].propertyFlags & need) == need) return i;
    }
    return UINT32_MAX;
}

const VkBufferUsageFlags kBufferUsage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

int SizeClass(VkDeviceSize size)
{
    int c = 0;
    VkDeviceSize s = 256;
    while (s < size && c < 20) { s <<= 1; ++c; }
    return s >= size ? c : -1;
}

// readback = memory the CPU reads from (glReadPixels): cached system memory, never pooled with the rest
BufferBlock* NewBlock(VkDeviceSize size, bool readback = false)
{
    int cls = readback ? -1 : SizeClass(size);
    if (cls >= 0) {
        if ((size_t)cls < B->freeBlocks.size() && !B->freeBlocks[(size_t)cls].empty()) {
            BufferBlock* b = B->freeBlocks[(size_t)cls].back();
            B->freeBlocks[(size_t)cls].pop_back();
            b->lastUse = 0;
            return b;
        }
        size = (VkDeviceSize)256 << cls;
    }
    auto* b = new BufferBlock();
    g_stats.newMemory++;
    b->size = size;
    b->sizeClass = cls;
    VkBufferCreateInfo bi { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bi.size = size;
    bi.usage = kBufferUsage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(B->device, &bi, nullptr, &b->buffer) != VK_SUCCESS) { delete b; Log::Error("Vulkan: out of buffers"); return nullptr; }
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(B->device, b->buffer, &req);
    VkMemoryAllocateInfo ai { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    // CPU-writable memory the GPU reads directly; on cards with "resizable BAR" it's also fast GPU memory
    ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                    readback ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkResult r = vkAllocateMemory(B->device, &ai, nullptr, &b->memory);
    if (r != VK_SUCCESS) {          // the fast heap is full: plain system memory
        ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        r = vkAllocateMemory(B->device, &ai, nullptr, &b->memory);
    }
    if (r != VK_SUCCESS) { vkDestroyBuffer(B->device, b->buffer, nullptr); delete b; Log::Error("Vulkan: out of memory for a buffer"); return nullptr; }
    vkBindBufferMemory(B->device, b->buffer, b->memory, 0);
    vkMapMemory(B->device, b->memory, 0, VK_WHOLE_SIZE, 0, (void**)&b->mapped);
    return b;
}

void FreeBlockNow(BufferBlock* b)
{
    if (!b) return;
    if (b->sizeClass >= 0) {
        if (B->freeBlocks.size() <= (size_t)b->sizeClass) B->freeBlocks.resize((size_t)b->sizeClass + 1);
        B->freeBlocks[(size_t)b->sizeClass].push_back(b);
        return;
    }
    vkUnmapMemory(B->device, b->memory);
    vkDestroyBuffer(B->device, b->buffer, nullptr);
    vkFreeMemory(B->device, b->memory, nullptr);
    delete b;
}

void ReleaseBlock(BufferBlock* b) { if (b) B->slots[B->slot].released.push_back(b); }   // reused once this frame finished
void Later(std::function<void()> fn) { B->slots[B->slot].destroy.push_back(std::move(fn)); }

bool InUse(const BufferBlock* b) { return b && b->lastUse > B->completed; }

struct RingAlloc { VkBuffer buffer; VkDeviceSize offset; uint8_t* ptr; };
RingAlloc RingAllocate(Ring& ring, VkDeviceSize size, VkDeviceSize align)
{
    for (; ring.current < ring.chunks.size(); ++ring.current) {
        Ring::Chunk& c = ring.chunks[ring.current];
        VkDeviceSize off = (c.used + align - 1) / align * align;
        if (off + size <= c.block->size) { c.used = off + size; return { c.block->buffer, off, c.block->mapped + off }; }
    }
    BufferBlock* b = NewBlock(std::max<VkDeviceSize>(size, 4u << 20));
    ring.chunks.push_back({ b, size });
    ring.current = ring.chunks.size() - 1;
    return { b->buffer, 0, b->mapped };
}

// ================================================================================ command buffers
VkCommandBuffer NewCommandBuffer()
{
    Slot& s = B->slots[B->slot];
    if (s.cmdsUsed == s.cmds.size()) {
        VkCommandBufferAllocateInfo ai { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        ai.commandPool = s.pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        VkCommandBuffer cb;
        vkAllocateCommandBuffers(B->device, &ai, &cb);
        s.cmds.push_back(cb);
    }
    VkCommandBuffer cb = s.cmds[s.cmdsUsed++];
    VkCommandBufferBeginInfo bi { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &bi);
    return cb;
}

VkCommandBuffer Main()   { if (!B->main) { B->main = NewCommandBuffer(); B->dynamicValid = false; B->boundPipeline = VK_NULL_HANDLE; } return B->main; }
VkCommandBuffer Upload() { if (!B->upload) B->upload = NewCommandBuffer(); return B->upload; }

// ================================================================================ images
bool IsReadOnly(VkImageLayout l)
{
    return l == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL || l == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL ||
           l == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
}

void StageAccess(VkImageLayout l, VkPipelineStageFlags& stage, VkAccessFlags& access)
{
    switch (l) {
    case VK_IMAGE_LAYOUT_UNDEFINED: stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT; access = 0; break;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:
        stage = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT; access = VK_ACCESS_SHADER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        access = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
        stage = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        access = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: stage = VK_PIPELINE_STAGE_TRANSFER_BIT; access = VK_ACCESS_TRANSFER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: stage = VK_PIPELINE_STAGE_TRANSFER_BIT; access = VK_ACCESS_TRANSFER_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR: stage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT; access = 0; break;
    default: stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; access = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT; break;
    }
}

VkImageAspectFlags Aspects(const TextureObj& t)
{
    if (!t.depth) return VK_IMAGE_ASPECT_COLOR_BIT;
    return VK_IMAGE_ASPECT_DEPTH_BIT | (t.stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
}

void Barrier(VkCommandBuffer cb, VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
             uint32_t baseLevel = 0, uint32_t levels = VK_REMAINING_MIP_LEVELS)
{
    VkPipelineStageFlags srcStage, dstStage;
    VkAccessFlags srcAccess, dstAccess;
    StageAccess(from, srcStage, srcAccess);
    StageAccess(to, dstStage, dstAccess);
    if (from == VK_IMAGE_LAYOUT_UNDEFINED) srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkImageMemoryBarrier b { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { aspect, baseLevel, levels, 0, 1 };
    vkCmdPipelineBarrier(cb, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

VkImageLayout ReadLayout(const TextureObj& t)
{
    return t.depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}

void Transition(VkCommandBuffer cb, TextureObj& t, VkImageLayout to)
{
    if (!t.image) return;
    if (t.layout == to && IsReadOnly(to)) return;
    Barrier(cb, t.image, Aspects(t), t.layout, to);
    t.layout = to;
}

void DestroyImage(TextureObj& t, bool later)
{
    VkImage image = t.image; VkDeviceMemory mem = t.memory; VkImageView a = t.sampleView, b = t.attachView;
    t.image = VK_NULL_HANDLE; t.memory = VK_NULL_HANDLE; t.sampleView = t.attachView = VK_NULL_HANDLE;
    t.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (!image) return;
    VkDevice d = B->device;
    auto fn = [d, image, mem, a, b]() {
        if (a) vkDestroyImageView(d, a, nullptr);
        if (b && b != a) vkDestroyImageView(d, b, nullptr);
        vkDestroyImage(d, image, nullptr);
        vkFreeMemory(d, mem, nullptr);
    };
    if (later) Later(fn); else fn();
}

struct FormatInfo { VkFormat format; bool depth, stencil; };
FormatInfo FormatFor(GLenum internalFormat)
{
    switch (internalFormat) {
    case GL_RGBA16F: case X_RGB16F:            return { VK_FORMAT_R16G16B16A16_SFLOAT, false, false };
    case GL_RGBA32F: case X_RGB32F:            return { VK_FORMAT_R32G32B32A32_SFLOAT, false, false };
    case X_R8: case X_RED: case X_ALPHA:       return { VK_FORMAT_R8_UNORM, false, false };
    case X_RG8: case X_RG:                     return { VK_FORMAT_R8G8_UNORM, false, false };
    case X_R16F:                               return { VK_FORMAT_R16_SFLOAT, false, false };
    case X_R32F:                               return { VK_FORMAT_R32_SFLOAT, false, false };
    case X_RG16F:                              return { VK_FORMAT_R16G16_SFLOAT, false, false };
    case X_RG32F:                              return { VK_FORMAT_R32G32_SFLOAT, false, false };
    case X_SRGB8_ALPHA8:                       return { VK_FORMAT_R8G8B8A8_SRGB, false, false };
    case GL_DEPTH_COMPONENT: case X_DEPTH_COMPONENT16: case GL_DEPTH_COMPONENT24: case X_DEPTH_COMPONENT32F:
        return { B->depthFormat, true, false };
    case GL_DEPTH24_STENCIL8: case GL_DEPTH_STENCIL: case X_DEPTH32F_STENCIL8:
        return { B->depthStencilFormat, true, true };
    default:                                   return { VK_FORMAT_R8G8B8A8_UNORM, false, false };   // RGBA8, RGB, RGBA4, compressed
    }
}

uint32_t TexelSize(VkFormat f)
{
    switch (f) {
    case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
    case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
    case VK_FORMAT_R8_UNORM: return 1;
    case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R16_SFLOAT: return 2;
    case VK_FORMAT_R32G32_SFLOAT: return 8;
    default: return 4;
    }
}

bool CreateImage(TextureObj& t, GLenum internalFormat, int w, int h, uint32_t levels)
{
    g_stats.images++;
    DestroyImage(t, true);
    FormatInfo fi = FormatFor(internalFormat);
    t.format = fi.format;
    t.depth = fi.depth;
    t.stencil = fi.stencil;
    t.internalFormat = internalFormat;
    t.width = std::max(1, w);
    t.height = std::max(1, h);
    t.levels = std::max(1u, levels);
    t.generation++;
    VkImageCreateInfo ci { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = t.format;
    ci.extent = { (uint32_t)t.width, (uint32_t)t.height, 1 };
    ci.mipLevels = t.levels;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
               (t.depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(B->device, &ci, nullptr, &t.image) != VK_SUCCESS) { Log::Error("Vulkan: couldn't make a %dx%d texture", w, h); return false; }
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(B->device, t.image, &req);
    VkMemoryAllocateInfo ai { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(B->device, &ai, nullptr, &t.memory) != VK_SUCCESS) {
        vkDestroyImage(B->device, t.image, nullptr);
        t.image = VK_NULL_HANDLE;
        Log::Error("Vulkan: out of GPU memory for a %dx%d texture", w, h);
        return false;
    }
    vkBindImageMemory(B->device, t.image, t.memory, 0);
    VkImageViewCreateInfo vi { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = t.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = t.format;
    vi.subresourceRange = { t.depth ? (VkImageAspectFlags)VK_IMAGE_ASPECT_DEPTH_BIT : (VkImageAspectFlags)VK_IMAGE_ASPECT_COLOR_BIT, 0, t.levels, 0, 1 };
    if (t.format == VK_FORMAT_R8_UNORM && internalFormat == X_ALPHA)   // GL_ALPHA reads as (0,0,0,a)
        vi.components = { VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_R };
    vkCreateImageView(B->device, &vi, nullptr, &t.sampleView);
    VkImageViewCreateInfo av = vi;
    av.components = {};
    av.subresourceRange = { Aspects(t), 0, 1, 0, 1 };
    if (t.levels == 1 && !t.depth && vi.components.r == VK_COMPONENT_SWIZZLE_IDENTITY) t.attachView = t.sampleView;
    else vkCreateImageView(B->device, &av, nullptr, &t.attachView);
    t.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    return true;
}

// ---- pixel conversion: OpenGL upload data -> the image's format, tightly packed -----------------
uint16_t ToHalf(float f)
{
    uint32_t x;
    std::memcpy(&x, &f, 4);
    uint32_t sign = (x >> 16) & 0x8000;
    int exp = (int)((x >> 23) & 0xFF) - 127 + 15;
    uint32_t mant = x & 0x7FFFFF;
    if (exp <= 0) return (uint16_t)sign;
    if (exp >= 31) return (uint16_t)(sign | 0x7C00);
    return (uint16_t)(sign | ((uint32_t)exp << 10) | (mant >> 13));
}

int Channels(GLenum format)
{
    switch (format) {
    case X_RED: case X_ALPHA: case GL_DEPTH_COMPONENT: return 1;
    case X_RG: return 2;
    case GL_RGB: return 3;
    default: return 4;   // RGBA, BGRA
    }
}
int TypeSize(GLenum type) { return type == GL_FLOAT || type == GL_INT || type == GL_UNSIGNED_INT ? 4 : type == GL_HALF_FLOAT || type == X_UNSIGNED_SHORT || type == X_SHORT ? 2 : 1; }

float ReadComponent(const uint8_t* p, GLenum type)
{
    switch (type) {
    case GL_FLOAT: { float f; std::memcpy(&f, p, 4); return f; }
    case GL_HALF_FLOAT: {
        uint16_t h; std::memcpy(&h, p, 2);
        uint32_t sign = (uint32_t)(h & 0x8000) << 16, exp = (h >> 10) & 0x1F, mant = h & 0x3FF;
        uint32_t x = exp == 0 ? sign : exp == 31 ? (sign | 0x7F800000 | (mant << 13)) : (sign | ((exp - 15 + 127) << 23) | (mant << 13));
        float f; std::memcpy(&f, &x, 4); return f;
    }
    case X_UNSIGNED_SHORT: { uint16_t v; std::memcpy(&v, p, 2); return v / 65535.0f; }
    default: return *p / 255.0f;
    }
}

std::vector<uint8_t> ConvertPixels(const void* pixels, int w, int h, GLenum format, GLenum type, VkFormat dst)
{
    const GLState& s = B->st;
    int ch = Channels(format), ts = TypeSize(type);
    size_t rowPixels = s.unpackRowLength > 0 ? (size_t)s.unpackRowLength : (size_t)w;
    size_t rowBytes = rowPixels * (size_t)(ch * ts);
    size_t align = (size_t)std::max(1, s.unpackAlignment);
    rowBytes = (rowBytes + align - 1) / align * align;
    const uint8_t* src = (const uint8_t*)pixels + (size_t)s.unpackSkipRows * rowBytes + (size_t)s.unpackSkipPixels * (size_t)(ch * ts);
    uint32_t outTexel = TexelSize(dst);
    std::vector<uint8_t> out((size_t)w * (size_t)h * outTexel);
    bool fastRGBA8 = dst == VK_FORMAT_R8G8B8A8_UNORM && format == GL_RGBA && type == GL_UNSIGNED_BYTE;
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = src + (size_t)y * rowBytes;
        uint8_t* o = &out[(size_t)y * (size_t)w * outTexel];
        if (fastRGBA8) { std::memcpy(o, row, (size_t)w * 4); continue; }
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = row + (size_t)x * (size_t)(ch * ts);
            float c[4] = { 0, 0, 0, 1 };
            for (int k = 0; k < ch; ++k) c[k] = ReadComponent(p + k * ts, type);
            if (format == X_BGRA) std::swap(c[0], c[2]);
            if (format == X_ALPHA) { c[3] = c[0]; c[0] = 0; }
            uint8_t* t = o + (size_t)x * outTexel;
            switch (dst) {
            case VK_FORMAT_R16G16B16A16_SFLOAT: for (int k = 0; k < 4; ++k) { uint16_t hv = ToHalf(c[k]); std::memcpy(t + 2 * k, &hv, 2); } break;
            case VK_FORMAT_R32G32B32A32_SFLOAT: std::memcpy(t, c, 16); break;
            case VK_FORMAT_R16_SFLOAT: { uint16_t hv = ToHalf(c[0]); std::memcpy(t, &hv, 2); break; }
            case VK_FORMAT_R32_SFLOAT: std::memcpy(t, c, 4); break;
            case VK_FORMAT_R32G32_SFLOAT: std::memcpy(t, c, 8); break;
            case VK_FORMAT_R8_UNORM: t[0] = (uint8_t)std::lround(std::clamp(format == X_ALPHA ? c[3] : c[0], 0.0f, 1.0f) * 255.0f); break;
            case VK_FORMAT_R8G8_UNORM: for (int k = 0; k < 2; ++k) t[k] = (uint8_t)std::lround(std::clamp(c[k], 0.0f, 1.0f) * 255.0f); break;
            default: for (int k = 0; k < 4; ++k) t[k] = (uint8_t)std::lround(std::clamp(c[k], 0.0f, 1.0f) * 255.0f); break;
            }
        }
    }
    return out;
}

// Copies pixels into a texture. If the frame hasn't used the texture yet, the copy goes into the
// upload command buffer (runs before the frame), so it doesn't break up a render pass.
void UploadPixels(TextureObj& t, uint32_t level, int x, int y, int w, int h, const std::vector<uint8_t>& data)
{
    g_stats.uploadMB += (double)data.size() / 1048576.0;
    bool inline_ = t.lastUse == B->frame;
    VkCommandBuffer cb;
    if (inline_) {
        cb = Main();
        if (B->passActive) { vkCmdEndRenderPass(cb); B->passActive = false; }
    } else {
        cb = Upload();
    }
    RingAlloc a = RingAllocate(B->slots[B->slot].staging, data.size(), 16);
    std::memcpy(a.ptr, data.data(), data.size());
    Transition(cb, t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region {};
    region.bufferOffset = a.offset;
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
    region.imageOffset = { x, y, 0 };
    region.imageExtent = { (uint32_t)w, (uint32_t)h, 1 };
    vkCmdCopyBufferToImage(cb, a.buffer, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    Transition(cb, t, ReadLayout(t));
}

void GenerateMips(TextureObj& t)
{
    g_stats.mips++;
    if (!t.image || t.depth) return;
    uint32_t levels = 1;
    for (int s = std::max(t.width, t.height); s > 1; s >>= 1) ++levels;
    bool inline_ = t.lastUse == B->frame;
    VkCommandBuffer cb = inline_ ? Main() : Upload();
    if (inline_ && B->passActive) { vkCmdEndRenderPass(cb); B->passActive = false; }
    if (t.levels != levels) {                  // needs room for the smaller levels: a new image, level 0 copied over
        TextureObj old;
        std::swap(old.image, t.image); std::swap(old.memory, t.memory);
        std::swap(old.sampleView, t.sampleView); std::swap(old.attachView, t.attachView);
        old.layout = t.layout; old.depth = false; old.width = t.width; old.height = t.height;
        if (!CreateImage(t, t.internalFormat, t.width, t.height, levels)) return;
        if (old.image) {
            Transition(cb, old, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            Barrier(cb, t.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkImageCopy c {};
            c.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            c.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            c.extent = { (uint32_t)t.width, (uint32_t)t.height, 1 };
            vkCmdCopyImage(cb, old.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
            t.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            DestroyImage(old, true);
        }
    }
    VkFormatProperties fp;
    vkGetPhysicalDeviceFormatProperties(B->gpu, t.format, &fp);
    VkFilter filter = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    // every level: level-1 is read, level is written
    Barrier(cb, t.image, VK_IMAGE_ASPECT_COLOR_BIT, t.layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1);
    int w = t.width, h = t.height;
    for (uint32_t i = 1; i < t.levels; ++i) {
        int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
        Barrier(cb, t.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, i, 1);
        VkImageBlit b {};
        b.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, 1 };
        b.srcOffsets[1] = { w, h, 1 };
        b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 };
        b.dstOffsets[1] = { nw, nh, 1 };
        vkCmdBlitImage(cb, t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, filter);
        Barrier(cb, t.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, i, 1);
        w = nw; h = nh;
    }
    t.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    Transition(cb, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

VkSampler SamplerFor(const TextureObj& t)
{
    auto filter = [](GLenum f) { return (f == GL_NEAREST || f == X_NEAREST_MIPMAP_NEAREST || f == X_NEAREST_MIPMAP_LINEAR) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR; };
    auto wrap = [](GLenum w) {
        switch (w) {
        case GL_CLAMP_TO_EDGE: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        case GL_CLAMP_TO_BORDER: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        case GL_MIRRORED_REPEAT: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
        default: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        }
    };
    bool mipmapped = t.minFilter == GL_LINEAR_MIPMAP_LINEAR || t.minFilter == X_NEAREST_MIPMAP_LINEAR ||
                     t.minFilter == X_LINEAR_MIPMAP_NEAREST || t.minFilter == X_NEAREST_MIPMAP_NEAREST;
    VkSamplerCreateInfo ci { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    ci.magFilter = filter(t.magFilter);
    ci.minFilter = filter(t.minFilter);
    ci.mipmapMode = (t.minFilter == GL_LINEAR_MIPMAP_LINEAR || t.minFilter == X_NEAREST_MIPMAP_LINEAR) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    ci.addressModeU = wrap(t.wrapS);
    ci.addressModeV = wrap(t.wrapT);
    ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    ci.minLod = mipmapped ? std::max(0.0f, t.minLod) : 0.0f;
    ci.maxLod = mipmapped ? std::min(t.maxLod, (float)(t.levels - 1)) : 0.0f;
    if (ci.maxLod < ci.minLod) ci.maxLod = ci.minLod;
    if (B->features.samplerAnisotropy && t.anisotropy > 1.0f) {
        ci.anisotropyEnable = VK_TRUE;
        ci.maxAnisotropy = std::min(t.anisotropy, B->limits.maxSamplerAnisotropy);
    }
    if (t.compareMode != GL_NONE) {
        ci.compareEnable = VK_TRUE;
        switch (t.compareFunc) {
        case X_NEVER: ci.compareOp = VK_COMPARE_OP_NEVER; break;
        case GL_LESS: ci.compareOp = VK_COMPARE_OP_LESS; break;
        case X_EQUAL: ci.compareOp = VK_COMPARE_OP_EQUAL; break;
        case X_GREATER: ci.compareOp = VK_COMPARE_OP_GREATER; break;
        case X_NOTEQUAL: ci.compareOp = VK_COMPARE_OP_NOT_EQUAL; break;
        case X_GEQUAL: ci.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; break;
        case X_ALWAYS: ci.compareOp = VK_COMPARE_OP_ALWAYS; break;
        default: ci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL; break;
        }
    }
    // Vulkan has three border colours; pick the closest
    bool opaque = t.border[3] > 0.5f, white = t.border[0] > 0.5f;
    ci.borderColor = !opaque ? VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK : white ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    std::string key((const char*)&ci, sizeof(ci));
    auto it = B->samplers.find(key);
    if (it != B->samplers.end()) return it->second;
    VkSampler s = VK_NULL_HANDLE;
    vkCreateSampler(B->device, &ci, nullptr, &s);
    B->samplers[key] = s;
    return s;
}

// ================================================================================ framebuffers + render passes
TextureObj* FindTexture(const Attachment& a)
{
    if (!a.name) return nullptr;
    auto& map = a.renderbuffer ? B->renderbuffers : B->textures;
    auto it = map.find(a.name);
    return it == map.end() || !it->second->image ? nullptr : it->second.get();
}

FramebufferObj* Fbo(GLuint name)
{
    if (name == 0) return &B->defaultFbo;
    auto it = B->framebuffers.find(name);
    return it == B->framebuffers.end() ? nullptr : &it->second;
}

void Attachments(GLuint name, TextureObj*& color, TextureObj*& depth)
{
    color = depth = nullptr;
    if (name == 0) { color = &B->defaultColor; depth = &B->defaultDepth; return; }
    FramebufferObj* f = Fbo(name);
    if (!f) return;
    if (f->drawBuffer != GL_NONE) color = FindTexture(f->color);
    depth = FindTexture(f->depth);
}

VkRenderPass RenderPassFor(VkFormat color, VkFormat depth)
{
    uint64_t key = ((uint64_t)color << 32) | (uint64_t)depth;
    auto it = B->renderPasses.find(key);
    if (it != B->renderPasses.end()) return it->second;
    VkAttachmentDescription att[2] = {};
    VkAttachmentReference colorRef { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference depthRef { 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    uint32_t n = 0;
    if (color != VK_FORMAT_UNDEFINED) {
        att[n].format = color;
        att[n].samples = VK_SAMPLE_COUNT_1_BIT;
        att[n].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;          // OpenGL keeps what was drawn before
        att[n].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att[n].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[n].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[n].initialLayout = att[n].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorRef.attachment = n++;
    }
    if (depth != VK_FORMAT_UNDEFINED) {
        att[n].format = depth;
        att[n].samples = VK_SAMPLE_COUNT_1_BIT;
        att[n].loadOp = att[n].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        att[n].storeOp = att[n].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
        att[n].initialLayout = att[n].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthRef.attachment = n++;
    }
    VkSubpassDescription sub {};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = color != VK_FORMAT_UNDEFINED ? 1 : 0;
    sub.pColorAttachments = color != VK_FORMAT_UNDEFINED ? &colorRef : nullptr;
    sub.pDepthStencilAttachment = depth != VK_FORMAT_UNDEFINED ? &depthRef : nullptr;
    // Draws in one pass must see what earlier passes / copies wrote to the same images, and the other way round
    const VkPipelineStageFlags stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    const VkAccessFlags access = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
    const VkPipelineStageFlags passStages = stages & ~VK_PIPELINE_STAGE_TRANSFER_BIT;   // inside a pass: graphics stages only
    const VkAccessFlags passAccess = access & ~(VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
    VkSubpassDependency deps[2] = {};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL; deps[0].dstSubpass = 0;
    deps[0].srcStageMask = stages; deps[0].srcAccessMask = access;
    deps[0].dstStageMask = passStages; deps[0].dstAccessMask = passAccess;
    deps[1].srcSubpass = 0; deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    deps[1].srcStageMask = passStages; deps[1].srcAccessMask = passAccess;
    deps[1].dstStageMask = stages; deps[1].dstAccessMask = access;
    VkRenderPassCreateInfo ci { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
    ci.attachmentCount = n;
    ci.pAttachments = att;
    ci.subpassCount = 1;
    ci.pSubpasses = &sub;
    ci.dependencyCount = 2;
    ci.pDependencies = deps;
    VkRenderPass rp = VK_NULL_HANDLE;
    vkCreateRenderPass(B->device, &ci, nullptr, &rp);
    B->renderPasses[key] = rp;
    return rp;
}

void EndPass()
{
    if (!B->passActive) return;
    vkCmdEndRenderPass(B->main);
    B->passActive = false;
}

// Starts drawing into the current framebuffer (if that's not already going on)
bool BeginPass()
{
    TextureObj *color, *depth;
    Attachments(B->st.drawFbo, color, depth);
    if (!color && !depth) { WarnOnce("drawing into a framebuffer with nothing attached"); return false; }
    int w = color ? color->width : depth->width, h = color ? color->height : depth->height;
    if (color && depth) { w = std::min(w, depth->width); h = std::min(h, depth->height); }
    if (B->passActive && B->passFbo == B->st.drawFbo && B->passColor == color && B->passDepth == depth && B->passW == w && B->passH == h)
        return true;
    VkCommandBuffer cb = Main();
    EndPass();
    if (color) { Transition(cb, *color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL); color->lastUse = B->frame; }
    if (depth) { Transition(cb, *depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL); depth->lastUse = B->frame; }
    VkRenderPass rp = RenderPassFor(color ? color->format : VK_FORMAT_UNDEFINED, depth ? depth->format : VK_FORMAT_UNDEFINED);
    FramebufferObj* f = Fbo(B->st.drawFbo);
    VkImageView cv = color ? color->attachView : VK_NULL_HANDLE, dv = depth ? depth->attachView : VK_NULL_HANDLE;
    if (!f->fb || f->fbColor != cv || f->fbDepth != dv || f->fbPass != rp || f->fbW != w || f->fbH != h) {
        if (f->fb) { VkFramebuffer old = f->fb; VkDevice d = B->device; Later([d, old]() { vkDestroyFramebuffer(d, old, nullptr); }); }
        VkImageView views[2];
        uint32_t n = 0;
        if (cv) views[n++] = cv;
        if (dv) views[n++] = dv;
        VkFramebufferCreateInfo fi { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        fi.renderPass = rp;
        fi.attachmentCount = n;
        fi.pAttachments = views;
        fi.width = (uint32_t)w;
        fi.height = (uint32_t)h;
        fi.layers = 1;
        f->fb = VK_NULL_HANDLE;
        vkCreateFramebuffer(B->device, &fi, nullptr, &f->fb);
        f->fbColor = cv; f->fbDepth = dv; f->fbPass = rp; f->fbW = w; f->fbH = h;
    }
    VkRenderPassBeginInfo bi { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    bi.renderPass = rp;
    bi.framebuffer = f->fb;
    bi.renderArea = { { 0, 0 }, { (uint32_t)w, (uint32_t)h } };
    vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
    g_stats.passes++;
    B->passActive = true;
    B->passFbo = B->st.drawFbo;
    B->passColor = color;
    B->passDepth = depth;
    B->passW = w;
    B->passH = h;
    B->dynamicValid = false;
    return true;
}

// ================================================================================ programs
uint32_t ComponentsOf(uint32_t glType)
{
    switch (glType) {
    case GL_FLOAT: case GL_INT: case GL_UNSIGNED_INT: case X_BOOL: return 1;
    case GL_FLOAT_VEC2: case X_INT_VEC2: case X_UNSIGNED_INT_VEC2: case 0x8B57: return 2;
    case GL_FLOAT_VEC3: case X_INT_VEC3: case 0x8DC7: case 0x8B58: return 3;
    case X_FLOAT_MAT2: return 4;
    case X_FLOAT_MAT3: return 9;
    case GL_FLOAT_MAT4: return 16;
    default: return 4;
    }
}
bool IsIntType(uint32_t t) { return t == GL_INT || t == X_INT_VEC2 || t == X_INT_VEC3 || t == X_INT_VEC4 || t == GL_UNSIGNED_INT ||
                                    t == X_UNSIGNED_INT_VEC2 || t == 0x8DC7 || t == X_UNSIGNED_INT_VEC4 || t == X_BOOL ||
                                    t == 0x8B57 || t == 0x8B58 || t == X_BOOL_VEC4; }

// Writes 'count' values given as floats (or ints) into the program's loose-uniform data
void WriteUniform(ProgramObj& p, GLint location, const float* f, const int* iv, int components, int count)
{
    if (location < 0 || (size_t)location >= p.locations.size()) return;
    for (int e = 0; e < count; ++e) {
        size_t li = (size_t)location + (size_t)e;
        if (li >= p.locations.size()) break;
        const Location& L = p.locations[li];
        const VkGL::ShaderUniform& u = p.info.uniforms[(size_t)L.uniform];
        if (u.isSampler) {
            int unit = iv ? iv[e] : (int)f[e * components];
            p.units[(size_t)L.uniform][(size_t)L.element] = unit;
            p.setFrame = 0;
            continue;
        }
        uint32_t type = u.glType;
        uint8_t* dst = p.data.data() + L.offset;
        if (L.offset + 4 > p.data.size()) continue;
        bool isMatrix = type == GL_FLOAT_MAT4 || type == X_FLOAT_MAT3 || type == X_FLOAT_MAT2;
        if (isMatrix) {
            int n = type == GL_FLOAT_MAT4 ? 4 : type == X_FLOAT_MAT3 ? 3 : 2;
            for (int c = 0; c < n; ++c) {
                size_t off = L.offset + (size_t)c * u.matrixStride;
                if (off + (size_t)n * 4 <= p.data.size()) std::memcpy(p.data.data() + off, f + (size_t)e * n * n + (size_t)c * n, (size_t)n * 4);
            }
        } else if (IsIntType(type)) {
            for (int k = 0; k < components && L.offset + (size_t)k * 4 + 4 <= p.data.size(); ++k) {
                int v = iv ? iv[e * components + k] : (int)f[e * components + k];
                std::memcpy(dst + k * 4, &v, 4);
            }
        } else {
            for (int k = 0; k < components && L.offset + (size_t)k * 4 + 4 <= p.data.size(); ++k) {
                float v = f ? f[e * components + k] : (float)iv[e * components + k];
                std::memcpy(dst + k * 4, &v, 4);
            }
        }
        p.dirty = true;
    }
}

void DestroyProgramObjects(ProgramObj& p, bool later)
{
    VkDevice d = B->device;
    VkShaderModule v = p.vert, f = p.frag;
    VkDescriptorSetLayout s = p.setLayout;
    VkPipelineLayout l = p.layout;
    p.vert = p.frag = VK_NULL_HANDLE; p.setLayout = VK_NULL_HANDLE; p.layout = VK_NULL_HANDLE;
    auto fn = [d, v, f, s, l]() {
        if (v) vkDestroyShaderModule(d, v, nullptr);
        if (f) vkDestroyShaderModule(d, f, nullptr);
        if (l) vkDestroyPipelineLayout(d, l, nullptr);
        if (s) vkDestroyDescriptorSetLayout(d, s, nullptr);
    };
    if (later) Later(fn); else fn();
}

void Link(ProgramObj& p)
{
    p.linked = false;
    p.log.clear();
    auto vs = B->shaders.find(p.vs), fs = B->shaders.find(p.fs);
    if (vs == B->shaders.end() || fs == B->shaders.end()) { p.log = "a vertex and a fragment shader are needed"; return; }
    VkGL::CompiledProgram c = VkGL::CompileProgram(vs->second.source, fs->second.source, B->dev->EnabledFeatures().shaderClipDistance);
    if (!c.ok) { p.log = c.log; return; }
    DestroyProgramObjects(p, true);
    VkShaderModuleCreateInfo mi { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    mi.codeSize = c.vertexSpirv.size() * 4;
    mi.pCode = c.vertexSpirv.data();
    vkCreateShaderModule(B->device, &mi, nullptr, &p.vert);
    mi.codeSize = c.fragmentSpirv.size() * 4;
    mi.pCode = c.fragmentSpirv.data();
    vkCreateShaderModule(B->device, &mi, nullptr, &p.frag);

    std::vector<VkDescriptorSetLayoutBinding> bindings;
    const VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    if (c.defaultBinding >= 0) bindings.push_back({ (uint32_t)c.defaultBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, stages, nullptr });
    for (const auto& b : c.blocks) bindings.push_back({ b.binding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, stages, nullptr });
    for (const auto& u : c.uniforms)
        if (u.isSampler) bindings.push_back({ u.binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, (uint32_t)u.arraySize, stages, nullptr });
    VkDescriptorSetLayoutCreateInfo li { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    li.bindingCount = (uint32_t)bindings.size();
    li.pBindings = bindings.data();
    vkCreateDescriptorSetLayout(B->device, &li, nullptr, &p.setLayout);
    VkPipelineLayoutCreateInfo pi { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pi.setLayoutCount = 1;
    pi.pSetLayouts = &p.setLayout;
    vkCreatePipelineLayout(B->device, &pi, nullptr, &p.layout);

    c.vertexSpirv.clear(); c.vertexSpirv.shrink_to_fit();
    c.fragmentSpirv.clear(); c.fragmentSpirv.shrink_to_fit();
    p.info = std::move(c);
    p.data.assign((p.info.defaultSize + 15) & ~15u, 0);
    p.locations.clear();
    p.units.assign(p.info.uniforms.size(), {});
    for (size_t i = 0; i < p.info.uniforms.size(); ++i) {
        const auto& u = p.info.uniforms[i];
        if (u.block >= 0) continue;                      // uniforms in named blocks have no location
        if (u.isSampler) p.units[i].assign((size_t)u.arraySize, 0);
        for (int e = 0; e < u.arraySize; ++e)
            p.locations.push_back({ (int)i, e, u.offset + (uint32_t)e * u.arrayStride });
    }
    p.blockPoints.assign(p.info.blocks.size(), 0);
    // "uniform float x = 0.5;" starting values
    for (const auto& d : p.info.defaults)
        for (size_t i = 0; i < p.info.uniforms.size(); ++i) {
            const auto& u = p.info.uniforms[i];
            if (u.block >= 0 || u.isSampler || u.name != d.first) continue;
            for (size_t li = 0; li < p.locations.size(); ++li)
                if (p.locations[li].uniform == (int)i && p.locations[li].element == 0) {
                    int comps = (int)std::min<size_t>(d.second.size(), ComponentsOf(u.glType));
                    if (u.glType == GL_FLOAT_MAT4 || u.glType == X_FLOAT_MAT3 || u.glType == X_FLOAT_MAT2) {
                        if (d.second.size() == ComponentsOf(u.glType)) WriteUniform(p, (GLint)li, d.second.data(), nullptr, comps, 1);
                    } else {
                        WriteUniform(p, (GLint)li, d.second.data(), nullptr, comps, 1);
                    }
                }
        }
    p.generation++;
    p.dirty = true;
    p.setFrame = 0;
    p.linked = true;
}

// ================================================================================ pipelines
VkFormat AttribFormat(const Attrib& a, bool intInput)
{
    int n = std::clamp(a.size, 1, 4) - 1;
    static const VkFormat f32[4] = { VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT };
    static const VkFormat f16[4] = { VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R16G16B16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT };
    static const VkFormat ub[3][4] = {
        { VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8_UNORM, VK_FORMAT_R8G8B8A8_UNORM },
        { VK_FORMAT_R8_UINT, VK_FORMAT_R8G8_UINT, VK_FORMAT_R8G8B8_UINT, VK_FORMAT_R8G8B8A8_UINT },
        { VK_FORMAT_R8_USCALED, VK_FORMAT_R8G8_USCALED, VK_FORMAT_R8G8B8_USCALED, VK_FORMAT_R8G8B8A8_USCALED } };
    static const VkFormat us[3][4] = {
        { VK_FORMAT_R16_UNORM, VK_FORMAT_R16G16_UNORM, VK_FORMAT_R16G16B16_UNORM, VK_FORMAT_R16G16B16A16_UNORM },
        { VK_FORMAT_R16_UINT, VK_FORMAT_R16G16_UINT, VK_FORMAT_R16G16B16_UINT, VK_FORMAT_R16G16B16A16_UINT },
        { VK_FORMAT_R16_USCALED, VK_FORMAT_R16G16_USCALED, VK_FORMAT_R16G16B16_USCALED, VK_FORMAT_R16G16B16A16_USCALED } };
    static const VkFormat i32[4] = { VK_FORMAT_R32_SINT, VK_FORMAT_R32G32_SINT, VK_FORMAT_R32G32B32_SINT, VK_FORMAT_R32G32B32A32_SINT };
    static const VkFormat u32[4] = { VK_FORMAT_R32_UINT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32G32B32_UINT, VK_FORMAT_R32G32B32A32_UINT };
    int kind = a.normalized ? 0 : intInput ? 1 : 2;
    switch (a.type) {
    case GL_UNSIGNED_BYTE: return ub[kind][n];
    case X_UNSIGNED_SHORT: return us[kind][n];
    case GL_HALF_FLOAT: return f16[n];
    case GL_INT: return i32[n];
    case GL_UNSIGNED_INT: return u32[n];
    default: return f32[n];
    }
}

uint32_t AttribSize(const Attrib& a) { return (uint32_t)(std::clamp(a.size, 1, 4) * TypeSize(a.type)); }

VkBlendFactor BlendFactor(GLenum f)
{
    switch (f) {
    case GL_ZERO: return VK_BLEND_FACTOR_ZERO;
    case GL_ONE: return VK_BLEND_FACTOR_ONE;
    case X_SRC_COLOR: return VK_BLEND_FACTOR_SRC_COLOR;
    case X_ONE_MINUS_SRC_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case GL_SRC_ALPHA: return VK_BLEND_FACTOR_SRC_ALPHA;
    case GL_ONE_MINUS_SRC_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case X_DST_ALPHA: return VK_BLEND_FACTOR_DST_ALPHA;
    case X_ONE_MINUS_DST_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case GL_DST_COLOR: return VK_BLEND_FACTOR_DST_COLOR;
    case X_ONE_MINUS_DST_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case X_SRC_ALPHA_SATURATE: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    default: return VK_BLEND_FACTOR_ONE;
    }
}
VkBlendOp BlendOp(GLenum e)
{
    switch (e) {
    case X_FUNC_SUBTRACT: return VK_BLEND_OP_SUBTRACT;
    case X_FUNC_REVERSE_SUBTRACT: return VK_BLEND_OP_REVERSE_SUBTRACT;
    case X_MIN: return VK_BLEND_OP_MIN;
    case X_MAX: return VK_BLEND_OP_MAX;
    default: return VK_BLEND_OP_ADD;
    }
}
VkCompareOp CompareOp(GLenum f)
{
    switch (f) {
    case X_NEVER: return VK_COMPARE_OP_NEVER;
    case GL_LESS: return VK_COMPARE_OP_LESS;
    case X_EQUAL: return VK_COMPARE_OP_EQUAL;
    case GL_LEQUAL: return VK_COMPARE_OP_LESS_OR_EQUAL;
    case X_GREATER: return VK_COMPARE_OP_GREATER;
    case X_NOTEQUAL: return VK_COMPARE_OP_NOT_EQUAL;
    case X_GEQUAL: return VK_COMPARE_OP_GREATER_OR_EQUAL;
    default: return VK_COMPARE_OP_ALWAYS;
    }
}

VkPipeline PipelineFor(ProgramObj& p, GLuint progName, GLenum mode)
{
    const GLState& s = B->st;
    const VertexArrayObj& vao = B->vaos[s.vao];
    PipelineKey k;
    std::memset(&k, 0, sizeof(k));
    k.program = ((uint64_t)progName << 32) | p.generation;
    VkRenderPass rp = RenderPassFor(B->passColor ? B->passColor->format : VK_FORMAT_UNDEFINED,
                                    B->passDepth ? B->passDepth->format : VK_FORMAT_UNDEFINED);
    k.renderPass = (uint64_t)rp;
    k.topology = (uint8_t)(mode == GL_LINES ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : mode == X_LINE_STRIP ? VK_PRIMITIVE_TOPOLOGY_LINE_STRIP :
                 mode == X_TRIANGLE_STRIP ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : mode == X_TRIANGLE_FAN ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN :
                 mode == X_POINTS ? VK_PRIMITIVE_TOPOLOGY_POINT_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    k.polygon = (uint8_t)(B->features.fillModeNonSolid && s.polygonMode == GL_LINE ? VK_POLYGON_MODE_LINE :
                          B->features.fillModeNonSolid && s.polygonMode == X_POINT ? VK_POLYGON_MODE_POINT : VK_POLYGON_MODE_FILL);
    k.cull = (uint8_t)(!s.cull ? VK_CULL_MODE_NONE : s.cullFace == X_FRONT ? VK_CULL_MODE_FRONT_BIT :
                       s.cullFace == GL_FRONT_AND_BACK ? VK_CULL_MODE_FRONT_AND_BACK : VK_CULL_MODE_BACK_BIT);
    k.hasDepth = B->passDepth != nullptr;
    k.hasColor = B->passColor != nullptr;
    if (k.hasDepth) {
        k.depthTest = s.depthTest;
        k.depthWrite = s.depthTest && s.depthMask;      // OpenGL writes depth only while testing it
        k.depthOp = (uint8_t)CompareOp(s.depthFunc);
    }
    if (k.hasColor && s.blend) {
        k.blend = 1;
        k.srcRGB = (uint8_t)BlendFactor(s.srcRGB); k.dstRGB = (uint8_t)BlendFactor(s.dstRGB);
        k.srcA = (uint8_t)BlendFactor(s.srcA);     k.dstA = (uint8_t)BlendFactor(s.dstA);
        k.opRGB = (uint8_t)BlendOp(s.eqRGB);       k.opA = (uint8_t)BlendOp(s.eqA);
    }
    for (const auto& in : p.info.inputs) {
        if (in.location >= (uint32_t)kAttribs) continue;
        const Attrib& a = vao.attribs[in.location];
        bool fed = false;
        if (a.enabled && a.buffer) { auto bit = B->buffers.find(a.buffer); fed = bit != B->buffers.end() && bit->second.block; }
        if (fed) {
            k.attribFormat[in.location] = (uint32_t)AttribFormat(a, in.isInt);
            k.attribStride[in.location] = a.stride ? (uint32_t)a.stride : AttribSize(a);
        } else {
            k.attribFormat[in.location] = (uint32_t)(in.isInt ? VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_SFLOAT);
            k.attribStride[in.location] = 0;
        }
    }
    auto it = B->pipelines.find(k);
    if (it != B->pipelines.end()) return it->second;

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[0].module = p.vert; stages[0].pName = "main";
    stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = p.frag; stages[1].pName = "main";
    std::vector<VkVertexInputBindingDescription> vb;
    std::vector<VkVertexInputAttributeDescription> va;
    for (const auto& in : p.info.inputs) {
        if (in.location >= (uint32_t)kAttribs) continue;
        vb.push_back({ in.location, k.attribStride[in.location], VK_VERTEX_INPUT_RATE_VERTEX });
        va.push_back({ in.location, in.location, (VkFormat)k.attribFormat[in.location], 0 });
    }
    VkPipelineVertexInputStateCreateInfo vi { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    vi.vertexBindingDescriptionCount = (uint32_t)vb.size();
    vi.pVertexBindingDescriptions = vb.data();
    vi.vertexAttributeDescriptionCount = (uint32_t)va.size();
    vi.pVertexAttributeDescriptions = va.data();
    VkPipelineInputAssemblyStateCreateInfo ia { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = (VkPrimitiveTopology)k.topology;
    VkPipelineViewportStateCreateInfo vp { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = (VkPolygonMode)k.polygon;
    rs.cullMode = (VkCullModeFlags)k.cull;
    // OpenGL's default front face is counter-clockwise. Both APIs put the same rows in memory, but
    // Vulkan's facing formula has the opposite sign, so OpenGL's CCW is Vulkan's CLOCKWISE.
    rs.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rs.lineWidth = 1.0f;
    // OpenGL's line rule (Bresenham / diamond-exit) when the GPU offers it
    VkPipelineRasterizationLineStateCreateInfoEXT line { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_LINE_STATE_CREATE_INFO_EXT };
    line.lineRasterizationMode = VK_LINE_RASTERIZATION_MODE_BRESENHAM_EXT;
    if (B->dev->BresenhamLines()) rs.pNext = &line;
    VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = k.depthTest;
    ds.depthWriteEnable = k.depthWrite;
    ds.depthCompareOp = k.depthTest ? (VkCompareOp)k.depthOp : VK_COMPARE_OP_ALWAYS;
    VkPipelineColorBlendAttachmentState cba {};
    cba.blendEnable = k.blend;
    cba.srcColorBlendFactor = (VkBlendFactor)k.srcRGB; cba.dstColorBlendFactor = (VkBlendFactor)k.dstRGB;
    cba.srcAlphaBlendFactor = (VkBlendFactor)k.srcA;   cba.dstAlphaBlendFactor = (VkBlendFactor)k.dstA;
    cba.colorBlendOp = (VkBlendOp)k.opRGB;             cba.alphaBlendOp = (VkBlendOp)k.opA;
    cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cb.attachmentCount = k.hasColor ? 1 : 0;
    cb.pAttachments = &cba;
    VkDynamicState dyn[3] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_LINE_WIDTH };
    VkPipelineDynamicStateCreateInfo dy { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    dy.dynamicStateCount = B->features.wideLines ? 3 : 2;
    dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo ci { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    ci.stageCount = 2;
    ci.pStages = stages;
    ci.pVertexInputState = &vi;
    ci.pInputAssemblyState = &ia;
    ci.pViewportState = &vp;
    ci.pRasterizationState = &rs;
    ci.pMultisampleState = &ms;
    ci.pDepthStencilState = &ds;
    ci.pColorBlendState = &cb;
    ci.pDynamicState = &dy;
    ci.layout = p.layout;
    ci.renderPass = rp;
    VkPipeline pipe = VK_NULL_HANDLE;
    auto pipeStart = std::chrono::steady_clock::now();
    g_stats.pipelines++;
    VkResult pipeResult = vkCreateGraphicsPipelines(B->device, VK_NULL_HANDLE, 1, &ci, nullptr, &pipe);
    g_stats.pipelineMs += (long)MsSince(pipeStart);
    if (pipeResult != VK_SUCCESS) {
        WarnOnce("a pipeline couldn't be made");
        pipe = VK_NULL_HANDLE;
    }
    B->pipelines[k] = pipe;
    return pipe;
}

// ================================================================================ descriptors
VkDescriptorSet NewSet(VkDescriptorSetLayout layout)
{
    Slot& s = B->slots[B->slot];
    for (;;) {
        if (s.descriptorPool == s.descriptorPools.size()) {
            VkDescriptorPoolSize sizes[3] = {
                { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 512 },
                { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1024 },
                { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096 } };
            VkDescriptorPoolCreateInfo ci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
            ci.maxSets = 512;
            ci.poolSizeCount = 3;
            ci.pPoolSizes = sizes;
            VkDescriptorPool pool = VK_NULL_HANDLE;
            if (vkCreateDescriptorPool(B->device, &ci, nullptr, &pool) != VK_SUCCESS) return VK_NULL_HANDLE;
            s.descriptorPools.push_back(pool);
        }
        VkDescriptorSetAllocateInfo ai { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        ai.descriptorPool = s.descriptorPools[s.descriptorPool];
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        VkDescriptorSet set = VK_NULL_HANDLE;
        if (vkAllocateDescriptorSets(B->device, &ai, &set) == VK_SUCCESS) return set;
        ++s.descriptorPool;                             // this pool is full: next one
    }
}

TextureObj* g_targetColor = nullptr;   // the framebuffer the current draw goes into
TextureObj* g_targetDepth = nullptr;

TextureObj* TextureForUnit(int unit)
{
    if (unit < 0 || unit >= kUnits) return &B->blackTexture;
    auto it = B->textures.find(B->st.textures[unit]);
    if (it == B->textures.end() || !it->second->image) return &B->blackTexture;
    TextureObj* t = it->second.get();
    // a shader can't read the image it's drawing into (OpenGL calls that undefined): give it black
    if (t == g_targetColor || t == g_targetDepth) return &B->blackTexture;
    return t;
}

// ================================================================================ drawing
bool Draw(GLenum mode, GLint first, GLsizei count, bool indexed, GLenum indexType, uintptr_t indexOffset, GLint baseVertex)
{
    if (count <= 0) return false;
    auto pit = B->programs.find(B->st.program);
    if (pit == B->programs.end() || !pit->second->linked) return false;
    ProgramObj& p = *pit->second;
    if (B->st.viewport[2] <= 0 || B->st.viewport[3] <= 0) return false;
    VkCommandBuffer cb = Main();

    // 1. textures the shader reads must be readable before the render pass starts
    Attachments(B->st.drawFbo, g_targetColor, g_targetDepth);
    for (size_t i = 0; i < p.info.uniforms.size(); ++i) {
        if (!p.info.uniforms[i].isSampler) continue;
        for (int unit : p.units[i]) {
            TextureObj* t = TextureForUnit(unit);
            if (t->layout != ReadLayout(*t)) { EndPass(); Transition(cb, *t, ReadLayout(*t)); }
            t->lastUse = B->frame;
        }
    }
    if (!BeginPass()) return false;

    // 2. pipeline + dynamic state
    const bool freshBindings = !B->dynamicValid;           // new command buffer / pass: nothing is bound yet
    VkPipeline pipe = PipelineFor(p, B->st.program, mode);
    if (!pipe) return false;
    if (pipe != B->boundPipeline) { vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); B->boundPipeline = pipe; }
    const GLState& s = B->st;
    VkViewport vp { (float)s.viewport[0], (float)s.viewport[1], (float)s.viewport[2], (float)s.viewport[3], 0.0f, 1.0f };
    VkRect2D sc { { 0, 0 }, { (uint32_t)B->passW, (uint32_t)B->passH } };
    if (s.scissorTest) {
        int x0 = std::clamp(s.scissor[0], 0, B->passW), y0 = std::clamp(s.scissor[1], 0, B->passH);
        int x1 = std::clamp(s.scissor[0] + s.scissor[2], 0, B->passW), y1 = std::clamp(s.scissor[1] + s.scissor[3], 0, B->passH);
        if (x1 <= x0 || y1 <= y0) return false;
        sc = { { x0, y0 }, { (uint32_t)(x1 - x0), (uint32_t)(y1 - y0) } };
    }
    if (!B->dynamicValid || std::memcmp(&vp, &B->boundViewport, sizeof(vp)) != 0) { vkCmdSetViewport(cb, 0, 1, &vp); B->boundViewport = vp; }
    if (!B->dynamicValid || std::memcmp(&sc, &B->boundScissor, sizeof(sc)) != 0) { vkCmdSetScissor(cb, 0, 1, &sc); B->boundScissor = sc; }
    if (B->features.wideLines) {
        float lw = std::clamp(s.lineWidth, B->limits.lineWidthRange[0], B->limits.lineWidthRange[1]);
        if (!B->dynamicValid || lw != B->boundLineWidth) { vkCmdSetLineWidth(cb, lw); B->boundLineWidth = lw; }
    }
    B->dynamicValid = true;

    // 3. vertex + index buffers (the version each buffer has right now)
    VertexArrayObj& vao = B->vaos[s.vao];
    for (const auto& in : p.info.inputs) {
        if (in.location >= (uint32_t)kAttribs) continue;
        const Attrib& a = vao.attribs[in.location];
        BufferBlock* blk = nullptr;
        VkDeviceSize off = 0;
        if (a.enabled && a.buffer) {
            auto bit = B->buffers.find(a.buffer);
            if (bit != B->buffers.end() && bit->second.block) { blk = bit->second.block; off = a.offset; }
        }
        if (!blk) blk = B->zeroVertices;
        blk->lastUse = B->frame;
        if (freshBindings || B->boundVB[in.location] != blk->buffer || B->boundVBOffset[in.location] != off) {
            vkCmdBindVertexBuffers(cb, in.location, 1, &blk->buffer, &off);
            B->boundVB[in.location] = blk->buffer;
            B->boundVBOffset[in.location] = off;
        }
    }
    if (indexed) {
        auto bit = B->buffers.find(vao.elements);
        if (bit == B->buffers.end() || !bit->second.block) { WarnOnce("glDrawElements without an index buffer"); return false; }
        BufferBlock* blk = bit->second.block;
        blk->lastUse = B->frame;
        if (indexType == GL_UNSIGNED_BYTE) { WarnOnce("8-bit indices aren't supported"); return false; }
        VkIndexType it = indexType == X_UNSIGNED_SHORT ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32;
        if (freshBindings || B->boundIB != blk->buffer || B->boundIBOffset != (VkDeviceSize)indexOffset || B->boundIBType != it) {
            vkCmdBindIndexBuffer(cb, blk->buffer, indexOffset, it);
            B->boundIB = blk->buffer;
            B->boundIBOffset = (VkDeviceSize)indexOffset;
            B->boundIBType = it;
        }
    }

    // 4. loose uniforms -> this frame's uniform memory (only when they changed)
    uint32_t dynamicOffset = 0;
    if (p.info.defaultBinding >= 0) {
        if (p.dirty || p.uploadFrame != B->frame) {
            RingAlloc a = RingAllocate(B->slots[B->slot].uniforms, p.data.size(), std::max<VkDeviceSize>(B->limits.minUniformBufferOffsetAlignment, 16));
            std::memcpy(a.ptr, p.data.data(), p.data.size());
            p.uploadBuffer = a.buffer;
            p.uploadOffset = (uint32_t)a.offset;
            p.uploadFrame = B->frame;
            p.dirty = false;
        }
        dynamicOffset = p.uploadOffset;
    }

    // 5. descriptor set: reuse the last one if nothing it points at changed
    //    (the lists are kept between draws: no new memory for each one)
    static std::vector<uint64_t> key;
    static std::vector<BufferBlock*> blockBuffers;
    static std::vector<TextureObj*> samplerTextures;
    key.clear();
    key.push_back((uint64_t)p.uploadBuffer);
    blockBuffers.assign(p.info.blocks.size(), nullptr);
    for (size_t b = 0; b < p.info.blocks.size(); ++b) {
        GLuint point = p.blockPoints[b];
        BufferBlock* blk = nullptr;
        if (point < (GLuint)kUniformPoints) {
            auto bit = B->buffers.find(s.uniformPoints[point]);
            if (bit != B->buffers.end()) blk = bit->second.block;
        }
        if (!blk) blk = B->zeroUniforms;
        blk->lastUse = B->frame;
        blockBuffers[b] = blk;
        key.push_back((uint64_t)blk->buffer);
    }
    samplerTextures.clear();
    for (size_t i = 0; i < p.info.uniforms.size(); ++i) {
        if (!p.info.uniforms[i].isSampler) continue;
        for (int unit : p.units[i]) {
            TextureObj* t = TextureForUnit(unit);
            samplerTextures.push_back(t);
            key.push_back((uint64_t)t->sampleView);
            key.push_back((uint64_t)SamplerFor(*t));
        }
    }
    if (p.setFrame != B->frame || key != p.setKey || !p.set) {
        VkDescriptorSet set = NewSet(p.setLayout);
        g_stats.sets++;
        if (!set) return false;
        static std::vector<VkWriteDescriptorSet> writes;
        static std::vector<VkDescriptorBufferInfo> bufInfos;
        static std::vector<VkDescriptorImageInfo> imgInfos;
        writes.clear(); bufInfos.clear(); imgInfos.clear();
        bufInfos.reserve(1 + p.info.blocks.size());     // (pointers into these are kept below: no regrowing)
        imgInfos.reserve(samplerTextures.size());
        if (p.info.defaultBinding >= 0) {
            bufInfos.push_back({ p.uploadBuffer, 0, (VkDeviceSize)p.data.size() });
            VkWriteDescriptorSet w { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            w.dstSet = set; w.dstBinding = (uint32_t)p.info.defaultBinding; w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; w.pBufferInfo = &bufInfos.back();
            writes.push_back(w);
        }
        for (size_t b = 0; b < p.info.blocks.size(); ++b) {
            VkDeviceSize range = std::min<VkDeviceSize>({ blockBuffers[b]->size, (VkDeviceSize)B->limits.maxUniformBufferRange,
                                                          std::max<VkDeviceSize>((p.info.blocks[b].size + 15) & ~15u, 16) });
            bufInfos.push_back({ blockBuffers[b]->buffer, 0, range });
            VkWriteDescriptorSet w { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            w.dstSet = set; w.dstBinding = p.info.blocks[b].binding; w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w.pBufferInfo = &bufInfos.back();
            writes.push_back(w);
        }
        size_t ti = 0;
        for (size_t i = 0; i < p.info.uniforms.size(); ++i) {
            const auto& u = p.info.uniforms[i];
            if (!u.isSampler) continue;
            size_t start = imgInfos.size();
            for (size_t e = 0; e < p.units[i].size(); ++e, ++ti) {
                TextureObj* t = samplerTextures[ti];
                imgInfos.push_back({ SamplerFor(*t), t->sampleView, ReadLayout(*t) });
            }
            VkWriteDescriptorSet w { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            w.dstSet = set; w.dstBinding = u.binding; w.descriptorCount = (uint32_t)p.units[i].size();
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &imgInfos[start];
            writes.push_back(w);
        }
        vkUpdateDescriptorSets(B->device, (uint32_t)writes.size(), writes.data(), 0, nullptr);
        p.set = set;
        p.setKey = key;
        p.setFrame = B->frame;
    }
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p.layout, 0, 1, &p.set,
                            p.info.defaultBinding >= 0 ? 1u : 0u, &dynamicOffset);

    g_stats.draws++;
    if (indexed) vkCmdDrawIndexed(cb, (uint32_t)count, 1, 0, baseVertex, 0);
    else vkCmdDraw(cb, (uint32_t)count, 1, (uint32_t)first, 0);
    return true;
}

// ================================================================================ frames
void Submit(VkFence fence, const std::vector<VkSemaphore>& wait, const std::vector<VkSemaphore>& signal)
{
    EndPass();
    std::vector<VkCommandBuffer> cbs;
    if (B->upload) { vkEndCommandBuffer(B->upload); cbs.push_back(B->upload); }
    if (B->main) { vkEndCommandBuffer(B->main); cbs.push_back(B->main); }
    B->upload = B->main = VK_NULL_HANDLE;
    std::vector<VkPipelineStageFlags> stages(wait.size(), VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkSubmitInfo si { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.waitSemaphoreCount = (uint32_t)wait.size();
    si.pWaitSemaphores = wait.data();
    si.pWaitDstStageMask = stages.data();
    si.commandBufferCount = (uint32_t)cbs.size();
    si.pCommandBuffers = cbs.data();
    si.signalSemaphoreCount = (uint32_t)signal.size();
    si.pSignalSemaphores = signal.data();
    VkResult r = vkQueueSubmit(B->queue, 1, &si, fence);
    if (r != VK_SUCCESS) Log::Error("Vulkan: submitting the frame failed: %s", ResultName(r));
}

// Runs everything recorded so far and waits for it (glReadPixels needs the result now)
void FlushAndWait()
{
    auto t0 = std::chrono::steady_clock::now();
    g_stats.flushes++;
    Submit(B->flushFence, {}, {});
    vkWaitForFences(B->device, 1, &B->flushFence, VK_TRUE, UINT64_MAX);
    g_stats.flushMs += MsSince(t0);
    vkResetFences(B->device, 1, &B->flushFence);
}

void RecycleSlot(Slot& s)
{
    vkResetCommandPool(B->device, s.pool, 0);
    s.cmdsUsed = 0;
    for (VkDescriptorPool p : s.descriptorPools) vkResetDescriptorPool(B->device, p, 0);
    s.descriptorPool = 0;
    for (Ring* r : { &s.uniforms, &s.staging }) { for (auto& c : r->chunks) c.used = 0; r->current = 0; }
    for (BufferBlock* b : s.released) FreeBlockNow(b);
    s.released.clear();
    for (auto& fn : s.destroy) fn();
    s.destroy.clear();
    s.semaphoresUsed = 0;
}

void NextFrame()
{
    B->slot = (B->slot + 1) % kFrames;
    Slot& s = B->slots[B->slot];
    if (s.submitted) {
        auto t0 = std::chrono::steady_clock::now();
        vkWaitForFences(B->device, 1, &s.fence, VK_TRUE, UINT64_MAX);
        g_stats.fenceMs += MsSince(t0);
        vkResetFences(B->device, 1, &s.fence);
        s.submitted = false;
        B->completed = std::max(B->completed, s.frame);
    }
    RecycleSlot(s);
    B->frame++;
    s.frame = B->frame;
    B->boundPipeline = VK_NULL_HANDLE;
    B->dynamicValid = false;
}

VkSemaphore SlotSemaphore()
{
    Slot& s = B->slots[B->slot];
    if (s.semaphoresUsed == s.semaphores.size()) {
        VkSemaphoreCreateInfo ci { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        VkSemaphore sem;
        vkCreateSemaphore(B->device, &ci, nullptr, &sem);
        s.semaphores.push_back(sem);
    }
    return s.semaphores[s.semaphoresUsed++];
}

// ---- swapchains ---------------------------------------------------------------------------------
void DestroySwapchainImages(Swapchain& sc)
{
    for (VkSemaphore s : sc.done) vkDestroySemaphore(B->device, s, nullptr);
    sc.done.clear();
    sc.images.clear();
}

bool BuildSwapchain(Swapchain& sc)
{
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(sc.window, &fbw, &fbh);
    if (fbw <= 0 || fbh <= 0) return false;
    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(B->gpu, sc.surface, &caps) != VK_SUCCESS) return false;
    if (sc.format == VK_FORMAT_UNDEFINED) {
        uint32_t n = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(B->gpu, sc.surface, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(n);
        vkGetPhysicalDeviceSurfaceFormatsKHR(B->gpu, sc.surface, &n, formats.data());
        if (formats.empty()) return false;
        sc.format = formats[0].format == VK_FORMAT_UNDEFINED ? VK_FORMAT_B8G8R8A8_UNORM : formats[0].format;
        for (auto f : formats)
            if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { sc.format = f.format; break; }
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(B->gpu, sc.format, &fp);
        if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT))
            Log::Warn("Vulkan renderer: this window's image format can't be blitted to - the picture may not show");
    }
    const bool popup = sc.ownsSurface;                        // (popup windows never make the editor wait)
    const char* syncName = "";
    const VkPresentModeKHR mode = VulkanDevice::PickPresentMode(B->gpu, sc.surface, sc.vsync, popup, &syncName);
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {
        extent.width = std::clamp((uint32_t)fbw, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = std::clamp((uint32_t)fbh, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
#if defined(__ANDROID__)
    // Android reports the screen in its natural (often portrait) orientation. Frames are made the size of the
    // window as the player holds the phone, and the system turns them (IDENTITY below)
    if (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) {
        extent.width  = std::clamp((uint32_t)fbw, caps.minImageExtent.width,  caps.maxImageExtent.width);
        extent.height = std::clamp((uint32_t)fbh, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
#endif
    if (extent.width == 0 || extent.height == 0) return false;
    const uint32_t count = VulkanDevice::ScreenImageCount(caps, mode);
    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for (auto a : { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR })
        if (caps.supportedCompositeAlpha & a) { alpha = a; break; }
    VkSwapchainCreateInfoKHR ci { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    ci.surface = sc.surface;
    ci.minImageCount = count;
    ci.imageFormat = sc.format;
    ci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    uint32_t families[2] = { B->dev->GraphicsQueueFamily(), B->dev->PresentQueueFamily() };
    ci.imageSharingMode = families[0] != families[1] ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
    ci.queueFamilyIndexCount = families[0] != families[1] ? 2 : 0;
    ci.pQueueFamilyIndices = families;
    ci.preTransform = caps.currentTransform;
#if defined(__ANDROID__)
    if (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
#endif
    ci.compositeAlpha = alpha;
    ci.presentMode = mode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = sc.swapchain;
    VkSwapchainKHR fresh = VK_NULL_HANDLE;
    VkResult r = vkCreateSwapchainKHR(B->device, &ci, nullptr, &fresh);
    if (r != VK_SUCCESS) { Log::Error("Vulkan: making the window's swapchain failed: %s", ResultName(r)); return false; }
    vkDeviceWaitIdle(B->device);
    DestroySwapchainImages(sc);
    if (sc.swapchain) vkDestroySwapchainKHR(B->device, sc.swapchain, nullptr);
    sc.swapchain = fresh;
    sc.extent = extent;
    sc.madeForW = fbw; sc.madeForH = fbh;
    uint32_t n = 0;
    vkGetSwapchainImagesKHR(B->device, sc.swapchain, &n, nullptr);
    sc.images.resize(n);
    vkGetSwapchainImagesKHR(B->device, sc.swapchain, &n, sc.images.data());
    sc.done.resize(n);
    for (auto& s : sc.done) { VkSemaphoreCreateInfo si { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; vkCreateSemaphore(B->device, &si, nullptr, &s); }
    sc.dirty = false;
    if (!popup) {
        if (std::strcmp(syncName, GraphicsDevice::SyncInUse()) != 0) Log::Info("Sync: %s (%u screen images)", syncName, n);
        GraphicsDevice::SetSyncInUse(syncName);
    }
    return true;
}

void DestroySwapchain(Swapchain& sc)
{
    DestroySwapchainImages(sc);
    if (sc.swapchain) vkDestroySwapchainKHR(B->device, sc.swapchain, nullptr);
    sc.swapchain = VK_NULL_HANDLE;
    if (sc.ownsSurface && sc.surface) vkDestroySurfaceKHR(B->dev->Instance(), sc.surface, nullptr);
    sc.surface = VK_NULL_HANDLE;
}

// Copies 'src' into the window's next image, upside down (OpenGL rows start at the bottom)
struct Present { Swapchain* sc; uint32_t index; };
bool RecordPresent(Swapchain& sc, TextureObj& src, std::vector<VkSemaphore>& wait, std::vector<Present>& presents)
{
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(sc.window, &fbw, &fbh);
    if (fbw <= 0 || fbh <= 0) return false;                   // minimized
    if (sc.vsync != B->vsync) { sc.vsync = B->vsync; sc.dirty = true; }
    if (sc.dirty || !sc.swapchain || sc.madeForW != fbw || sc.madeForH != fbh)
        if (!BuildSwapchain(sc)) return false;
    VkSemaphore acquired = SlotSemaphore();
    uint32_t index = 0;
    auto acquireStart = std::chrono::steady_clock::now();
    VkResult r = vkAcquireNextImageKHR(B->device, sc.swapchain, UINT64_MAX, acquired, VK_NULL_HANDLE, &index);
    g_stats.acquireMs += MsSince(acquireStart);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { sc.dirty = true; B->slots[B->slot].semaphoresUsed--; return false; }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { B->slots[B->slot].semaphoresUsed--; return false; }
#if !defined(__ANDROID__)   // Android: SUBOPTIMAL every frame when not pre-rotated - see VulkanDevice.cpp
    if (r == VK_SUBOPTIMAL_KHR) sc.dirty = true;
#endif
    VkCommandBuffer cb = Main();
    EndPass();
    Transition(cb, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    src.lastUse = B->frame;
    Barrier(cb, sc.images[index], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageBlit b {};
    b.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    b.srcOffsets[1] = { src.width, src.height, 1 };
    b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    b.dstOffsets[0] = { 0, (int32_t)sc.extent.height, 0 };
    b.dstOffsets[1] = { (int32_t)sc.extent.width, 0, 1 };
    bool sameSize = (uint32_t)src.width == sc.extent.width && (uint32_t)src.height == sc.extent.height;
    vkCmdBlitImage(cb, src.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sc.images[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   1, &b, sameSize ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
    Barrier(cb, sc.images[index], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    wait.push_back(acquired);
    presents.push_back({ &sc, index });
    return true;
}

void ResizeDefaultFramebuffer()
{
    int w = 0, h = 0;
    glfwGetFramebufferSize(B->dev->MainWindow(), &w, &h);
    if (w <= 0 || h <= 0) return;
    if (B->defaultColor.image && B->defaultColor.width == w && B->defaultColor.height == h) return;
    if (B->passActive && B->passFbo == 0) EndPass();
    CreateImage(B->defaultColor, GL_RGBA8, w, h, 1);
    CreateImage(B->defaultDepth, GL_DEPTH24_STENCIL8, w, h, 1);
}

// ================================================================================ the OpenGL functions
ProgramObj* CurrentProgram()
{
    auto it = B->programs.find(B->st.program);
    return it == B->programs.end() ? nullptr : it->second.get();
}
TextureObj* BoundTexture()
{
    auto it = B->textures.find(B->st.textures[B->st.unit]);
    return it == B->textures.end() ? nullptr : it->second.get();
}
BufferObj* BoundBuffer(GLenum target)
{
    GLuint name = target == GL_ARRAY_BUFFER ? B->st.arrayBuffer :
                  target == GL_ELEMENT_ARRAY_BUFFER ? B->vaos[B->st.vao].elements :
                  target == GL_UNIFORM_BUFFER ? B->st.uniformBuffer : 0;
    if (!name) return nullptr;
    return &B->buffers[name];
}
GLuint NewName() { return B->nextName++; }

// ---- state ----
void BRICK_GLAPI VK_glViewport(GLint x, GLint y, GLsizei w, GLsizei h) { B->st.viewport[0] = x; B->st.viewport[1] = y; B->st.viewport[2] = w; B->st.viewport[3] = h; }
void BRICK_GLAPI VK_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) { B->st.scissor[0] = x; B->st.scissor[1] = y; B->st.scissor[2] = w; B->st.scissor[3] = h; }
void BRICK_GLAPI VK_glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { B->st.clearColor[0] = r; B->st.clearColor[1] = g; B->st.clearColor[2] = b; B->st.clearColor[3] = a; }
void SetCap(GLenum cap, bool on)
{
    switch (cap) {
    case GL_BLEND: B->st.blend = on; break;
    case GL_DEPTH_TEST: B->st.depthTest = on; break;
    case GL_CULL_FACE: B->st.cull = on; break;
    case X_SCISSOR_TEST: B->st.scissorTest = on; break;
    default: break;                                    // stencil, primitive restart, sRGB, debug output: not used
    }
}
void BRICK_GLAPI VK_glEnable(GLenum cap) { SetCap(cap, true); }
void BRICK_GLAPI VK_glDisable(GLenum cap) { SetCap(cap, false); }
GLboolean BRICK_GLAPI VK_glIsEnabled(GLenum cap)
{
    switch (cap) {
    case GL_BLEND: return B->st.blend; case GL_DEPTH_TEST: return B->st.depthTest;
    case GL_CULL_FACE: return B->st.cull; case X_SCISSOR_TEST: return B->st.scissorTest;
    default: return GL_FALSE;
    }
}
void BRICK_GLAPI VK_glDepthFunc(GLenum f) { B->st.depthFunc = f; }
void BRICK_GLAPI VK_glDepthMask(GLboolean on) { B->st.depthMask = on != 0; }
void BRICK_GLAPI VK_glBlendFunc(GLenum s, GLenum d) { B->st.srcRGB = B->st.srcA = s; B->st.dstRGB = B->st.dstA = d; }
void BRICK_GLAPI VK_glBlendFuncSeparate(GLenum sr, GLenum dr, GLenum sa, GLenum da) { B->st.srcRGB = sr; B->st.dstRGB = dr; B->st.srcA = sa; B->st.dstA = da; }
void BRICK_GLAPI VK_glBlendEquation(GLenum e) { B->st.eqRGB = B->st.eqA = e; }
void BRICK_GLAPI VK_glBlendEquationSeparate(GLenum r, GLenum a) { B->st.eqRGB = r; B->st.eqA = a; }
void BRICK_GLAPI VK_glCullFace(GLenum m) { B->st.cullFace = m; }
void BRICK_GLAPI VK_glPolygonMode(GLenum, GLenum m) { B->st.polygonMode = m; }
void BRICK_GLAPI VK_glLineWidth(GLfloat w) { B->st.lineWidth = w; }
GLenum BRICK_GLAPI VK_glGetError() { return GL_NO_ERROR; }
void BRICK_GLAPI VK_glPixelStorei(GLenum p, GLint v)
{
    switch (p) {
    case GL_UNPACK_ALIGNMENT: B->st.unpackAlignment = v; break;
    case X_UNPACK_ROW_LENGTH: B->st.unpackRowLength = v; break;
    case X_UNPACK_SKIP_ROWS: B->st.unpackSkipRows = v; break;
    case X_UNPACK_SKIP_PIXELS: B->st.unpackSkipPixels = v; break;
    case X_PACK_ALIGNMENT: B->st.packAlignment = v; break;
    default: break;
    }
}

const GLubyte* BRICK_GLAPI VK_glGetString(GLenum name)
{
    switch (name) {
    case GL_VENDOR: return (const GLubyte*)"Brick Engine";
    case GL_RENDERER: return (const GLubyte*)B->rendererString.c_str();
    case GL_VERSION: return (const GLubyte*)B->versionString.c_str();
    case GL_SHADING_LANGUAGE_VERSION: return (const GLubyte*)"3.30";
    default: return nullptr;
    }
}
const char* const kExtensions[] = { "GL_EXT_texture_filter_anisotropic", "GL_ARB_texture_filter_anisotropic" };
const GLubyte* BRICK_GLAPI VK_glGetStringi(GLenum name, GLuint i)
{
    if (name != GL_EXTENSIONS || !B->features.samplerAnisotropy || i >= 2) return nullptr;
    return (const GLubyte*)kExtensions[i];
}

void BRICK_GLAPI VK_glGetIntegerv(GLenum p, GLint* v)
{
    if (!v) return;
    const GLState& s = B->st;
    switch (p) {
    case GL_VIEWPORT: for (int i = 0; i < 4; ++i) v[i] = s.viewport[i]; break;
    case X_SCISSOR_BOX: for (int i = 0; i < 4; ++i) v[i] = s.scissor[i]; break;
    case GL_FRAMEBUFFER_BINDING: *v = (GLint)s.drawFbo; break;
    case X_READ_FRAMEBUFFER_BINDING: *v = (GLint)s.readFbo; break;
    case X_RENDERBUFFER_BINDING: *v = (GLint)s.renderbuffer; break;
    case X_CURRENT_PROGRAM: *v = (GLint)s.program; break;
    case X_ACTIVE_TEXTURE: *v = (GLint)(GL_TEXTURE0 + s.unit); break;
    case X_TEXTURE_BINDING_2D: *v = (GLint)s.textures[s.unit]; break;
    case X_ARRAY_BUFFER_BINDING: *v = (GLint)s.arrayBuffer; break;
    case X_ELEMENT_ARRAY_BUFFER_BINDING: *v = (GLint)B->vaos[s.vao].elements; break;
    case X_VERTEX_ARRAY_BINDING: *v = (GLint)s.vao; break;
    case X_UNIFORM_BUFFER_BINDING: *v = (GLint)s.uniformBuffer; break;
    case X_POLYGON_MODE: v[0] = v[1] = (GLint)s.polygonMode; break;
    case X_BLEND_SRC_RGB: *v = (GLint)s.srcRGB; break;
    case X_BLEND_DST_RGB: *v = (GLint)s.dstRGB; break;
    case X_BLEND_SRC_ALPHA: *v = (GLint)s.srcA; break;
    case X_BLEND_DST_ALPHA: *v = (GLint)s.dstA; break;
    case X_BLEND_EQUATION_RGB: *v = (GLint)s.eqRGB; break;
    case X_BLEND_EQUATION_ALPHA: *v = (GLint)s.eqA; break;
    case X_DEPTH_FUNC: *v = (GLint)s.depthFunc; break;
    case X_DEPTH_WRITEMASK: *v = s.depthMask; break;
    case X_CULL_FACE_MODE: *v = (GLint)s.cullFace; break;
    case GL_MAJOR_VERSION: *v = 3; break;
    case GL_MINOR_VERSION: *v = 3; break;
    case GL_NUM_EXTENSIONS: *v = B->features.samplerAnisotropy ? 2 : 0; break;
    case GL_MAX_TEXTURE_SIZE: case X_MAX_RENDERBUFFER_SIZE: *v = (GLint)B->limits.maxImageDimension2D; break;
    case X_MAX_VIEWPORT_DIMS: v[0] = (GLint)B->limits.maxViewportDimensions[0]; v[1] = (GLint)B->limits.maxViewportDimensions[1]; break;
    case GL_MAX_SAMPLES: *v = 1; break;
    case X_MAX_TEXTURE_IMAGE_UNITS: case X_MAX_COMBINED_TEXTURE_IMAGE_UNITS: *v = kUnits; break;
    case X_MAX_VERTEX_ATTRIBS: *v = kAttribs; break;
    case X_MAX_UNIFORM_BUFFER_BINDINGS: *v = kUniformPoints; break;
    case X_MAX_UNIFORM_BLOCK_SIZE: *v = (GLint)B->limits.maxUniformBufferRange; break;
    case X_UNIFORM_BUFFER_OFFSET_ALIGNMENT: *v = (GLint)B->limits.minUniformBufferOffsetAlignment; break;
    case X_MAX_DRAW_BUFFERS: case X_MAX_COLOR_ATTACHMENTS: *v = 1; break;
    case GL_UNPACK_ALIGNMENT: *v = s.unpackAlignment; break;
    case X_UNPACK_ROW_LENGTH: *v = s.unpackRowLength; break;
    case X_PACK_ALIGNMENT: *v = s.packAlignment; break;
    case X_CONTEXT_PROFILE_MASK: *v = 1; break;          // core profile
    default: *v = 0; break;                             // pixel buffers, sampler objects, program binaries: none
    }
}
void BRICK_GLAPI VK_glGetFloatv(GLenum p, GLfloat* v)
{
    if (!v) return;
    switch (p) {
    case GL_COLOR_CLEAR_VALUE: for (int i = 0; i < 4; ++i) v[i] = B->st.clearColor[i]; break;
    case GL_MAX_TEXTURE_MAX_ANISOTROPY: *v = B->features.samplerAnisotropy ? B->limits.maxSamplerAnisotropy : 1.0f; break;
    case X_LINE_WIDTH: *v = B->st.lineWidth; break;
    case X_DEPTH_CLEAR_VALUE: *v = 1.0f; break;
    case GL_VIEWPORT: for (int i = 0; i < 4; ++i) v[i] = (float)B->st.viewport[i]; break;
    default: { GLint iv[4] = {}; VK_glGetIntegerv(p, iv); *v = (float)iv[0]; break; }
    }
}

// ---- buffers ----
void BRICK_GLAPI VK_glGenBuffers(GLsizei n, GLuint* out) { for (GLsizei i = 0; i < n; ++i) { out[i] = NewName(); B->buffers[out[i]]; } }
void BRICK_GLAPI VK_glDeleteBuffers(GLsizei n, const GLuint* names)
{
    for (GLsizei i = 0; i < n; ++i) {
        auto it = B->buffers.find(names[i]);
        if (it == B->buffers.end()) continue;
        ReleaseBlock(it->second.block);
        B->buffers.erase(it);
        GLState& s = B->st;
        if (s.arrayBuffer == names[i]) s.arrayBuffer = 0;
        if (s.uniformBuffer == names[i]) s.uniformBuffer = 0;
        for (auto& p : s.uniformPoints) if (p == names[i]) p = 0;
        for (auto& v : B->vaos) { if (v.second.elements == names[i]) v.second.elements = 0; for (auto& a : v.second.attribs) if (a.buffer == names[i]) a.buffer = 0; }
    }
}
void BRICK_GLAPI VK_glBindBuffer(GLenum target, GLuint name)
{
    if (name && !B->buffers.count(name)) B->buffers[name];
    if (target == GL_ARRAY_BUFFER) B->st.arrayBuffer = name;
    else if (target == GL_ELEMENT_ARRAY_BUFFER) B->vaos[B->st.vao].elements = name;
    else if (target == GL_UNIFORM_BUFFER) B->st.uniformBuffer = name;
}
void BRICK_GLAPI VK_glBindBufferBase(GLenum target, GLuint index, GLuint name)
{
    if (target != GL_UNIFORM_BUFFER) return;
    if (name && !B->buffers.count(name)) B->buffers[name];
    if (index < (GLuint)kUniformPoints) B->st.uniformPoints[index] = name;
    B->st.uniformBuffer = name;
}
void BRICK_GLAPI VK_glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage)
{
    BufferObj* b = BoundBuffer(target);
    if (!b || size < 0) return;
    VkDeviceSize need = std::max<VkDeviceSize>((VkDeviceSize)size, 16);
    if (!b->block || b->block->size < need || InUse(b->block)) {   // the GPU may still read the old contents: fresh memory
        ReleaseBlock(b->block);
        b->block = NewBlock(need);
        g_stats.fresh++;
        if (!b->block) return;
    }
    b->size = (VkDeviceSize)size;
    b->written = data ? (VkDeviceSize)size : 0;
    // buffers filled piece by piece (made empty, or updated with glBufferSubData before) keep their RAM copy up to
    // date; buffers always replaced whole (ImGui, debug lines) don't need one
    (void)usage;
    if (data == nullptr) b->keepShadow = true;
    if (b->keepShadow) {
        b->shadow.assign((size_t)size, 0);
        if (data && size > 0) std::memcpy(b->shadow.data(), data, (size_t)size);
    } else {
        b->shadow.clear();
        b->shadow.shrink_to_fit();
    }
    if (data && size > 0) std::memcpy(b->block->mapped, data, (size_t)size);
}
void BRICK_GLAPI VK_glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data)
{
    BufferObj* b = BoundBuffer(target);
    if (!b || !b->block || !data || size <= 0 || offset < 0 || (VkDeviceSize)(offset + size) > b->block->size) return;
    if (b->shadow.size() < (size_t)b->size) {
        // first update of a static buffer: take its RAM copy now (one slow read), every later update is fast
        b->shadow.assign(b->block->mapped, b->block->mapped + b->size);
        b->keepShadow = true;
    }
    if ((size_t)(offset + size) > b->shadow.size()) b->shadow.resize((size_t)(offset + size), 0);
    std::memcpy(b->shadow.data() + offset, data, (size_t)size);
    b->written = std::max(b->written, (VkDeviceSize)(offset + size));
    if (InUse(b->block)) {
        // copy-on-write: draws already recorded keep the old version; the new one = old contents (from RAM) + this update
        BufferBlock* fresh = NewBlock(b->block->size);
        if (!fresh) return;
        size_t keep = std::min({ b->shadow.size(), (size_t)b->block->size, (size_t)b->written });
        std::memcpy(fresh->mapped, b->shadow.data(), keep);
        g_stats.cow++; g_stats.cowMB += (double)keep / 1048576.0;
        ReleaseBlock(b->block);
        b->block = fresh;
        return;
    }
    std::memcpy(b->block->mapped + offset, data, (size_t)size);
}

// ---- vertex arrays ----
void BRICK_GLAPI VK_glGenVertexArrays(GLsizei n, GLuint* out) { for (GLsizei i = 0; i < n; ++i) { out[i] = NewName(); B->vaos[out[i]]; } }
void BRICK_GLAPI VK_glDeleteVertexArrays(GLsizei n, const GLuint* names)
{
    for (GLsizei i = 0; i < n; ++i) { if (names[i] == 0) continue; B->vaos.erase(names[i]); if (B->st.vao == names[i]) B->st.vao = 0; }
}
void BRICK_GLAPI VK_glBindVertexArray(GLuint name) { B->st.vao = name; B->vaos[name]; }
void BRICK_GLAPI VK_glEnableVertexAttribArray(GLuint i) { if (i < (GLuint)kAttribs) B->vaos[B->st.vao].attribs[i].enabled = true; }
void BRICK_GLAPI VK_glDisableVertexAttribArray(GLuint i) { if (i < (GLuint)kAttribs) B->vaos[B->st.vao].attribs[i].enabled = false; }
void BRICK_GLAPI VK_glVertexAttribPointer(GLuint i, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void* p)
{
    if (i >= (GLuint)kAttribs) return;
    Attrib& a = B->vaos[B->st.vao].attribs[i];
    a.buffer = B->st.arrayBuffer;
    a.size = size; a.type = type; a.normalized = norm != 0; a.stride = stride; a.offset = (uintptr_t)p;
}
void BRICK_GLAPI VK_glGetVertexAttribiv(GLuint i, GLenum p, GLint* v)
{
    if (i >= (GLuint)kAttribs || !v) return;
    const Attrib& a = B->vaos[B->st.vao].attribs[i];
    switch (p) {
    case X_VERTEX_ATTRIB_ARRAY_ENABLED: *v = a.enabled; break;
    case X_VERTEX_ATTRIB_ARRAY_SIZE: *v = a.size; break;
    case X_VERTEX_ATTRIB_ARRAY_STRIDE: *v = a.stride; break;
    case X_VERTEX_ATTRIB_ARRAY_TYPE: *v = (GLint)a.type; break;
    case X_VERTEX_ATTRIB_ARRAY_NORMALIZED: *v = a.normalized; break;
    case X_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING: *v = (GLint)a.buffer; break;
    default: *v = 0; break;
    }
}
void BRICK_GLAPI VK_glGetVertexAttribPointerv(GLuint i, GLenum, void** p) { if (p) *p = i < (GLuint)kAttribs ? (void*)B->vaos[B->st.vao].attribs[i].offset : nullptr; }

// ---- drawing ----
void BRICK_GLAPI VK_glDrawArrays(GLenum mode, GLint first, GLsizei count) { Draw(mode, first, count, false, 0, 0, 0); }
void BRICK_GLAPI VK_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* idx) { Draw(mode, 0, count, true, type, (uintptr_t)idx, 0); }
void BRICK_GLAPI VK_glDrawElementsBaseVertex(GLenum mode, GLsizei count, GLenum type, const void* idx, GLint base) { Draw(mode, 0, count, true, type, (uintptr_t)idx, base); }

void BRICK_GLAPI VK_glClear(GLbitfield mask)
{
    TextureObj *color, *depth;
    Attachments(B->st.drawFbo, color, depth);
    bool doColor = (mask & GL_COLOR_BUFFER_BIT) && color;
    bool doDepth = (mask & GL_DEPTH_BUFFER_BIT) && depth && B->st.depthMask;   // OpenGL: no depth writes = no depth clear
    if (!doColor && !doDepth) return;
    Main();
    if (!BeginPass()) return;
    VkClearRect rect { { { 0, 0 }, { (uint32_t)B->passW, (uint32_t)B->passH } }, 0, 1 };
    if (B->st.scissorTest) {
        const int* sc = B->st.scissor;
        int x0 = std::clamp(sc[0], 0, B->passW), y0 = std::clamp(sc[1], 0, B->passH);
        int x1 = std::clamp(sc[0] + sc[2], 0, B->passW), y1 = std::clamp(sc[1] + sc[3], 0, B->passH);
        if (x1 <= x0 || y1 <= y0) return;
        rect.rect = { { x0, y0 }, { (uint32_t)(x1 - x0), (uint32_t)(y1 - y0) } };
    }
    VkClearAttachment att[2] = {};
    uint32_t n = 0;
    if (doColor) {
        att[n].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        att[n].colorAttachment = 0;
        std::memcpy(att[n].clearValue.color.float32, B->st.clearColor, 16);
        ++n;
    }
    if (doDepth) {
        att[n].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | (depth->stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
        att[n].clearValue.depthStencil = { 1.0f, 0 };
        ++n;
    }
    vkCmdClearAttachments(B->main, n, att, 1, &rect);
}

// ---- textures ----
void BRICK_GLAPI VK_glGenTextures(GLsizei n, GLuint* out) { for (GLsizei i = 0; i < n; ++i) { out[i] = NewName(); B->textures[out[i]] = std::make_unique<TextureObj>(); } }
void BRICK_GLAPI VK_glDeleteTextures(GLsizei n, const GLuint* names)
{
    for (GLsizei i = 0; i < n; ++i) {
        auto it = B->textures.find(names[i]);
        if (it == B->textures.end()) continue;
        if (B->passColor == it->second.get() || B->passDepth == it->second.get()) EndPass();
        DestroyImage(*it->second, true);
        B->textures.erase(it);
        for (auto& t : B->st.textures) if (t == names[i]) t = 0;
    }
}
void BRICK_GLAPI VK_glActiveTexture(GLenum unit) { B->st.unit = std::clamp((int)(unit - GL_TEXTURE0), 0, kUnits - 1); }
void BRICK_GLAPI VK_glBindTexture(GLenum, GLuint name)
{
    if (name && !B->textures.count(name)) B->textures[name] = std::make_unique<TextureObj>();
    B->st.textures[B->st.unit] = name;
}
void BRICK_GLAPI VK_glTexImage2D(GLenum, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint, GLenum format, GLenum type, const void* pixels)
{
    TextureObj* t = BoundTexture();
    if (!t || w <= 0 || h <= 0) return;
    if (level != 0) { WarnOnce("uploading mipmap levels by hand isn't supported (use glGenerateMipmap)"); return; }
    if (B->passColor == t || B->passDepth == t) EndPass();
    if (!t->image || t->width != w || t->height != h || t->internalFormat != (GLenum)ifmt)
        if (!CreateImage(*t, (GLenum)ifmt, w, h, 1)) return;
    if (pixels && !t->depth) UploadPixels(*t, 0, 0, 0, w, h, ConvertPixels(pixels, w, h, format, type, t->format));
}
void BRICK_GLAPI VK_glTexSubImage2D(GLenum, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, const void* pixels)
{
    TextureObj* t = BoundTexture();
    if (!t || !t->image || !pixels || w <= 0 || h <= 0 || t->depth || (uint32_t)level >= t->levels) return;
    UploadPixels(*t, (uint32_t)level, x, y, w, h, ConvertPixels(pixels, w, h, format, type, t->format));
}
void BRICK_GLAPI VK_glTexStorage2D(GLenum, GLsizei levels, GLenum fmt, GLsizei w, GLsizei h)
{
    if (TextureObj* t = BoundTexture()) CreateImage(*t, fmt, w, h, (uint32_t)std::max(1, (int)levels));
}
void TexParam(GLenum p, float v)
{
    TextureObj* t = BoundTexture();
    if (!t) return;
    switch (p) {
    case GL_TEXTURE_MIN_FILTER: t->minFilter = (GLenum)v; break;
    case GL_TEXTURE_MAG_FILTER: t->magFilter = (GLenum)v; break;
    case GL_TEXTURE_WRAP_S: t->wrapS = (GLenum)v; break;
    case GL_TEXTURE_WRAP_T: t->wrapT = (GLenum)v; break;
    case GL_TEXTURE_MAX_ANISOTROPY: t->anisotropy = v; break;
    case X_TEXTURE_COMPARE_MODE: t->compareMode = (GLenum)v; break;
    case X_TEXTURE_COMPARE_FUNC: t->compareFunc = (GLenum)v; break;
    case X_TEXTURE_MIN_LOD: t->minLod = v; break;
    case X_TEXTURE_MAX_LOD: t->maxLod = v; break;
    default: break;
    }
}
void BRICK_GLAPI VK_glTexParameteri(GLenum, GLenum p, GLint v) { TexParam(p, (float)v); }
void BRICK_GLAPI VK_glTexParameterf(GLenum, GLenum p, GLfloat v) { TexParam(p, v); }
void BRICK_GLAPI VK_glTexParameterfv(GLenum, GLenum p, const GLfloat* v)
{
    TextureObj* t = BoundTexture();
    if (!t || !v) return;
    if (p == GL_TEXTURE_BORDER_COLOR) std::memcpy(t->border, v, 16);
    else TexParam(p, v[0]);
}
void BRICK_GLAPI VK_glGetTexParameteriv(GLenum, GLenum p, GLint* v)
{
    TextureObj* t = BoundTexture();
    if (!v) return;
    *v = 0;
    if (!t) return;
    switch (p) {
    case GL_TEXTURE_MIN_FILTER: *v = (GLint)t->minFilter; break;
    case GL_TEXTURE_MAG_FILTER: *v = (GLint)t->magFilter; break;
    case GL_TEXTURE_WRAP_S: *v = (GLint)t->wrapS; break;
    case GL_TEXTURE_WRAP_T: *v = (GLint)t->wrapT; break;
    default: break;
    }
}
void BRICK_GLAPI VK_glGetTexLevelParameteriv(GLenum, GLint level, GLenum p, GLint* v)
{
    TextureObj* t = BoundTexture();
    if (!v) return;
    *v = 0;
    if (!t) return;
    switch (p) {
    case X_TEXTURE_WIDTH: *v = std::max(1, t->width >> level); break;
    case X_TEXTURE_HEIGHT: *v = std::max(1, t->height >> level); break;
    case X_TEXTURE_INTERNAL_FORMAT: *v = (GLint)t->internalFormat; break;
    default: break;                                    // GL_TEXTURE_COMPRESSED: 0 (stored uncompressed)
    }
}
void BRICK_GLAPI VK_glGenerateMipmap(GLenum) { if (TextureObj* t = BoundTexture()) GenerateMips(*t); }

// ---- framebuffers + renderbuffers ----
void BRICK_GLAPI VK_glGenFramebuffers(GLsizei n, GLuint* out) { for (GLsizei i = 0; i < n; ++i) { out[i] = NewName(); B->framebuffers[out[i]]; } }
void BRICK_GLAPI VK_glDeleteFramebuffers(GLsizei n, const GLuint* names)
{
    for (GLsizei i = 0; i < n; ++i) {
        auto it = B->framebuffers.find(names[i]);
        if (it == B->framebuffers.end()) continue;
        if (B->passActive && B->passFbo == names[i]) EndPass();
        if (it->second.fb) { VkFramebuffer f = it->second.fb; VkDevice d = B->device; Later([d, f]() { vkDestroyFramebuffer(d, f, nullptr); }); }
        B->framebuffers.erase(it);
        if (B->st.drawFbo == names[i]) B->st.drawFbo = 0;
        if (B->st.readFbo == names[i]) B->st.readFbo = 0;
    }
}
void BRICK_GLAPI VK_glBindFramebuffer(GLenum target, GLuint name)
{
    if (name && !B->framebuffers.count(name)) B->framebuffers[name];
    if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER) B->st.drawFbo = name;
    if (target == GL_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER) B->st.readFbo = name;
}
FramebufferObj* TargetFbo(GLenum target)
{
    GLuint name = target == GL_READ_FRAMEBUFFER ? B->st.readFbo : B->st.drawFbo;
    return name ? Fbo(name) : nullptr;
}
void Attach(GLenum target, GLenum attachment, GLuint name, bool renderbuffer)
{
    FramebufferObj* f = TargetFbo(target);
    if (!f) return;
    if (B->passActive) EndPass();
    Attachment a { name, renderbuffer };
    if (attachment == X_COLOR_ATTACHMENT0) f->color = a;
    else if (attachment == GL_DEPTH_ATTACHMENT || attachment == GL_DEPTH_STENCIL_ATTACHMENT || attachment == X_STENCIL_ATTACHMENT) f->depth = a;
    else WarnOnce("only one colour attachment is supported");
}
void BRICK_GLAPI VK_glFramebufferTexture2D(GLenum target, GLenum att, GLenum, GLuint tex, GLint) { Attach(target, att, tex, false); }
void BRICK_GLAPI VK_glFramebufferRenderbuffer(GLenum target, GLenum att, GLenum, GLuint rb) { Attach(target, att, rb, true); }
GLenum BRICK_GLAPI VK_glCheckFramebufferStatus(GLenum target)
{
    GLuint name = target == GL_READ_FRAMEBUFFER ? B->st.readFbo : B->st.drawFbo;
    if (name == 0) return GL_FRAMEBUFFER_COMPLETE;
    FramebufferObj* f = Fbo(name);
    if (!f) return X_FRAMEBUFFER_UNDEFINED;
    return (FindTexture(f->color) || FindTexture(f->depth)) ? GL_FRAMEBUFFER_COMPLETE : X_FRAMEBUFFER_INCOMPLETE_ATTACHMENT;
}
void BRICK_GLAPI VK_glDrawBuffer(GLenum buf)
{
    if (FramebufferObj* f = B->st.drawFbo ? Fbo(B->st.drawFbo) : nullptr) { if (B->passActive) EndPass(); f->drawBuffer = buf; }
}
void BRICK_GLAPI VK_glReadBuffer(GLenum buf) { if (FramebufferObj* f = B->st.readFbo ? Fbo(B->st.readFbo) : nullptr) f->readBuffer = buf; }
void BRICK_GLAPI VK_glGenRenderbuffers(GLsizei n, GLuint* out) { for (GLsizei i = 0; i < n; ++i) { out[i] = NewName(); B->renderbuffers[out[i]] = std::make_unique<TextureObj>(); } }
void BRICK_GLAPI VK_glDeleteRenderbuffers(GLsizei n, const GLuint* names)
{
    for (GLsizei i = 0; i < n; ++i) {
        auto it = B->renderbuffers.find(names[i]);
        if (it == B->renderbuffers.end()) continue;
        if (B->passColor == it->second.get() || B->passDepth == it->second.get()) EndPass();
        DestroyImage(*it->second, true);
        B->renderbuffers.erase(it);
        if (B->st.renderbuffer == names[i]) B->st.renderbuffer = 0;
    }
}
void BRICK_GLAPI VK_glBindRenderbuffer(GLenum, GLuint name)
{
    if (name && !B->renderbuffers.count(name)) B->renderbuffers[name] = std::make_unique<TextureObj>();
    B->st.renderbuffer = name;
}
void BRICK_GLAPI VK_glRenderbufferStorage(GLenum, GLenum fmt, GLsizei w, GLsizei h)
{
    auto it = B->renderbuffers.find(B->st.renderbuffer);
    if (it == B->renderbuffers.end()) return;
    if (B->passColor == it->second.get() || B->passDepth == it->second.get()) EndPass();
    CreateImage(*it->second, fmt, w, h, 1);
}

TextureObj* ReadSource(bool depth)
{
    TextureObj *color, *dep;
    if (B->st.readFbo == 0) { color = &B->defaultColor; dep = &B->defaultDepth; }
    else {
        FramebufferObj* f = Fbo(B->st.readFbo);
        color = f && f->readBuffer != GL_NONE ? FindTexture(f->color) : nullptr;
        dep = f ? FindTexture(f->depth) : nullptr;
    }
    return depth ? dep : color;
}

void BRICK_GLAPI VK_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* out)
{
    if (!out || w <= 0 || h <= 0) return;
    if (format == GL_DEPTH_COMPONENT) { WarnOnce("reading depth back isn't supported"); return; }
    TextureObj* src = ReadSource(false);
    if (!src || !src->image) return;
    x = std::clamp(x, 0, src->width); y = std::clamp(y, 0, src->height);
    w = std::min(w, src->width - x); h = std::min(h, src->height - y);
    if (w <= 0 || h <= 0) return;
    VkCommandBuffer cb = Main();
    EndPass();
    uint32_t texel = TexelSize(src->format);
    BufferBlock* staging = NewBlock((VkDeviceSize)w * (VkDeviceSize)h * texel, true);
    if (!staging) return;
    Transition(cb, *src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    src->lastUse = B->frame;
    VkBufferImageCopy region {};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageOffset = { x, y, 0 };
    region.imageExtent = { (uint32_t)w, (uint32_t)h, 1 };
    vkCmdCopyImageToBuffer(cb, src->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging->buffer, 1, &region);
    VkBufferMemoryBarrier bb { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER };
    bb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    bb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    bb.srcQueueFamilyIndex = bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bb.buffer = staging->buffer;
    bb.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &bb, 0, nullptr);
    FlushAndWait();
    // tightly packed image rows -> the caller's layout (GL_PACK_ALIGNMENT)
    int outCh = Channels(format), outTs = TypeSize(type);
    size_t align = (size_t)std::max(1, B->st.packAlignment);
    size_t outRow = ((size_t)w * (size_t)(outCh * outTs) + align - 1) / align * align;
    for (int row = 0; row < h; ++row) {
        const uint8_t* s = staging->mapped + (size_t)row * (size_t)w * texel;
        uint8_t* d = (uint8_t*)out + (size_t)row * outRow;
        if (src->format == VK_FORMAT_R8G8B8A8_UNORM && format == GL_RGBA && type == GL_UNSIGNED_BYTE) { std::memcpy(d, s, (size_t)w * 4); continue; }
        for (int px = 0; px < w; ++px) {
            float c[4] = { 0, 0, 0, 1 };
            const uint8_t* sp = s + (size_t)px * texel;
            if (src->format == VK_FORMAT_R16G16B16A16_SFLOAT) for (int k = 0; k < 4; ++k) c[k] = ReadComponent(sp + 2 * k, GL_HALF_FLOAT);
            else if (src->format == VK_FORMAT_R32G32B32A32_SFLOAT) std::memcpy(c, sp, 16);
            else for (int k = 0; k < 4; ++k) c[k] = sp[k] / 255.0f;
            if (format == X_BGRA) std::swap(c[0], c[2]);
            for (int k = 0; k < outCh; ++k) {
                uint8_t* dp = d + (size_t)px * (size_t)(outCh * outTs) + (size_t)k * (size_t)outTs;
                if (type == GL_FLOAT) std::memcpy(dp, &c[k], 4);
                else *dp = (uint8_t)std::lround(std::clamp(c[k], 0.0f, 1.0f) * 255.0f);
            }
        }
    }
    FreeBlockNow(staging);
}

void BRICK_GLAPI VK_glBlitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, GLbitfield mask, GLenum filter)
{
    VkCommandBuffer cb = Main();
    EndPass();
    TextureObj *dColor, *dDepth;
    Attachments(B->st.drawFbo, dColor, dDepth);
    for (int pass = 0; pass < 2; ++pass) {
        bool depth = pass == 1;
        if (!(mask & (depth ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT))) continue;
        TextureObj* src = ReadSource(depth);
        TextureObj* dst = depth ? dDepth : dColor;
        if (!src || !dst || !src->image || !dst->image || src == dst) continue;
        Transition(cb, *src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        Transition(cb, *dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        src->lastUse = dst->lastUse = B->frame;
        VkImageAspectFlags aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        VkImageBlit b {};
        b.srcSubresource = { aspect, 0, 0, 1 };
        b.srcOffsets[0] = { sx0, sy0, 0 }; b.srcOffsets[1] = { sx1, sy1, 1 };
        b.dstSubresource = { aspect, 0, 0, 1 };
        b.dstOffsets[0] = { dx0, dy0, 0 }; b.dstOffsets[1] = { dx1, dy1, 1 };
        vkCmdBlitImage(cb, src->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b,
                       depth || filter == GL_NEAREST ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
    }
}

// ---- shaders + programs ----
GLuint BRICK_GLAPI VK_glCreateShader(GLenum type) { GLuint n = NewName(); B->shaders[n].type = type; return n; }
void BRICK_GLAPI VK_glDeleteShader(GLuint s) { B->shaders.erase(s); }
void BRICK_GLAPI VK_glShaderSource(GLuint s, GLsizei n, const GLchar* const* str, const GLint* len)
{
    auto it = B->shaders.find(s);
    if (it == B->shaders.end()) return;
    std::string src;
    for (GLsizei i = 0; i < n; ++i) {
        if (!str[i]) continue;
        if (len && len[i] >= 0) src.append(str[i], (size_t)len[i]); else src += str[i];
    }
    it->second.source = src;
}
void BRICK_GLAPI VK_glCompileShader(GLuint s)
{
    auto it = B->shaders.find(s);
    if (it == B->shaders.end()) return;
    it->second.log.clear();
    it->second.compiled = VkGL::CheckStage(it->second.type == GL_VERTEX_SHADER, it->second.source, it->second.log);
}
void BRICK_GLAPI VK_glGetShaderiv(GLuint s, GLenum p, GLint* v)
{
    auto it = B->shaders.find(s);
    if (!v) return;
    *v = 0;
    if (it == B->shaders.end()) return;
    if (p == GL_COMPILE_STATUS) *v = it->second.compiled;
    else if (p == GL_INFO_LOG_LENGTH) *v = it->second.log.empty() ? 0 : (GLint)it->second.log.size() + 1;
    else if (p == X_SHADER_TYPE) *v = (GLint)it->second.type;
}
void CopyLog(const std::string& log, GLsizei max, GLsizei* len, GLchar* out)
{
    if (!out || max <= 0) { if (len) *len = 0; return; }
    size_t n = std::min(log.size(), (size_t)max - 1);
    std::memcpy(out, log.data(), n);
    out[n] = 0;
    if (len) *len = (GLsizei)n;
}
void BRICK_GLAPI VK_glGetShaderInfoLog(GLuint s, GLsizei max, GLsizei* len, GLchar* log)
{
    auto it = B->shaders.find(s);
    CopyLog(it == B->shaders.end() ? "" : it->second.log, max, len, log);
}
GLuint BRICK_GLAPI VK_glCreateProgram() { GLuint n = NewName(); B->programs[n] = std::make_unique<ProgramObj>(); return n; }
void BRICK_GLAPI VK_glDeleteProgram(GLuint p)
{
    auto it = B->programs.find(p);
    if (it == B->programs.end()) return;
    DestroyProgramObjects(*it->second, true);
    B->programs.erase(it);
    if (B->st.program == p) B->st.program = 0;
}
GLboolean BRICK_GLAPI VK_glIsProgram(GLuint p) { return B->programs.count(p) ? GL_TRUE : GL_FALSE; }
void BRICK_GLAPI VK_glAttachShader(GLuint p, GLuint s)
{
    auto it = B->programs.find(p);
    auto sh = B->shaders.find(s);
    if (it == B->programs.end() || sh == B->shaders.end()) return;
    if (sh->second.type == GL_VERTEX_SHADER) it->second->vs = s; else it->second->fs = s;
}
void BRICK_GLAPI VK_glDetachShader(GLuint p, GLuint s)
{
    auto it = B->programs.find(p);
    if (it == B->programs.end()) return;
    if (it->second->vs == s) it->second->vs = 0;
    if (it->second->fs == s) it->second->fs = 0;
}
void BRICK_GLAPI VK_glLinkProgram(GLuint p) { auto it = B->programs.find(p); if (it != B->programs.end()) Link(*it->second); }
void BRICK_GLAPI VK_glUseProgram(GLuint p) { B->st.program = p; }
void BRICK_GLAPI VK_glGetProgramiv(GLuint p, GLenum n, GLint* v)
{
    auto it = B->programs.find(p);
    if (!v) return;
    *v = 0;
    if (it == B->programs.end()) return;
    const ProgramObj& pr = *it->second;
    switch (n) {
    case GL_LINK_STATUS: *v = pr.linked; break;
    case GL_INFO_LOG_LENGTH: *v = pr.log.empty() ? 0 : (GLint)pr.log.size() + 1; break;
    case GL_ACTIVE_UNIFORMS: *v = (GLint)pr.info.uniforms.size(); break;
    case X_ACTIVE_UNIFORM_MAX_LENGTH: for (auto& u : pr.info.uniforms) *v = std::max(*v, (GLint)u.name.size() + 1); break;
    case X_ACTIVE_ATTRIBUTES: *v = (GLint)pr.info.inputs.size(); break;
    case X_ACTIVE_UNIFORM_BLOCKS: *v = (GLint)pr.info.blocks.size(); break;
    case X_ATTACHED_SHADERS: *v = (pr.vs ? 1 : 0) + (pr.fs ? 1 : 0); break;
    default: break;                                    // program binaries: not available
    }
}
void BRICK_GLAPI VK_glGetProgramInfoLog(GLuint p, GLsizei max, GLsizei* len, GLchar* log)
{
    auto it = B->programs.find(p);
    CopyLog(it == B->programs.end() ? "" : it->second->log, max, len, log);
}
void BRICK_GLAPI VK_glGetActiveUniform(GLuint p, GLuint i, GLsizei max, GLsizei* len, GLint* size, GLenum* type, GLchar* name)
{
    auto it = B->programs.find(p);
    if (it == B->programs.end() || i >= it->second->info.uniforms.size()) { if (len) *len = 0; return; }
    const auto& u = it->second->info.uniforms[i];
    CopyLog(u.name, max, len, name);
    if (size) *size = u.arraySize;
    if (type) *type = u.glType;
}
GLint BRICK_GLAPI VK_glGetUniformLocation(GLuint p, const GLchar* name)
{
    auto it = B->programs.find(p);
    if (it == B->programs.end() || !name) return -1;
    const ProgramObj& pr = *it->second;
    std::string n = name;
    int element = 0;
    size_t br = n.rfind('[');
    if (!n.empty() && n.back() == ']' && br != std::string::npos) {   // "lights[3]" -> element 3 of "lights[0]"
        element = std::atoi(n.c_str() + br + 1);
        n = n.substr(0, br);
    }
    for (size_t li = 0; li < pr.locations.size(); ++li) {
        const Location& L = pr.locations[li];
        if (L.element != 0) continue;
        const auto& u = pr.info.uniforms[(size_t)L.uniform];
        std::string base = u.name;
        if (u.arraySize > 1 || (base.size() > 3 && base.compare(base.size() - 3, 3, "[0]") == 0)) base = base.substr(0, base.size() - 3);
        if (base == n || u.name == name) return element < u.arraySize ? (GLint)(li + (size_t)element) : -1;
    }
    return -1;
}
GLint BRICK_GLAPI VK_glGetAttribLocation(GLuint p, const GLchar* name)
{
    auto it = B->programs.find(p);
    if (it == B->programs.end() || !name) return -1;
    for (const auto& in : it->second->info.inputs) if (in.name == name) return (GLint)in.location;
    return -1;
}
void BRICK_GLAPI VK_glGetUniformfv(GLuint p, GLint loc, GLfloat* v)
{
    auto it = B->programs.find(p);
    if (it == B->programs.end() || !v || loc < 0 || (size_t)loc >= it->second->locations.size()) return;
    const ProgramObj& pr = *it->second;
    const Location& L = pr.locations[(size_t)loc];
    const auto& u = pr.info.uniforms[(size_t)L.uniform];
    if (u.isSampler) { v[0] = (float)pr.units[(size_t)L.uniform][(size_t)L.element]; return; }
    uint32_t n = std::min<uint32_t>(ComponentsOf(u.glType), 4);
    for (uint32_t k = 0; k < n && L.offset + k * 4 + 4 <= pr.data.size(); ++k) {
        if (IsIntType(u.glType)) { int iv; std::memcpy(&iv, pr.data.data() + L.offset + k * 4, 4); v[k] = (float)iv; }
        else std::memcpy(&v[k], pr.data.data() + L.offset + k * 4, 4);
    }
}
void BRICK_GLAPI VK_glUniform1i(GLint l, GLint v) { if (ProgramObj* p = CurrentProgram()) WriteUniform(*p, l, nullptr, &v, 1, 1); }
void BRICK_GLAPI VK_glUniform1f(GLint l, GLfloat v) { if (ProgramObj* p = CurrentProgram()) WriteUniform(*p, l, &v, nullptr, 1, 1); }
void BRICK_GLAPI VK_glUniform2f(GLint l, GLfloat x, GLfloat y) { float v[2] = { x, y }; if (ProgramObj* p = CurrentProgram()) WriteUniform(*p, l, v, nullptr, 2, 1); }
void BRICK_GLAPI VK_glUniform3f(GLint l, GLfloat x, GLfloat y, GLfloat z) { float v[3] = { x, y, z }; if (ProgramObj* p = CurrentProgram()) WriteUniform(*p, l, v, nullptr, 3, 1); }
void BRICK_GLAPI VK_glUniform4f(GLint l, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { float v[4] = { x, y, z, w }; if (ProgramObj* p = CurrentProgram()) WriteUniform(*p, l, v, nullptr, 4, 1); }
void BRICK_GLAPI VK_glUniformMatrix4fv(GLint l, GLsizei n, GLboolean transpose, const GLfloat* v)
{
    ProgramObj* p = CurrentProgram();
    if (!p || !v) return;
    if (!transpose) { WriteUniform(*p, l, v, nullptr, 16, n); return; }
    std::vector<float> t((size_t)n * 16);
    for (GLsizei m = 0; m < n; ++m)
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) t[(size_t)m * 16 + (size_t)(c * 4 + r)] = v[(size_t)m * 16 + (size_t)(r * 4 + c)];
    WriteUniform(*p, l, t.data(), nullptr, 16, n);
}
GLuint BRICK_GLAPI VK_glGetUniformBlockIndex(GLuint p, const GLchar* name)
{
    auto it = B->programs.find(p);
    if (it == B->programs.end() || !name) return GL_INVALID_INDEX;
    const auto& blocks = it->second->info.blocks;
    for (size_t i = 0; i < blocks.size(); ++i) if (blocks[i].name == name) return (GLuint)i;
    return GL_INVALID_INDEX;
}
void BRICK_GLAPI VK_glUniformBlockBinding(GLuint p, GLuint block, GLuint point)
{
    auto it = B->programs.find(p);
    if (it == B->programs.end() || block >= it->second->blockPoints.size()) return;
    it->second->blockPoints[block] = point;
    it->second->setFrame = 0;
}
void BRICK_GLAPI VK_glGetUniformIndices(GLuint p, GLsizei count, const GLchar* const* names, GLuint* indices)
{
    auto it = B->programs.find(p);
    for (GLsizei i = 0; i < count; ++i) {
        indices[i] = GL_INVALID_INDEX;
        if (it == B->programs.end() || !names[i]) continue;
        const auto& us = it->second->info.uniforms;
        for (size_t u = 0; u < us.size(); ++u)
            if (us[u].name == names[i] || (us[u].name.size() > 3 && us[u].name.substr(0, us[u].name.size() - 3) == names[i] && us[u].name.compare(us[u].name.size() - 3, 3, "[0]") == 0))
                { indices[i] = (GLuint)u; break; }
    }
}
void BRICK_GLAPI VK_glGetActiveUniformsiv(GLuint p, GLsizei count, const GLuint* indices, GLenum pname, GLint* params)
{
    auto it = B->programs.find(p);
    for (GLsizei i = 0; i < count; ++i) {
        params[i] = -1;
        if (it == B->programs.end() || indices[i] >= it->second->info.uniforms.size()) continue;
        const auto& u = it->second->info.uniforms[indices[i]];
        switch (pname) {
        case GL_UNIFORM_OFFSET: params[i] = u.isSampler ? -1 : (u.block >= 0 ? (GLint)u.offset : -1); break;
        case X_UNIFORM_TYPE: params[i] = (GLint)u.glType; break;
        case X_UNIFORM_SIZE: params[i] = u.arraySize; break;
        case X_UNIFORM_NAME_LENGTH: params[i] = (GLint)u.name.size() + 1; break;
        case X_UNIFORM_BLOCK_INDEX: params[i] = u.block; break;
        case X_UNIFORM_ARRAY_STRIDE: params[i] = u.block >= 0 ? (GLint)u.arrayStride : -1; break;
        case X_UNIFORM_MATRIX_STRIDE: params[i] = u.block >= 0 ? (GLint)u.matrixStride : -1; break;
        case X_UNIFORM_IS_ROW_MAJOR: params[i] = 0; break;
        default: break;
        }
    }
}

// ---- things ImGui's OpenGL backend calls that the engine doesn't ----
// Sampler objects only override a texture's own filtering. ImGui binds a plain linear one for the editor UI every
// frame; textures here keep their own filter / wrap settings, which looks the same - so ignored without a warning.
void BRICK_GLAPI VK_glBindSampler(GLuint, GLuint) {}
void BRICK_GLAPI VK_glGenSamplers(GLsizei n, GLuint* out) { for (GLsizei i = 0; i < n; ++i) out[i] = NewName(); }
void BRICK_GLAPI VK_glDeleteSamplers(GLsizei, const GLuint*) {}
void BRICK_GLAPI VK_glSamplerParameteri(GLuint, GLenum, GLint) {}
void BRICK_GLAPI VK_glClipControl(GLenum, GLenum) {}
void BRICK_GLAPI VK_glFlush() {}
void BRICK_GLAPI VK_glFinish() {}

// ---- name -> function ----
std::unordered_map<std::string, void*>& Table()
{
    static std::unordered_map<std::string, void*> t;
    if (!t.empty()) return t;
#define BE_VKGL_ENTRY(ret, name, args) t[#name] = (void*)(PFN_brick_##name)&VK_##name;
    BRICK_GL_FUNCTIONS(BE_VKGL_ENTRY)
#undef BE_VKGL_ENTRY
    t["glTexStorage2D"] = (void*)&VK_glTexStorage2D;
    // ImGui's backend
    t["glScissor"] = (void*)&VK_glScissor;
    t["glIsEnabled"] = (void*)&VK_glIsEnabled;
    t["glBlendFuncSeparate"] = (void*)&VK_glBlendFuncSeparate;
    t["glBlendEquation"] = (void*)&VK_glBlendEquation;
    t["glBlendEquationSeparate"] = (void*)&VK_glBlendEquationSeparate;
    t["glDisableVertexAttribArray"] = (void*)&VK_glDisableVertexAttribArray;
    t["glDrawElementsBaseVertex"] = (void*)&VK_glDrawElementsBaseVertex;
    t["glGetAttribLocation"] = (void*)&VK_glGetAttribLocation;
    t["glDetachShader"] = (void*)&VK_glDetachShader;
    t["glIsProgram"] = (void*)&VK_glIsProgram;
    t["glGetTexParameteriv"] = (void*)&VK_glGetTexParameteriv;
    t["glGetVertexAttribiv"] = (void*)&VK_glGetVertexAttribiv;
    t["glGetVertexAttribPointerv"] = (void*)&VK_glGetVertexAttribPointerv;
    t["glBindSampler"] = (void*)&VK_glBindSampler;
    t["glGenSamplers"] = (void*)&VK_glGenSamplers;
    t["glDeleteSamplers"] = (void*)&VK_glDeleteSamplers;
    t["glSamplerParameteri"] = (void*)&VK_glSamplerParameteri;
    t["glClipControl"] = (void*)&VK_glClipControl;
    t["glFlush"] = (void*)&VK_glFlush;
    t["glFinish"] = (void*)&VK_glFinish;
    return t;
}

void DestroyAll();
} // namespace

// ================================================================================ public
bool Active() { return B != nullptr; }

// ---- VR (XR/XR.cpp): the handles the headset session needs, and copying a picture into a headset image ----
bool XRHandles(void*& instance, void*& gpu, void*& device, uint32_t& queueFamily)
{
    if (!B || !B->dev) return false;
    instance = (void*)B->dev->Instance();
    gpu = (void*)B->gpu;
    device = (void*)B->device;
    queueFamily = B->dev->GraphicsQueueFamily();
    return true;
}

bool CopyToImage(unsigned int texture, uint64_t dstImage, int width, int height, bool raw)
{
    if (!B || !dstImage) return false;
    auto it = B->textures.find(texture);
    if (it == B->textures.end() || !it->second || !it->second->image) return false;
    TextureObj& src = *it->second;
    VkImage dst = (VkImage)(uintptr_t)dstImage;
    int w = std::min(width, src.width), h = std::min(height, src.height);
    EndPass();
    VkCommandBuffer cb = Main();
    Transition(cb, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    src.lastUse = B->frame;
    Barrier(cb, dst, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    // the engine's pictures start at the bottom row (OpenGL); headset images at the top (Vulkan): flip
    if (raw) {          // same bytes (an RGBA8 picture into an sRGB RGBA8 image): row by row, no colour conversion
        std::vector<VkImageCopy> rows((size_t)h);
        for (int y = 0; y < h; ++y) {
            VkImageCopy& c = rows[(size_t)y];
            c.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            c.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            c.srcOffset = { 0, h - 1 - y, 0 };
            c.dstOffset = { 0, y, 0 };
            c.extent = { (uint32_t)w, 1, 1 };
        }
        vkCmdCopyImage(cb, src.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       (uint32_t)rows.size(), rows.data());
    } else {            // another format: a blit converts it
        VkImageBlit b {};
        b.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        b.srcOffsets[0] = { 0, h, 0 }; b.srcOffsets[1] = { w, 0, 1 };
        b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        b.dstOffsets[0] = { 0, 0, 0 }; b.dstOffsets[1] = { w, h, 1 };
        vkCmdBlitImage(cb, src.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_NEAREST);
    }
    // OpenXR wants the image back as a colour attachment when it's released
    Barrier(cb, dst, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    FlushAndWait();     // the runtime reads it as soon as it's released
    return true;
}

void* GetProc(const char* name)
{
    if (!B || !name) return nullptr;
    auto& t = Table();
    auto it = t.find(name);
    return it == t.end() ? nullptr : it->second;
}

bool Init(VulkanDevice& device, std::string* problem)
{
    const char* statsEnv = std::getenv("BRICK_VK_STATS");
    g_stats.on = statsEnv && *statsEnv && *statsEnv != '0';
    std::string why;
    if (!VkGL::GlslangReady(why)) {
        if (problem) *problem = why;
        Log::Error("Vulkan renderer: %s", why.c_str());
        return false;
    }
    B = new Backend();
    B->dev = &device;
    B->device = device.Device();
    B->gpu = device.PhysicalDevice();
    B->queue = device.GraphicsQueue();
    B->presentQueue = device.PresentQueue();
    B->features = device.EnabledFeatures();
    B->limits = device.Properties().limits;
    B->vsync = device.VSync();
    vkGetPhysicalDeviceMemoryProperties(B->gpu, &B->memory);
    B->rendererString = device.Info().deviceName;
    B->versionString = "3.3.0 Brick Engine on " + device.Info().api + " (" + device.Info().driver + ")";

    // depth formats this GPU can draw into AND read in shaders
    auto usable = [](VkFormat f) {
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(B->gpu, f, &fp);
        VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        return (fp.optimalTilingFeatures & need) == need;
    };
    B->depthFormat = usable(VK_FORMAT_X8_D24_UNORM_PACK32) ? VK_FORMAT_X8_D24_UNORM_PACK32 : VK_FORMAT_D32_SFLOAT;
    B->depthStencilFormat = usable(VK_FORMAT_D24_UNORM_S8_UINT) ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT;

    for (Slot& s : B->slots) {
        VkCommandPoolCreateInfo pi { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
        pi.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pi.queueFamilyIndex = device.GraphicsQueueFamily();
        vkCreateCommandPool(B->device, &pi, nullptr, &s.pool);
        VkFenceCreateInfo fi { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        vkCreateFence(B->device, &fi, nullptr, &s.fence);
    }
    VkFenceCreateInfo fi { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    vkCreateFence(B->device, &fi, nullptr, &B->flushFence);
    B->slots[0].frame = B->frame;

    B->zeroVertices = NewBlock(256);
    for (int i = 0; i < 16; ++i) { float v[4] = { 0, 0, 0, 1 }; std::memcpy(B->zeroVertices->mapped + i * 16, v, 16); }
    B->zeroUniforms = NewBlock(std::min<VkDeviceSize>(65536, B->limits.maxUniformBufferRange));
    std::memset(B->zeroUniforms->mapped, 0, (size_t)B->zeroUniforms->size);
    CreateImage(B->blackTexture, GL_RGBA8, 1, 1, 1);
    B->blackTexture.minFilter = GL_NEAREST;
    B->blackTexture.magFilter = GL_NEAREST;
    UploadPixels(B->blackTexture, 0, 0, 0, 1, 1, { 0, 0, 0, 255 });   // what OpenGL shows for "no texture"

    B->vaos[0];
    B->mainSwapchain.window = device.MainWindow();
    B->mainSwapchain.surface = device.Surface();
    B->mainSwapchain.vsync = B->vsync;
    ResizeDefaultFramebuffer();
    int w = B->defaultColor.width, h = B->defaultColor.height;
    VK_glViewport(0, 0, w, h);
    VK_glScissor(0, 0, w, h);
    Log::Info("Vulkan renderer ready: %s on %s", device.Info().api.c_str(), device.Info().deviceName.c_str());
    return true;
}

bool BeginFrame()
{
    if (!B) return false;
    ResizeDefaultFramebuffer();
    return true;
}

void SwapBuffers()
{
    if (!B) return;
    std::vector<VkSemaphore> wait, signal;
    std::vector<Present> presents;
    RecordPresent(B->mainSwapchain, B->defaultColor, wait, presents);
    for (auto& pp : B->pendingPresents) {
        auto tex = B->textures.find(pp.second);
        if (tex == B->textures.end() || !tex->second->image) continue;
        Swapchain* sc = nullptr;
        for (auto& s : B->popupSwapchains) if (s->window == pp.first) sc = s.get();
        if (!sc) {
            auto fresh = std::make_unique<Swapchain>();
            fresh->window = pp.first;
            fresh->ownsSurface = true;
            fresh->vsync = false;                         // never make the editor wait for a popup window
            if (glfwCreateWindowSurface(B->dev->Instance(), pp.first, nullptr, &fresh->surface) != VK_SUCCESS) continue;
            VkBool32 ok = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(B->gpu, B->dev->PresentQueueFamily(), fresh->surface, &ok);
            if (!ok) { vkDestroySurfaceKHR(B->dev->Instance(), fresh->surface, nullptr); WarnOnce("a popup window can't be shown on this GPU"); continue; }
            sc = fresh.get();
            B->popupSwapchains.push_back(std::move(fresh));
        }
        bool vsyncBefore = B->vsync;
        B->vsync = false;
        RecordPresent(*sc, *tex->second, wait, presents);
        B->vsync = vsyncBefore;
    }
    B->pendingPresents.clear();
    for (const auto& p : presents) signal.push_back(p.sc->done[p.index]);
    Main();                                              // a frame with nothing drawn still submits (keeps memory in check)
    Submit(B->slots[B->slot].fence, wait, signal);
    B->slots[B->slot].submitted = true;
    for (const auto& p : presents) {
        VkPresentInfoKHR pi { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &p.sc->done[p.index];
        pi.swapchainCount = 1;
        pi.pSwapchains = &p.sc->swapchain;
        pi.pImageIndices = &p.index;
        VkResult r = vkQueuePresentKHR(B->presentQueue, &pi);
        // SUBOPTIMAL still showed the frame. Android says it on every frame while the picture isn't pre-rotated
        // (see VulkanDevice.cpp), so there it's fine as it is; elsewhere the swapchain is made again.
        if (r == VK_ERROR_OUT_OF_DATE_KHR) p.sc->dirty = true;
#if !defined(__ANDROID__)
        else if (r == VK_SUBOPTIMAL_KHR) p.sc->dirty = true;
#endif
        else if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) Log::Error("Vulkan: showing the frame failed: %s", ResultName(r));
    }
    NextFrame();
    if (g_stats.on) {
        g_stats.frames++;
        double secs = MsSince(g_stats.since) / 1000.0;
        if (secs >= 1.0) {
            Stats& t = g_stats;
            double f = (double)std::max(1L, t.frames);
            Log::Info("Vulkan stats: %.0f fps | per frame: %.0f draws, %.1f passes, %.1f new descriptor sets, %.2f buffer copies "
                      "(%.2f MB), %.2f buffer re-allocs, %.2f new GPU buffers, %.2f MB texture upload, %.2f new images, %.2f mipmap "
                      "builds, %.2f waits for the GPU (%.1f ms) | %.1f ms waiting for the last frame, %.1f ms getting a screen image | "
                      "%ld new pipelines (%ld ms)",
                      f / secs, t.draws / f, t.passes / f, t.sets / f, t.cow / f, t.cowMB / f, t.fresh / f, t.newMemory / f,
                      t.uploadMB / f, t.images / f, t.mips / f, t.flushes / f, t.flushMs / f, t.fenceMs / f, t.acquireMs / f,
                      t.pipelines, t.pipelineMs);
            bool keep = t.on;
            t = Stats();
            t.on = keep;
        }
    }
}

void SetVSync(bool on)
{
    if (!B || on == B->vsync) return;
    B->vsync = on;
    B->mainSwapchain.dirty = true;
}

void PresentTexture(GLFWwindow* window, unsigned int texture)
{
    if (B && window) B->pendingPresents.push_back({ window, (GLuint)texture });
}

void ForgetWindow(GLFWwindow* window)
{
    if (!B) return;
    B->pendingPresents.erase(std::remove_if(B->pendingPresents.begin(), B->pendingPresents.end(),
                                            [window](const auto& p) { return p.first == window; }), B->pendingPresents.end());
    for (auto it = B->popupSwapchains.begin(); it != B->popupSwapchains.end(); ++it)
        if ((*it)->window == window) {
            vkDeviceWaitIdle(B->device);
            DestroySwapchain(**it);
            B->popupSwapchains.erase(it);
            return;
        }
}

namespace {
void DestroyAll()
{
    VkDevice d = B->device;
    vkDeviceWaitIdle(d);
    for (auto& s : B->popupSwapchains) DestroySwapchain(*s);
    B->popupSwapchains.clear();
    B->mainSwapchain.ownsSurface = false;             // the device owns the main window's surface
    DestroySwapchain(B->mainSwapchain);
    for (auto& p : B->programs) DestroyProgramObjects(*p.second, false);
    for (auto& t : B->textures) DestroyImage(*t.second, false);
    for (auto& t : B->renderbuffers) DestroyImage(*t.second, false);
    DestroyImage(B->defaultColor, false);
    DestroyImage(B->defaultDepth, false);
    DestroyImage(B->blackTexture, false);
    for (auto& f : B->framebuffers) if (f.second.fb) vkDestroyFramebuffer(d, f.second.fb, nullptr);
    if (B->defaultFbo.fb) vkDestroyFramebuffer(d, B->defaultFbo.fb, nullptr);
    for (Slot& s : B->slots) {
        RecycleSlot(s);
        for (Ring* r : { &s.uniforms, &s.staging }) for (auto& c : r->chunks) { c.block->sizeClass = -1; FreeBlockNow(c.block); }
        for (VkDescriptorPool p : s.descriptorPools) vkDestroyDescriptorPool(d, p, nullptr);
        for (VkSemaphore sem : s.semaphores) vkDestroySemaphore(d, sem, nullptr);
        vkDestroyCommandPool(d, s.pool, nullptr);
        vkDestroyFence(d, s.fence, nullptr);
    }
    vkDestroyFence(d, B->flushFence, nullptr);
    for (auto& b : B->buffers) if (b.second.block) { b.second.block->sizeClass = -1; FreeBlockNow(b.second.block); }
    for (BufferBlock* b : { B->zeroVertices, B->zeroUniforms }) if (b) { b->sizeClass = -1; FreeBlockNow(b); }
    for (auto& list : B->freeBlocks) for (BufferBlock* b : list) { b->sizeClass = -1; FreeBlockNow(b); }
    for (auto& p : B->pipelines) if (p.second) vkDestroyPipeline(d, p.second, nullptr);
    for (auto& r : B->renderPasses) vkDestroyRenderPass(d, r.second, nullptr);
    for (auto& s : B->samplers) vkDestroySampler(d, s.second, nullptr);
}
} // namespace

void Shutdown()
{
    if (!B) return;
    DestroyAll();
    delete B;
    B = nullptr;
}

} // namespace VulkanGL
} // namespace BE
