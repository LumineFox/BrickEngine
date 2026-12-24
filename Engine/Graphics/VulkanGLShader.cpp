#include "Graphics/VulkanGLShader.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include "glslang/Include/glslang_c_interface.h"
#include "glslang/Public/resource_limits_c.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <regex>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace BE {
namespace VkGL {

// ============================================================================ glslang (loaded at runtime)
namespace {
#define BE_GLSLANG_FUNCTIONS(X) \
    X(glslang_initialize_process) X(glslang_default_resource) \
    X(glslang_shader_create) X(glslang_shader_delete) X(glslang_shader_set_options) \
    X(glslang_shader_preprocess) X(glslang_shader_parse) X(glslang_shader_get_preprocessed_code) \
    X(glslang_shader_get_info_log) X(glslang_shader_get_info_debug_log) \
    X(glslang_program_create) X(glslang_program_delete) X(glslang_program_add_shader) X(glslang_program_link) \
    X(glslang_program_map_io) X(glslang_program_SPIRV_generate) X(glslang_program_SPIRV_get_size) \
    X(glslang_program_SPIRV_get) X(glslang_program_SPIRV_get_messages) X(glslang_program_get_info_log)

struct Glslang {
#define BE_GLSLANG_MEMBER(name) decltype(&::name) name = nullptr;
    BE_GLSLANG_FUNCTIONS(BE_GLSLANG_MEMBER)
#undef BE_GLSLANG_MEMBER
    bool tried = false, ok = false;
    std::string problem;
};
Glslang g;

bool Load()
{
    if (g.tried) return g.ok;
    g.tried = true;
#if defined(_WIN32)
    const char* file = "brick_glslang.dll";
#else
    const char* file = "libbrick_glslang.so";
#endif
    // next to the editor first (build/), then wherever the system looks for libraries
    std::string err;
    std::string local = (std::filesystem::path(Platform::ExecutableDirectory()) / file).string();
    void* lib = Platform::OpenLibrary(local, err, false);
    if (!lib) lib = Platform::OpenLibrary(file, err, false);
    if (!lib) {
        g.problem = std::string("the shader compiler (") + file + ") isn't next to the editor - copy it into build/";
        return false;
    }
#define BE_GLSLANG_LOAD(name) \
    g.name = (decltype(g.name))Platform::GetSymbol(lib, #name); \
    if (!g.name) { g.problem = std::string("the shader compiler is too old or broken (no ") + #name + ")"; return false; }
    BE_GLSLANG_FUNCTIONS(BE_GLSLANG_LOAD)
#undef BE_GLSLANG_LOAD
    g.glslang_initialize_process();
    g.ok = true;
    return true;
}

glslang_input_t MakeInput(bool vertex, const char* code)
{
    glslang_input_t in {};
    in.language = GLSLANG_SOURCE_GLSL;
    in.stage = vertex ? GLSLANG_STAGE_VERTEX : GLSLANG_STAGE_FRAGMENT;
    in.client = GLSLANG_CLIENT_VULKAN;
    in.client_version = GLSLANG_TARGET_VULKAN_1_1;
    in.target_language = GLSLANG_TARGET_SPV;
    in.target_language_version = GLSLANG_TARGET_SPV_1_3;
    in.code = code;
    in.default_version = 330;
    in.default_profile = GLSLANG_CORE_PROFILE;
    in.force_default_version_and_profile = 0;
    in.forward_compatible = 0;
    in.messages = GLSLANG_MSG_DEFAULT_BIT;
    in.resource = g.glslang_default_resource();
    return in;
}

// Parses one stage. On failure 'log' gets the compiler's message and nullptr is returned.
glslang_shader_t* ParseStage(bool vertex, const std::string& source, std::string& log)
{
    glslang_input_t in = MakeInput(vertex, source.c_str());
    glslang_shader_t* s = g.glslang_shader_create(&in);
    if (!s) { log += "glslang couldn't create a shader\n"; return nullptr; }
    g.glslang_shader_set_options(s, GLSLANG_SHADER_AUTO_MAP_BINDINGS | GLSLANG_SHADER_AUTO_MAP_LOCATIONS |
                                    GLSLANG_SHADER_VULKAN_RULES_RELAXED);
    if (!g.glslang_shader_preprocess(s, &in) || !g.glslang_shader_parse(s, &in)) {
        const char* l = g.glslang_shader_get_info_log(s);
        log += (vertex ? "[vertex] " : "[fragment] ") + std::string(l ? l : "error");
        g.glslang_shader_delete(s);
        return nullptr;
    }
    return s;
}
} // namespace

bool GlslangReady(std::string& problem)
{
    bool ok = Load();
    problem = g.problem;
    return ok;
}

bool CheckStage(bool vertex, const std::string& source, std::string& log)
{
    if (!Load()) { log = g.problem; return false; }
    glslang_shader_t* s = ParseStage(vertex, source, log);
    if (!s) return false;
    g.glslang_shader_delete(s);
    return true;
}

// ============================================================================ SPIR-V reading / patching
namespace {
enum : uint32_t {
    OpName = 5, OpMemberName = 6, OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23,
    OpTypeMatrix = 24, OpTypeImage = 25, OpTypeSampledImage = 27, OpTypeArray = 28, OpTypeStruct = 30,
    OpTypePointer = 32, OpConstant = 43, OpVariable = 59, OpDecorate = 71, OpMemberDecorate = 72,
};
enum : uint32_t { DecBlock = 2, DecArrayStride = 6, DecMatrixStride = 7, DecBuiltIn = 11, DecLocation = 30,
                  DecBinding = 33, DecOffset = 35 };
enum : uint32_t { StorageUniformConstant = 0, StorageInput = 1, StorageUniform = 2, StorageOutput = 3 };

// GL type enums
enum : uint32_t {
    T_FLOAT = 0x1406, T_VEC2 = 0x8B50, T_VEC3 = 0x8B51, T_VEC4 = 0x8B52,
    T_INT = 0x1404, T_IVEC2 = 0x8B53, T_IVEC3 = 0x8B54, T_IVEC4 = 0x8B55,
    T_UINT = 0x1405, T_UVEC2 = 0x8DC6, T_UVEC3 = 0x8DC7, T_UVEC4 = 0x8DC8,
    T_BOOL = 0x8B56, T_BVEC2 = 0x8B57, T_BVEC3 = 0x8B58, T_BVEC4 = 0x8B59,
    T_MAT2 = 0x8B5A, T_MAT3 = 0x8B5B, T_MAT4 = 0x8B5C,
    T_SAMPLER_2D = 0x8B5E, T_SAMPLER_3D = 0x8B5F, T_SAMPLER_CUBE = 0x8B60, T_SAMPLER_2D_SHADOW = 0x8B62,
};

uint64_t Key(uint32_t a, uint32_t b) { return ((uint64_t)a << 32) | b; }

struct Spirv {
    std::vector<uint32_t>& w;
    explicit Spirv(std::vector<uint32_t>& words) : w(words) {}

    struct Type { uint32_t op = 0, a = 0, b = 0, c = 0; std::vector<uint32_t> members; };
    struct Var { uint32_t id, type, storage; };
    std::unordered_map<uint32_t, Type> types;
    std::unordered_map<uint32_t, std::string> names;
    std::unordered_map<uint64_t, std::string> memberNames;
    std::unordered_map<uint32_t, uint32_t> constants;
    std::vector<Var> vars;
    std::unordered_map<uint32_t, size_t> bindingWord, locationWord;
    std::unordered_map<uint32_t, uint32_t> arrayStride;
    std::unordered_set<uint32_t> blockTypes, builtinVars, builtinStructs;
    std::unordered_map<uint64_t, uint32_t> memberOffset, memberMatrixStride;

    static std::string Str(const uint32_t* p, size_t maxWords)
    {
        std::string s;
        for (size_t i = 0; i < maxWords; ++i)
            for (int b = 0; b < 4; ++b) {
                char c = (char)((p[i] >> (8 * b)) & 0xFF);
                if (!c) return s;
                s += c;
            }
        return s;
    }

    bool Parse()
    {
        if (w.size() < 5 || w[0] != 0x07230203) return false;
        size_t i = 5;
        while (i < w.size()) {
            uint32_t count = w[i] >> 16, op = w[i] & 0xFFFF;
            if (count == 0 || i + count > w.size()) return false;
            const uint32_t* a = w.data() + i + 1;      // operands (may be none: never read past n)
            size_t n = count - 1;
            switch (op) {
            case OpName:       if (n >= 2) names[a[0]] = Str(a + 1, n - 1); break;
            case OpMemberName: if (n >= 3) memberNames[Key(a[0], a[1])] = Str(a + 2, n - 2); break;
            case OpTypeBool:   if (n >= 1) types[a[0]] = { op, 32 }; break;
            case OpTypeInt:    if (n >= 3) types[a[0]] = { op, a[1], a[2] }; break;
            case OpTypeFloat:  if (n >= 2) types[a[0]] = { op, a[1] }; break;
            case OpTypeVector: if (n >= 3) types[a[0]] = { op, a[1], a[2] }; break;          // component type, count
            case OpTypeMatrix: if (n >= 3) types[a[0]] = { op, a[1], a[2] }; break;          // column type, columns
            case OpTypeImage:  if (n >= 4) types[a[0]] = { op, a[2], a[3] }; break;          // dim, depth
            case OpTypeSampledImage: if (n >= 2) types[a[0]] = { op, a[1] }; break;          // image type
            case OpTypeArray:  if (n >= 3) types[a[0]] = { op, a[1], a[2] }; break;          // element, length id
            case OpTypeStruct: if (n >= 1) { Type t; t.op = op; t.members.assign(a + 1, a + n); types[a[0]] = t; } break;
            case OpTypePointer: if (n >= 3) types[a[0]] = { op, a[1], a[2] }; break;         // storage, pointee
            case OpConstant:   if (n >= 3) constants[a[1]] = a[2]; break;
            case OpVariable:   if (n >= 3) vars.push_back({ a[1], a[0], a[2] }); break;
            case OpDecorate:
                if (n >= 2) {
                    if (a[1] == DecBinding && n >= 3) bindingWord[a[0]] = i + 3;
                    else if (a[1] == DecLocation && n >= 3) locationWord[a[0]] = i + 3;
                    else if (a[1] == DecArrayStride && n >= 3) arrayStride[a[0]] = a[2];
                    else if (a[1] == DecBlock) blockTypes.insert(a[0]);
                    else if (a[1] == DecBuiltIn) builtinVars.insert(a[0]);
                }
                break;
            case OpMemberDecorate:
                if (n >= 3) {
                    if (a[2] == DecOffset && n >= 4) memberOffset[Key(a[0], a[1])] = a[3];
                    else if (a[2] == DecMatrixStride && n >= 4) memberMatrixStride[Key(a[0], a[1])] = a[3];
                    else if (a[2] == DecBuiltIn) builtinStructs.insert(a[0]);
                }
                break;
            default: break;
            }
            i += count;
        }
        return true;
    }

    const Type* T(uint32_t id) const { auto it = types.find(id); return it == types.end() ? nullptr : &it->second; }
    uint32_t Pointee(uint32_t ptrType) const { const Type* t = T(ptrType); return t && t->op == OpTypePointer ? t->b : 0; }
    std::string Name(uint32_t id) const { auto it = names.find(id); return it == names.end() ? "" : it->second; }

    uint32_t GlType(uint32_t id) const
    {
        const Type* t = T(id);
        if (!t) return 0;
        auto scalar = [&](const Type* s) -> int {    // 0 float, 1 int, 2 uint, 3 bool
            if (!s) return 0;
            if (s->op == OpTypeFloat) return 0;
            if (s->op == OpTypeBool) return 3;
            if (s->op == OpTypeInt) return s->b ? 1 : 2;
            return 0;
        };
        static const uint32_t table[4][4] = { { T_FLOAT, T_VEC2, T_VEC3, T_VEC4 }, { T_INT, T_IVEC2, T_IVEC3, T_IVEC4 },
                                              { T_UINT, T_UVEC2, T_UVEC3, T_UVEC4 }, { T_BOOL, T_BVEC2, T_BVEC3, T_BVEC4 } };
        switch (t->op) {
        case OpTypeFloat: case OpTypeInt: case OpTypeBool: return table[scalar(t)][0];
        case OpTypeVector: return table[scalar(T(t->a))][std::clamp((int)t->b, 1, 4) - 1];
        case OpTypeMatrix: return t->b == 2 ? T_MAT2 : t->b == 3 ? T_MAT3 : T_MAT4;
        case OpTypeSampledImage: {
            const Type* img = T(t->a);
            if (!img) return T_SAMPLER_2D;
            if (img->a == 3) return T_SAMPLER_CUBE;
            if (img->a == 2) return T_SAMPLER_3D;
            return img->b == 1 ? T_SAMPLER_2D_SHADOW : T_SAMPLER_2D;
        }
        default: return 0;
        }
    }

    uint32_t Size(uint32_t id, uint32_t matrixStride) const
    {
        const Type* t = T(id);
        if (!t) return 0;
        switch (t->op) {
        case OpTypeFloat: case OpTypeInt: case OpTypeBool: return 4;
        case OpTypeVector: return 4 * t->b;
        case OpTypeMatrix: return t->b * matrixStride;
        case OpTypeArray: {
            auto c = constants.find(t->b);
            auto s = arrayStride.find(id);
            return (c == constants.end() ? 1 : c->second) * (s == arrayStride.end() ? 16 : s->second);
        }
        case OpTypeStruct: {
            uint32_t size = 0;
            for (size_t m = 0; m < t->members.size(); ++m) {
                auto off = memberOffset.find(Key(id, (uint32_t)m));
                auto ms = memberMatrixStride.find(Key(id, (uint32_t)m));
                uint32_t end = (off == memberOffset.end() ? 0 : off->second) + Size(t->members[m], ms == memberMatrixStride.end() ? 16 : ms->second);
                size = std::max(size, end);
            }
            return (size + 15) & ~15u;
        }
        default: return 0;
        }
    }

    // Turns a block's members into OpenGL-style uniform names, the way glGetActiveUniform lists them
    void Flatten(uint32_t id, const std::string& prefix, uint32_t base, uint32_t matrixStride, int block,
                 std::vector<ShaderUniform>& out) const
    {
        const Type* t = T(id);
        if (!t) return;
        if (t->op == OpTypeArray) {
            auto c = constants.find(t->b);
            int len = c == constants.end() ? 1 : (int)c->second;
            auto s = arrayStride.find(id);
            uint32_t stride = s == arrayStride.end() ? 16 : s->second;
            const Type* et = T(t->a);
            if (et && (et->op == OpTypeStruct || et->op == OpTypeArray)) {
                for (int i = 0; i < len; ++i)
                    Flatten(t->a, prefix + "[" + std::to_string(i) + "]", base + (uint32_t)i * stride, matrixStride, block, out);
            } else {
                ShaderUniform u;
                u.name = prefix + "[0]";
                u.glType = GlType(t->a);
                u.arraySize = len;
                u.block = block;
                u.offset = base;
                u.arrayStride = stride;
                u.matrixStride = matrixStride;
                out.push_back(u);
            }
            return;
        }
        if (t->op == OpTypeStruct) {
            for (size_t m = 0; m < t->members.size(); ++m) {
                auto mn = memberNames.find(Key(id, (uint32_t)m));
                std::string name = mn == memberNames.end() ? ("m" + std::to_string(m)) : mn->second;
                auto off = memberOffset.find(Key(id, (uint32_t)m));
                auto ms = memberMatrixStride.find(Key(id, (uint32_t)m));
                Flatten(t->members[m], prefix.empty() ? name : prefix + "." + name,
                        base + (off == memberOffset.end() ? 0 : off->second),
                        ms == memberMatrixStride.end() ? 16 : ms->second, block, out);
            }
            return;
        }
        ShaderUniform u;
        u.name = prefix;
        u.glType = GlType(id);
        u.block = block;
        u.offset = base;
        u.matrixStride = matrixStride;
        out.push_back(u);
    }

    // The name a resource is matched by across stages: a block's type name, else the variable's name
    std::string ResourceName(const Var& v) const
    {
        uint32_t pointee = Pointee(v.type);
        if (blockTypes.count(pointee)) return Name(pointee);
        std::string n = Name(v.id);
        return n.empty() ? Name(pointee) : n;
    }

    bool IsSampler(const Var& v) const
    {
        const Type* t = T(Pointee(v.type));
        while (t && t->op == OpTypeArray) t = T(t->a);
        return t && t->op == OpTypeSampledImage;
    }
};

// ---------------------------------------------------------------------------- uniform defaults
// "uniform vec4 u_Color = vec4(1.0, 0.5, 0.2, 1.0);"  ->  { "u_Color", {1, 0.5, 0.2, 1} }
int Components(const std::string& type)
{
    if (type == "float" || type == "int" || type == "uint" || type == "bool") return 1;
    if (type.size() >= 4 && std::isdigit((unsigned char)type.back())) {
        int n = type.back() - '0';
        if (type.rfind("mat", 0) == 0) return n * n;
        return n;
    }
    return 0;
}

std::vector<float> Numbers(const std::string& expr)
{
    std::vector<float> out;
    size_t i = 0;
    bool afterValue = false;                // a '-' right after a value is subtraction, not a sign
    while (i < expr.size()) {
        char c = expr[i];
        if (std::isalpha((unsigned char)c) || c == '_') {
            size_t j = i;
            while (j < expr.size() && (std::isalnum((unsigned char)expr[j]) || expr[j] == '_')) ++j;
            std::string id = expr.substr(i, j - i);
            if (id == "true") { out.push_back(1.0f); afterValue = true; }
            else if (id == "false") { out.push_back(0.0f); afterValue = true; }
            else afterValue = false;        // a constructor name like vec4
            i = j;
            continue;
        }
        bool negative = false;
        size_t start = i;
        if ((c == '-' || c == '+') && !afterValue && i + 1 < expr.size() &&
            (std::isdigit((unsigned char)expr[i + 1]) || expr[i + 1] == '.')) { negative = c == '-'; ++i; c = expr[i]; }
        if (std::isdigit((unsigned char)c) || (c == '.' && i + 1 < expr.size() && std::isdigit((unsigned char)expr[i + 1]))) {
            char* end = nullptr;
            double v = std::strtod(expr.c_str() + i, &end);
            i = (size_t)(end - expr.c_str());
            while (i < expr.size() && (expr[i] == 'f' || expr[i] == 'F' || expr[i] == 'u' || expr[i] == 'U')) ++i;
            out.push_back((float)(negative ? -v : v));
            afterValue = true;
            continue;
        }
        (void)start;
        if (c == ')') afterValue = true;
        else if (!std::isspace((unsigned char)c)) afterValue = false;
        ++i;
    }
    return out;
}

void ReadDefaults(const std::string& code, std::vector<std::pair<std::string, std::vector<float>>>& out)
{
    static const std::regex re(R"(uniform\s+(?:(?:lowp|mediump|highp)\s+)?([A-Za-z_]\w*)\s+([A-Za-z_]\w*)\s*=\s*([^;]+);)");
    for (auto it = std::sregex_iterator(code.begin(), code.end(), re); it != std::sregex_iterator(); ++it) {
        std::string type = (*it)[1], name = (*it)[2], expr = (*it)[3];
        int n = Components(type);
        if (n <= 0) continue;
        std::vector<float> v = Numbers(expr);
        if (v.empty()) continue;
        std::vector<float> values((size_t)n, 0.0f);
        if (v.size() == 1 && n > 1) {
            if (type.rfind("mat", 0) == 0) { int d = type.back() - '0'; for (int k = 0; k < d; ++k) values[(size_t)(k * d + k)] = v[0]; }
            else std::fill(values.begin(), values.end(), v[0]);
        } else {
            for (size_t k = 0; k < values.size() && k < v.size(); ++k) values[k] = v[k];
        }
        bool seen = false;
        for (auto& d : out) if (d.first == name) seen = true;
        if (!seen) out.push_back({ name, values });
    }
}

// OpenGL's clip space depth is -1..1, Vulkan's is 0..1: the vertex shader's main() gets wrapped
std::string FixDepthRange(const std::string& vs, bool guardBandClip, bool& ok)
{
    static const std::regex mainRe(R"(\bvoid\s+main\s*\(\s*(void)?\s*\))");
    std::smatch m;
    ok = std::regex_search(vs, m, mainRe);
    if (!ok) return vs;
    std::string out = m.prefix().str() + "void brick_vk_user_main()" + m.suffix().str();
    out += "\nvoid main() {\n    brick_vk_user_main();\n";
    // Clip 4 screen-widths out (invisible) unless the shader does its own clipping
    if (guardBandClip && vs.find("gl_ClipDistance") == std::string::npos && vs.find("gl_PerVertex") == std::string::npos)
        out += "    vec4 brick_p = gl_Position;\n"
               "    gl_ClipDistance[0] = 4.0 * brick_p.w + brick_p.x;\n"
               "    gl_ClipDistance[1] = 4.0 * brick_p.w - brick_p.x;\n"
               "    gl_ClipDistance[2] = 4.0 * brick_p.w + brick_p.y;\n"
               "    gl_ClipDistance[3] = 4.0 * brick_p.w - brick_p.y;\n";
    // OpenGL depth is -w..w, Vulkan's is 0..w
    out += "    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;\n}\n";
    return out;
}
} // namespace

// ============================================================================ compile + link
CompiledProgram CompileProgram(const std::string& vertexSource, const std::string& fragmentSource, bool guardBandClip)
{
    CompiledProgram r;
    if (!Load()) { r.log = g.problem; return r; }

    bool foundMain = false;
    std::string vsSource = FixDepthRange(vertexSource, guardBandClip, foundMain);
    if (!foundMain) { r.log = "[vertex] no 'void main()' found"; return r; }

    glslang_shader_t* vs = ParseStage(true, vsSource, r.log);
    glslang_shader_t* fs = ParseStage(false, fragmentSource, r.log);
    if (!vs || !fs) {
        if (vs) g.glslang_shader_delete(vs);
        if (fs) g.glslang_shader_delete(fs);
        return r;
    }
    if (const char* pre = g.glslang_shader_get_preprocessed_code(vs)) ReadDefaults(pre, r.defaults);
    if (const char* pre = g.glslang_shader_get_preprocessed_code(fs)) ReadDefaults(pre, r.defaults);

    glslang_program_t* prog = g.glslang_program_create();
    g.glslang_program_add_shader(prog, vs);
    g.glslang_program_add_shader(prog, fs);
    bool linked = g.glslang_program_link(prog, GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT) &&
                  g.glslang_program_map_io(prog);
    if (!linked) {
        const char* l = g.glslang_program_get_info_log(prog);
        r.log = l ? l : "link failed";
    } else {
        for (int stage = 0; stage < 2; ++stage) {
            glslang_stage_t st = stage == 0 ? GLSLANG_STAGE_VERTEX : GLSLANG_STAGE_FRAGMENT;
            g.glslang_program_SPIRV_generate(prog, st);
            std::vector<uint32_t>& words = stage == 0 ? r.vertexSpirv : r.fragmentSpirv;
            words.resize(g.glslang_program_SPIRV_get_size(prog));
            g.glslang_program_SPIRV_get(prog, words.data());
            if (const char* msg = g.glslang_program_SPIRV_get_messages(prog)) if (*msg) r.log += msg;
        }
    }
    g.glslang_program_delete(prog);
    g.glslang_shader_delete(vs);
    g.glslang_shader_delete(fs);
    if (!linked) return r;

    Spirv sv(r.vertexSpirv), sf(r.fragmentSpirv);
    if (!sv.Parse() || !sf.Parse()) { r.log = "glslang produced unreadable SPIR-V"; return r; }

    // ---- 1. bindings by name, the same in both stages: loose uniforms, then blocks, then samplers
    std::set<std::string> blockNames, samplerNames;
    bool hasDefault = false;
    for (Spirv* s : { &sv, &sf })
        for (const auto& v : s->vars) {
            if (v.storage == StorageUniform && s->blockTypes.count(s->Pointee(v.type))) {
                std::string n = s->ResourceName(v);
                if (n == "gl_DefaultUniformBlock") hasDefault = true; else blockNames.insert(n);
            } else if (v.storage == StorageUniformConstant && s->IsSampler(v)) {
                samplerNames.insert(s->ResourceName(v));
            }
        }
    std::map<std::string, uint32_t> binding;
    uint32_t next = 0;
    if (hasDefault) binding["gl_DefaultUniformBlock"] = next++;
    for (const auto& n : blockNames) binding[n] = next++;
    for (const auto& n : samplerNames) binding[n] = next++;
    for (Spirv* s : { &sv, &sf })
        for (const auto& v : s->vars) {
            if (v.storage != StorageUniform && v.storage != StorageUniformConstant) continue;
            auto b = binding.find(s->ResourceName(v));
            auto wordIt = s->bindingWord.find(v.id);
            if (b != binding.end() && wordIt != s->bindingWord.end()) s->w[wordIt->second] = b->second;
        }

    // ---- 2. varyings matched by name: fragment inputs take the vertex output's location
    std::unordered_map<std::string, uint32_t> outLocation;
    for (const auto& v : sv.vars)
        if (v.storage == StorageOutput && !sv.builtinVars.count(v.id) && !sv.builtinStructs.count(sv.Pointee(v.type))) {
            auto it = sv.locationWord.find(v.id);
            if (it != sv.locationWord.end()) outLocation[sv.ResourceName(v)] = sv.w[it->second];
        }
    for (const auto& v : sf.vars)
        if (v.storage == StorageInput && !sf.builtinVars.count(v.id)) {
            auto loc = outLocation.find(sf.ResourceName(v));
            auto it = sf.locationWord.find(v.id);
            if (loc != outLocation.end() && it != sf.locationWord.end()) sf.w[it->second] = loc->second;
        }

    // ---- 3. reflection: uniforms, blocks, samplers, vertex inputs
    std::unordered_map<std::string, int> blockIndex;
    for (const auto& n : blockNames) {
        ShaderBlock b;
        b.name = n;
        b.binding = binding[n];
        blockIndex[n] = (int)r.blocks.size();
        r.blocks.push_back(b);
    }
    if (hasDefault) r.defaultBinding = (int)binding["gl_DefaultUniformBlock"];
    std::set<std::string> seenUniform;
    auto add = [&](const ShaderUniform& u) {
        if (seenUniform.insert(u.name).second) r.uniforms.push_back(u);
    };
    for (Spirv* s : { &sv, &sf })
        for (const auto& v : s->vars) {
            uint32_t pointee = s->Pointee(v.type);
            if (v.storage == StorageUniform && s->blockTypes.count(pointee)) {
                std::string n = s->ResourceName(v);
                uint32_t size = s->Size(pointee, 16);
                std::vector<ShaderUniform> members;
                if (n == "gl_DefaultUniformBlock") {
                    r.defaultSize = std::max(r.defaultSize, size);
                    s->Flatten(pointee, "", 0, 16, -1, members);
                } else {
                    int bi = blockIndex[n];
                    r.blocks[(size_t)bi].size = std::max(r.blocks[(size_t)bi].size, size);
                    s->Flatten(pointee, s->Name(v.id).empty() ? "" : n, 0, 16, bi, members);
                }
                for (const auto& u : members) add(u);
            } else if (v.storage == StorageUniformConstant && s->IsSampler(v)) {
                ShaderUniform u;
                std::string n = s->ResourceName(v);
                const Spirv::Type* t = s->T(pointee);
                int len = 1;
                uint32_t elem = pointee;
                if (t && t->op == OpTypeArray) {
                    auto c = s->constants.find(t->b);
                    len = c == s->constants.end() ? 1 : (int)c->second;
                    elem = t->a;
                }
                u.name = len > 1 ? n + "[0]" : n;
                u.glType = s->GlType(elem);
                u.arraySize = len;
                u.isSampler = true;
                u.binding = binding[n];
                add(u);
            }
        }
    for (const auto& v : sv.vars)
        if (v.storage == StorageInput && !sv.builtinVars.count(v.id)) {
            auto it = sv.locationWord.find(v.id);
            if (it == sv.locationWord.end()) continue;
            ShaderInput in;
            in.name = sv.Name(v.id);
            in.location = sv.w[it->second];
            uint32_t pt = sv.Pointee(v.type);
            in.glType = sv.GlType(pt);
            in.isInt = in.glType == T_INT || in.glType == T_IVEC2 || in.glType == T_IVEC3 || in.glType == T_IVEC4 ||
                       in.glType == T_UINT || in.glType == T_UVEC2 || in.glType == T_UVEC3 || in.glType == T_UVEC4;
            r.inputs.push_back(in);
        }
    std::sort(r.inputs.begin(), r.inputs.end(), [](const ShaderInput& a, const ShaderInput& b) { return a.location < b.location; });
    r.ok = true;
    return r;
}

} // namespace VkGL
} // namespace BE
