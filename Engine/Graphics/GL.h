// =============================================================================
//  GL.h  -  Tiny OpenGL 3.3 core loader used by the engine renderer.
//
//  Why our own loader?  It keeps the engine free of extra dependencies and works
//  the same way on Linux (Wayland/EGL or X11/GLX) and Windows (WGL): the window
//  layer hands us a "get proc address" function and we fetch every function here.
//
//  To use another GL function: add one line to BRICK_GL_FUNCTIONS below.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>

#if defined(_WIN32)
  #define BRICK_GLAPI __stdcall
#else
  #define BRICK_GLAPI
#endif

typedef unsigned int   GLenum;
typedef unsigned char  GLboolean;
typedef unsigned int   GLbitfield;
typedef int            GLint;
typedef int            GLsizei;
typedef unsigned int   GLuint;
typedef float          GLfloat;
typedef double         GLdouble;
typedef char           GLchar;
typedef unsigned char  GLubyte;
typedef std::ptrdiff_t GLsizeiptr;
typedef std::ptrdiff_t GLintptr;

// ---- Constants (only the ones the engine uses) ------------------------------
#define GL_NO_ERROR                    0
#define GL_FALSE                       0
#define GL_TRUE                        1
#define GL_ZERO                        0
#define GL_ONE                         1
#define GL_DEPTH_BUFFER_BIT            0x00000100
#define GL_COLOR_BUFFER_BIT            0x00004000
#define GL_LINES                       0x0001
#define GL_TRIANGLES                   0x0004
#define GL_LESS                        0x0201
#define GL_LEQUAL                      0x0203
#define GL_SRC_ALPHA                   0x0302
#define GL_ONE_MINUS_SRC_ALPHA         0x0303
#define GL_BACK                        0x0405
#define GL_FRONT_AND_BACK              0x0408
#define GL_CULL_FACE                   0x0B44
#define GL_DEPTH_TEST                  0x0B71
#define GL_BLEND                       0x0BE2
#define GL_TEXTURE_2D                  0x0DE1
#define GL_UNSIGNED_BYTE               0x1401
#define GL_INT                         0x1404
#define GL_UNSIGNED_INT                0x1405
#define GL_FLOAT                       0x1406
#define GL_RGB                         0x1907
#define GL_RGBA                        0x1908
#define GL_LINE                        0x1B01
#define GL_FILL                        0x1B02
#define GL_VENDOR                      0x1F00
#define GL_RENDERER                    0x1F01
#define GL_VERSION                     0x1F02
#define GL_NEAREST                     0x2600
#define GL_LINEAR                      0x2601
#define GL_TEXTURE_MAG_FILTER          0x2800
#define GL_TEXTURE_MIN_FILTER          0x2801
#define GL_TEXTURE_WRAP_S              0x2802
#define GL_TEXTURE_WRAP_T              0x2803
#define GL_CLAMP_TO_EDGE               0x812F
#define GL_RGBA8                       0x8058
#define GL_RGBA32F                     0x8814
#define GL_NONE                        0
#define GL_FRONT                       0x0404
#define GL_VIEWPORT                    0x0BA2
#define GL_UNPACK_ALIGNMENT            0x0CF5
#define GL_TEXTURE_BORDER_COLOR        0x1004
#define GL_DEPTH_COMPONENT             0x1902
#define GL_REPEAT                      0x2901
#define GL_LINEAR_MIPMAP_LINEAR        0x2703
#define GL_DEPTH_COMPONENT24           0x81A6
#define GL_CLAMP_TO_BORDER             0x812D
#define GL_DEPTH_ATTACHMENT            0x8D00
#define GL_SAMPLER_2D                  0x8B5E
#define GL_TEXTURE0                    0x84C0
#define GL_DEPTH24_STENCIL8            0x88F0
#define GL_DEPTH_STENCIL               0x84F9
#define GL_UNSIGNED_INT_24_8           0x84FA
#define GL_RGBA16F                     0x881A
#define GL_HALF_FLOAT                  0x140B
#define GL_READ_FRAMEBUFFER            0x8CA8
#define GL_DRAW_FRAMEBUFFER            0x8CA9
#define GL_UNIFORM_BUFFER              0x8A11
#define GL_INVALID_INDEX               0xFFFFFFFFu
#define GL_UNIFORM_OFFSET              0x8A3B
#define GL_NUM_EXTENSIONS              0x821D
#define GL_MAJOR_VERSION               0x821B
#define GL_MINOR_VERSION               0x821C
#define GL_EXTENSIONS                  0x1F03
#define GL_SHADING_LANGUAGE_VERSION    0x8B8C
#define GL_MAX_TEXTURE_SIZE            0x0D33
#define GL_MAX_SAMPLES                 0x8D57
#define GL_TEXTURE_MAX_ANISOTROPY      0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY  0x84FF
#define GL_PROGRAM_BINARY_LENGTH       0x8741
#define GL_NUM_PROGRAM_BINARY_FORMATS  0x87FE
#define GL_PROGRAM_BINARY_RETRIEVABLE_HINT 0x8257
#define GL_DEBUG_OUTPUT                0x92E0
#define GL_DST_COLOR                   0x0306
#define GL_COLOR_CLEAR_VALUE           0x0C22
#define GL_DEBUG_OUTPUT_SYNCHRONOUS    0x8242
#define GL_DEBUG_SEVERITY_HIGH         0x9146
#define GL_DEBUG_SEVERITY_MEDIUM       0x9147
#define GL_DEBUG_SEVERITY_LOW          0x9148
#define GL_DEBUG_SEVERITY_NOTIFICATION 0x826B
#define GL_DEBUG_TYPE_ERROR            0x824C
#define GL_DEBUG_TYPE_PERFORMANCE      0x8250
#define GL_DONT_CARE                   0x1100
#define GL_COMPRESSED_RGBA             0x84EE
#define GL_RGBA4                       0x8056
#define GL_MIRRORED_REPEAT             0x8370
#define GL_TEXTURE_COMPRESSED          0x86A1
#define GL_TEXTURE_COMPRESSED_IMAGE_SIZE 0x86A0
#define GL_NEAREST_MIPMAP_NEAREST      0x2700
#define GL_ARRAY_BUFFER                0x8892
#define GL_ELEMENT_ARRAY_BUFFER        0x8893
#define GL_STATIC_DRAW                 0x88E4
#define GL_DYNAMIC_DRAW                0x88E8
#define GL_FRAGMENT_SHADER             0x8B30
#define GL_VERTEX_SHADER               0x8B31
#define GL_FLOAT_VEC2                  0x8B50
#define GL_FLOAT_VEC3                  0x8B51
#define GL_FLOAT_VEC4                  0x8B52
#define GL_FLOAT_MAT4                  0x8B5C
#define GL_COMPILE_STATUS              0x8B81
#define GL_LINK_STATUS                 0x8B82
#define GL_INFO_LOG_LENGTH             0x8B84
#define GL_ACTIVE_UNIFORMS             0x8B86
#define GL_FRAMEBUFFER                 0x8D40
#define GL_RENDERBUFFER                0x8D41
#define GL_FRAMEBUFFER_COMPLETE        0x8CD5
#define GL_FRAMEBUFFER_BINDING         0x8CA6
#define GL_COLOR_ATTACHMENT0           0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT    0x821A

// ---- Function list: X(returnType, name, (params)) ---------------------------
#define BRICK_GL_FUNCTIONS(X) \
    X(void,          glViewport,              (GLint x, GLint y, GLsizei w, GLsizei h)) \
    X(void,          glClear,                 (GLbitfield mask)) \
    X(void,          glClearColor,            (GLfloat r, GLfloat g, GLfloat b, GLfloat a)) \
    X(void,          glEnable,                (GLenum cap)) \
    X(void,          glDisable,               (GLenum cap)) \
    X(void,          glDepthFunc,             (GLenum func)) \
    X(void,          glDepthMask,             (GLboolean flag)) \
    X(void,          glBlendFunc,             (GLenum s, GLenum d)) \
    X(void,          glCullFace,              (GLenum mode)) \
    X(void,          glPolygonMode,           (GLenum face, GLenum mode)) \
    X(void,          glLineWidth,             (GLfloat w)) \
    X(GLenum,        glGetError,              (void)) \
    X(void,          glGetFloatv,             (GLenum pname, GLfloat* data)) \
    X(void,          glTexParameterf,         (GLenum target, GLenum pname, GLfloat value)) \
    X(const GLubyte*,glGetString,             (GLenum name)) \
    X(void,          glGetIntegerv,           (GLenum pname, GLint* data)) \
    X(void,          glGetTexLevelParameteriv,(GLenum target, GLint level, GLenum pname, GLint* params)) \
    X(void,          glReadPixels,            (GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, void* p)) \
    X(void,          glGenBuffers,            (GLsizei n, GLuint* b)) \
    X(void,          glDeleteBuffers,         (GLsizei n, const GLuint* b)) \
    X(void,          glBindBuffer,            (GLenum target, GLuint b)) \
    X(void,          glBufferData,            (GLenum target, GLsizeiptr size, const void* data, GLenum usage)) \
    X(void,          glGenVertexArrays,       (GLsizei n, GLuint* a)) \
    X(void,          glDeleteVertexArrays,    (GLsizei n, const GLuint* a)) \
    X(void,          glBindVertexArray,       (GLuint a)) \
    X(void,          glEnableVertexAttribArray,(GLuint i)) \
    X(void,          glVertexAttribPointer,   (GLuint i, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void* p)) \
    X(void,          glDrawArrays,            (GLenum mode, GLint first, GLsizei count)) \
    X(void,          glDrawElements,          (GLenum mode, GLsizei count, GLenum type, const void* idx)) \
    X(GLuint,        glCreateShader,          (GLenum type)) \
    X(void,          glDeleteShader,          (GLuint s)) \
    X(void,          glShaderSource,          (GLuint s, GLsizei n, const GLchar* const* str, const GLint* len)) \
    X(void,          glCompileShader,         (GLuint s)) \
    X(void,          glGetShaderiv,           (GLuint s, GLenum p, GLint* v)) \
    X(void,          glGetShaderInfoLog,      (GLuint s, GLsizei max, GLsizei* len, GLchar* log)) \
    X(GLuint,        glCreateProgram,         (void)) \
    X(void,          glDeleteProgram,         (GLuint p)) \
    X(void,          glAttachShader,          (GLuint p, GLuint s)) \
    X(void,          glLinkProgram,           (GLuint p)) \
    X(void,          glUseProgram,            (GLuint p)) \
    X(void,          glGetProgramiv,          (GLuint p, GLenum n, GLint* v)) \
    X(void,          glGetProgramInfoLog,     (GLuint p, GLsizei max, GLsizei* len, GLchar* log)) \
    X(void,          glGetActiveUniform,      (GLuint p, GLuint i, GLsizei max, GLsizei* len, GLint* size, GLenum* type, GLchar* name)) \
    X(GLint,         glGetUniformLocation,    (GLuint p, const GLchar* name)) \
    X(void,          glGetUniformfv,          (GLuint p, GLint l, GLfloat* v)) \
    X(void,          glUniform1i,             (GLint l, GLint v)) \
    X(void,          glUniform1f,             (GLint l, GLfloat v)) \
    X(void,          glUniform2f,             (GLint l, GLfloat x, GLfloat y)) \
    X(void,          glUniform3f,             (GLint l, GLfloat x, GLfloat y, GLfloat z)) \
    X(void,          glUniform4f,             (GLint l, GLfloat x, GLfloat y, GLfloat z, GLfloat w)) \
    X(void,          glUniformMatrix4fv,      (GLint l, GLsizei n, GLboolean t, const GLfloat* v)) \
    X(void,          glGenTextures,           (GLsizei n, GLuint* t)) \
    X(void,          glDeleteTextures,        (GLsizei n, const GLuint* t)) \
    X(void,          glBindTexture,           (GLenum target, GLuint t)) \
    X(void,          glTexImage2D,            (GLenum t, GLint lvl, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum type, const void* p)) \
    X(void,          glTexParameteri,         (GLenum t, GLenum p, GLint v)) \
    X(void,          glTexSubImage2D,         (GLenum t, GLint lvl, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum type, const void* p)) \
    X(void,          glActiveTexture,         (GLenum unit)) \
    X(void,          glGenerateMipmap,        (GLenum target)) \
    X(void,          glTexParameterfv,        (GLenum t, GLenum p, const GLfloat* v)) \
    X(void,          glPixelStorei,           (GLenum p, GLint v)) \
    X(void,          glDrawBuffer,            (GLenum buf)) \
    X(void,          glReadBuffer,            (GLenum buf)) \
    X(GLuint,        glGetUniformBlockIndex,  (GLuint program, const GLchar* name)) \
    X(void,          glUniformBlockBinding,   (GLuint program, GLuint block, GLuint binding)) \
    X(void,          glBindBufferBase,        (GLenum target, GLuint index, GLuint buffer)) \
    X(void,          glBufferSubData,         (GLenum target, GLintptr offset, GLsizeiptr size, const void* data)) \
    X(const GLubyte*,glGetStringi,            (GLenum name, GLuint index)) \
    X(void,          glGetUniformIndices,     (GLuint program, GLsizei count, const GLchar* const* names, GLuint* indices)) \
    X(void,          glGetActiveUniformsiv,   (GLuint program, GLsizei count, const GLuint* indices, GLenum pname, GLint* params)) \
    X(void,          glBlitFramebuffer,       (GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, GLbitfield mask, GLenum filter)) \
    X(void,          glGenFramebuffers,       (GLsizei n, GLuint* f)) \
    X(void,          glDeleteFramebuffers,    (GLsizei n, const GLuint* f)) \
    X(void,          glBindFramebuffer,       (GLenum target, GLuint f)) \
    X(void,          glFramebufferTexture2D,  (GLenum target, GLenum att, GLenum tt, GLuint t, GLint lvl)) \
    X(GLenum,        glCheckFramebufferStatus,(GLenum target)) \
    X(void,          glGenRenderbuffers,      (GLsizei n, GLuint* r)) \
    X(void,          glDeleteRenderbuffers,   (GLsizei n, const GLuint* r)) \
    X(void,          glBindRenderbuffer,      (GLenum target, GLuint r)) \
    X(void,          glRenderbufferStorage,   (GLenum target, GLenum fmt, GLsizei w, GLsizei h)) \
    X(void,          glFramebufferRenderbuffer,(GLenum target, GLenum att, GLenum rt, GLuint r))

// Declare one function pointer per GL function, named brickgl_<name>,
// and #define the normal name to it so code can just call glClear(...).
// ---- Newer functions: only there when the GPU / driver supports them (null otherwise).
// GpuCaps (Graphics/GpuCaps.h) says which ones you can use.
typedef void (BRICK_GLAPI *GLDEBUGPROC)(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* message, const void* user);
#define BRICK_GL_OPTIONAL_FUNCTIONS(X) \
    X(void, glDebugMessageCallback, (GLDEBUGPROC callback, const void* user)) \
    X(void, glDebugMessageControl,  (GLenum source, GLenum type, GLenum severity, GLsizei count, const GLuint* ids, GLboolean enabled)) \
    X(void, glGetProgramBinary,     (GLuint program, GLsizei bufSize, GLsizei* length, GLenum* format, void* binary)) \
    X(void, glProgramBinary,        (GLuint program, GLenum format, const void* binary, GLsizei length)) \
    X(void, glProgramParameteri,    (GLuint program, GLenum pname, GLint value)) \
    X(void, glTexStorage2D,         (GLenum target, GLsizei levels, GLenum format, GLsizei width, GLsizei height))

#define BRICK_GL_DECLARE(ret, name, args) \
    typedef ret (BRICK_GLAPI *PFN_brick_##name) args; \
    extern PFN_brick_##name brickgl_##name;
BRICK_GL_FUNCTIONS(BRICK_GL_DECLARE)
BRICK_GL_OPTIONAL_FUNCTIONS(BRICK_GL_DECLARE)
#undef BRICK_GL_DECLARE

#define glViewport               brickgl_glViewport
#define glClear                  brickgl_glClear
#define glClearColor             brickgl_glClearColor
#define glEnable                 brickgl_glEnable
#define glDisable                brickgl_glDisable
#define glDepthFunc              brickgl_glDepthFunc
#define glDepthMask              brickgl_glDepthMask
#define glBlendFunc              brickgl_glBlendFunc
#define glCullFace               brickgl_glCullFace
#define glPolygonMode            brickgl_glPolygonMode
#define glLineWidth              brickgl_glLineWidth
#define glGetError               brickgl_glGetError
#define glGetFloatv              brickgl_glGetFloatv
#define glTexParameterf          brickgl_glTexParameterf
#define glGetString              brickgl_glGetString
#define glGetIntegerv            brickgl_glGetIntegerv
#define glGetTexLevelParameteriv brickgl_glGetTexLevelParameteriv
#define glReadPixels             brickgl_glReadPixels
#define glGenBuffers             brickgl_glGenBuffers
#define glDeleteBuffers          brickgl_glDeleteBuffers
#define glBindBuffer             brickgl_glBindBuffer
#define glBufferData             brickgl_glBufferData
#define glGenVertexArrays        brickgl_glGenVertexArrays
#define glDeleteVertexArrays     brickgl_glDeleteVertexArrays
#define glBindVertexArray        brickgl_glBindVertexArray
#define glEnableVertexAttribArray brickgl_glEnableVertexAttribArray
#define glVertexAttribPointer    brickgl_glVertexAttribPointer
#define glDrawArrays             brickgl_glDrawArrays
#define glDrawElements           brickgl_glDrawElements
#define glCreateShader           brickgl_glCreateShader
#define glDeleteShader           brickgl_glDeleteShader
#define glShaderSource           brickgl_glShaderSource
#define glCompileShader          brickgl_glCompileShader
#define glGetShaderiv            brickgl_glGetShaderiv
#define glGetShaderInfoLog       brickgl_glGetShaderInfoLog
#define glCreateProgram          brickgl_glCreateProgram
#define glDeleteProgram          brickgl_glDeleteProgram
#define glAttachShader           brickgl_glAttachShader
#define glLinkProgram            brickgl_glLinkProgram
#define glUseProgram             brickgl_glUseProgram
#define glGetProgramiv           brickgl_glGetProgramiv
#define glGetProgramInfoLog      brickgl_glGetProgramInfoLog
#define glGetActiveUniform       brickgl_glGetActiveUniform
#define glGetUniformLocation     brickgl_glGetUniformLocation
#define glGetUniformfv           brickgl_glGetUniformfv
#define glUniform1i              brickgl_glUniform1i
#define glUniform1f              brickgl_glUniform1f
#define glUniform2f              brickgl_glUniform2f
#define glUniform3f              brickgl_glUniform3f
#define glUniform4f              brickgl_glUniform4f
#define glUniformMatrix4fv       brickgl_glUniformMatrix4fv
#define glGenTextures            brickgl_glGenTextures
#define glDeleteTextures         brickgl_glDeleteTextures
#define glBindTexture            brickgl_glBindTexture
#define glTexImage2D             brickgl_glTexImage2D
#define glTexParameteri          brickgl_glTexParameteri
#define glTexSubImage2D          brickgl_glTexSubImage2D
#define glActiveTexture          brickgl_glActiveTexture
#define glGenerateMipmap         brickgl_glGenerateMipmap
#define glTexParameterfv         brickgl_glTexParameterfv
#define glPixelStorei            brickgl_glPixelStorei
#define glDrawBuffer             brickgl_glDrawBuffer
#define glReadBuffer             brickgl_glReadBuffer
#define glBlitFramebuffer        brickgl_glBlitFramebuffer
#define glGetUniformBlockIndex   brickgl_glGetUniformBlockIndex
#define glUniformBlockBinding    brickgl_glUniformBlockBinding
#define glBindBufferBase         brickgl_glBindBufferBase
#define glBufferSubData          brickgl_glBufferSubData
#define glGetStringi             brickgl_glGetStringi
#define glGetUniformIndices      brickgl_glGetUniformIndices
#define glGetActiveUniformsiv    brickgl_glGetActiveUniformsiv
#define glDebugMessageCallback   brickgl_glDebugMessageCallback
#define glDebugMessageControl    brickgl_glDebugMessageControl
#define glGetProgramBinary       brickgl_glGetProgramBinary
#define glProgramBinary          brickgl_glProgramBinary
#define glProgramParameteri      brickgl_glProgramParameteri
#define glTexStorage2D           brickgl_glTexStorage2D
#define glGenFramebuffers        brickgl_glGenFramebuffers
#define glDeleteFramebuffers     brickgl_glDeleteFramebuffers
#define glBindFramebuffer        brickgl_glBindFramebuffer
#define glFramebufferTexture2D   brickgl_glFramebufferTexture2D
#define glCheckFramebufferStatus brickgl_glCheckFramebufferStatus
#define glGenRenderbuffers       brickgl_glGenRenderbuffers
#define glDeleteRenderbuffers    brickgl_glDeleteRenderbuffers
#define glBindRenderbuffer       brickgl_glBindRenderbuffer
#define glRenderbufferStorage    brickgl_glRenderbufferStorage
#define glFramebufferRenderbuffer brickgl_glFramebufferRenderbuffer

namespace BE {
    typedef void* (*GLGetProcFn)(const char* name);
    // Loads every function. Returns false (and logs which one) if any is missing.
    bool LoadOpenGL(GLGetProcFn getProc);
}
