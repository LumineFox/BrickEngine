// =============================================================================
//  VulkanGLShader.h  -  GLSL -> SPIR-V for the Vulkan renderer (see VulkanGL.h).
//
//  The engine's shaders are ordinary OpenGL GLSL (#version 330 core, loose
//  "uniform" values with defaults, BrickFrame uniform block, sampler2D). They're
//  compiled with glslang (Khronos' reference compiler) in its "relaxed Vulkan"
//  mode, which packs loose uniforms into one uniform block. Then:
//    - bindings are given by NAME across both stages (like OpenGL links them)
//    - the vertex outputs / fragment inputs are matched by name too
//    - the uniform layout (names, types, offsets) is read back from the SPIR-V
//    - "uniform float x = 0.5;" defaults are taken from the source
//    - the vertex shader converts OpenGL's -1..1 depth to Vulkan's 0..1
//
//  glslang is a separate library next to the editor (libbrick_glslang.so /
//  brick_glslang.dll), loaded when the Vulkan renderer starts.
// =============================================================================
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace BE {
namespace VkGL {

struct ShaderUniform {
    std::string name;          // as OpenGL names it: "u_Color", "lights[2].color", "be_Bones[0]"
    uint32_t glType = 0;       // GL_FLOAT_VEC4, GL_SAMPLER_2D ...
    int arraySize = 1;
    int block = -1;            // -1 = loose uniform (default block), else index into blocks
    uint32_t offset = 0, arrayStride = 0, matrixStride = 16;
    bool isSampler = false;
    uint32_t binding = 0;      // samplers: descriptor binding
};

struct ShaderBlock {           // a named uniform block, e.g. BrickFrame
    std::string name;
    uint32_t size = 0;
    uint32_t binding = 0;      // descriptor binding
};

struct ShaderInput {           // a vertex shader input
    std::string name;
    uint32_t location = 0;
    uint32_t glType = 0;
    bool isInt = false;        // int / uint inputs need integer vertex formats
};

struct CompiledProgram {
    bool ok = false;
    std::string log;
    std::vector<uint32_t> vertexSpirv, fragmentSpirv;
    std::vector<ShaderUniform> uniforms;
    std::vector<ShaderBlock> blocks;
    int defaultBinding = -1;   // binding of the loose-uniform block (-1 = none)
    uint32_t defaultSize = 0;
    std::vector<ShaderInput> inputs;
    std::vector<std::pair<std::string, std::vector<float>>> defaults;   // "uniform T x = ...;" values
};

bool GlslangReady(std::string& problem);                         // loads the library once
bool CheckStage(bool vertex, const std::string& source, std::string& log);   // like glCompileShader
// guardBandClip: also clip a little outside the screen (needs the shaderClipDistance feature).
// Some drivers (lavapipe) rasterize in 16-bit fixed point and garble lines whose clipped ends
// land more than 32768 pixels away - e.g. long grid lines passing beside the camera.
CompiledProgram CompileProgram(const std::string& vertexSource, const std::string& fragmentSource, bool guardBandClip = false);

} // namespace VkGL
} // namespace BE
