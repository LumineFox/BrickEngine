// =============================================================================
//  Texture.h  -  Images on the GPU (for shader sampler2D uniforms).
//  Loads PNG, JPG, TGA, BMP, PSD, GIF (first frame), HDR, PIC and PNM via
//  stb_image, using the file's import settings (<image>.meta, see ImportSettings.h):
//  filter, wrap, mipmaps, max size and compression.
// =============================================================================
#pragma once
#include <string>
#include <filesystem>

namespace BE {

class Texture {
public:
    ~Texture();
    bool Load(const std::string& path);
    bool Reload() { return Load(path); }
    bool FileChanged() const;
    void Bind(int unit) const;

    unsigned int Id() const { return m_id; }
    int width = 0, height = 0;               // on the GPU (after Max Size)
    int sourceWidth = 0, sourceHeight = 0;   // in the file
    size_t gpuBytes = 0;                     // memory it uses on the GPU (estimate incl. mipmaps)
    bool   compressed = false;
    std::string path;

    // 1x1 fallbacks used when a texture slot is empty
    static Texture* White();
    static Texture* Black();
    static Texture* FlatNormal();   // (0.5, 0.5, 1) = "no bumps"
    static Texture* SoftParticle(); // a soft white dot: empty particle texture slots use it
    static void ShutdownDefaults();

    static bool IsImageFile(const std::string& path);
    static const char* ImageExtensions();   // ".png;.jpg;..." for file pickers

private:
    void CreateSolid(unsigned char r, unsigned char g, unsigned char b, unsigned char a);
    unsigned int m_id = 0;
    std::filesystem::file_time_type m_time {}, m_metaTime {};
};

} // namespace BE
