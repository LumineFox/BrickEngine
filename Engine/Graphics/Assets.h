// =============================================================================
//  Assets.h  -  Loads and caches shaders and meshes by path, and hot-reloads
//  .glsl files when you save them (no editor restart needed).
// =============================================================================
#pragma once
#include <cstdint>
#include "Graphics/Shader.h"
#include "Graphics/Mesh.h"
#include "Graphics/SkinmeshFoundation.h"
#include "Graphics/Texture.h"
#include "Graphics/StreamTexture.h"
#include <string>

namespace BE {

class Assets {
public:
    static constexpr const char* DefaultShader = "Shaders/Cornerstone.glsl";

    // never null: magenta error shader on failure.
    // skinned = the BE_SKINNED variant (used by Skinmesh)
    static Shader* GetShader(const std::string& path, bool skinned = false);
    static Texture* GetTexture(const std::string& path);   // null if the image can't be loaded
    static StreamTexture* GetStreamTexture(const std::string& stexPath);   // .stex (null if missing)
    // Binds an image file OR a .stex to a texture unit. False if it can't be loaded.
    static bool BindTexture(const std::string& path, int unit);
    static unsigned int TextureId(const std::string& path);   // for previews (0 if none)
    static bool IsStreamTexture(const std::string& path);
    static Mesh*   GetMesh(const std::string& path);     // .obj / .fbx / builtin:*  (null if it can't be loaded)
    static SkinmeshFoundation* GetFoundation(const std::string& sfPath);   // .sf (null if it can't be loaded)
    static Shader* ErrorShader();

    static void Reload(const std::string& path);   // forget a loaded file: it's loaded again (new settings) next time
    static void CheckForChanges();   // call about once per second (reloads changed .glsl / .sf / .fbx)
    static void Shutdown();          // before the OpenGL context is destroyed
    // Changes whenever loaded assets may have been dropped (a model reloaded, everything shut down):
    // code that keeps a Mesh* / Shader* looks it up again when this changed.
    static uint64_t Generation();
};

} // namespace BE
