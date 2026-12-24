#include "Graphics/GL.h"
#include "Core/Log.h"

#define BRICK_GL_DEFINE(ret, name, args) PFN_brick_##name brickgl_##name = nullptr;
BRICK_GL_FUNCTIONS(BRICK_GL_DEFINE)
BRICK_GL_OPTIONAL_FUNCTIONS(BRICK_GL_DEFINE)
#undef BRICK_GL_DEFINE

namespace BE {

bool LoadOpenGL(GLGetProcFn getProc)
{
    bool ok = true;
#define BRICK_GL_LOAD(ret, name, args) \
    brickgl_##name = (PFN_brick_##name)getProc(#name); \
    if (!brickgl_##name) { Log::Error("OpenGL function missing: %s", #name); ok = false; }
    BRICK_GL_FUNCTIONS(BRICK_GL_LOAD)
#undef BRICK_GL_LOAD
#define BRICK_GL_LOAD_OPTIONAL(ret, name, args) brickgl_##name = (PFN_brick_##name)getProc(#name);
    BRICK_GL_OPTIONAL_FUNCTIONS(BRICK_GL_LOAD_OPTIONAL)       // may stay null on older GPUs
#undef BRICK_GL_LOAD_OPTIONAL
    if (ok)
        Log::Info("OpenGL %s | %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
    return ok;
}

} // namespace BE
