#include "Graphics/Texture.h"
#include "Core/Files.h"
#include <climits>
#include "Graphics/GL.h"
#include "Core/Log.h"
#include "Graphics/ImportSettings.h"
#include "Graphics/GpuCaps.h"
#include <cmath>
#include <memory>
#include <vector>
#include <algorithm>
#include <cctype>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_MAX_DIMENSIONS (1 << 15)        // refuse images claiming more than 32768 pixels a side
#define STBI_FAILURE_USERMSG
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "stb/stb_image.h"
#pragma GCC diagnostic pop

namespace BE {

Texture::~Texture() { if (m_id) glDeleteTextures(1, &m_id); }

const char* Texture::ImageExtensions()
{
    return ".png;.jpg;.jpeg;.tga;.bmp;.psd;.gif;.hdr;.pic;.pnm;.ppm;.pgm;.PNG;.JPG;.JPEG;.TGA;.BMP";
}

bool Texture::IsImageFile(const std::string& p)
{
    std::string ext = std::filesystem::path(p).extension().string();
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    static const char* exts[] = { ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd", ".gif", ".hdr", ".pic", ".pnm", ".ppm", ".pgm" };
    for (const char* e : exts) if (ext == e) return true;
    return false;
}

// Halves an RGBA image (2x2 average) - used for Max Size
static std::vector<unsigned char> Halve(const unsigned char* src, int w, int h, int& nw, int& nh)
{
    nw = std::max(1, w / 2); nh = std::max(1, h / 2);
    std::vector<unsigned char> out((size_t)nw * nh * 4);
    for (int y = 0; y < nh; ++y)
        for (int x = 0; x < nw; ++x)
            for (int c = 0; c < 4; ++c) {
                int x0 = std::min(x * 2, w - 1), x1 = std::min(x * 2 + 1, w - 1);
                int y0 = std::min(y * 2, h - 1), y1 = std::min(y * 2 + 1, h - 1);
                int s = src[((size_t)y0 * w + x0) * 4 + c] + src[((size_t)y0 * w + x1) * 4 + c] +
                        src[((size_t)y1 * w + x0) * 4 + c] + src[((size_t)y1 * w + x1) * 4 + c];
                out[((size_t)y * nw + x) * 4 + c] = (unsigned char)((s + 2) / 4);
            }
    return out;
}

bool Texture::Load(const std::string& file)
{
    path = file;
    std::error_code ec;
    m_time = std::filesystem::last_write_time(file, ec);
    m_metaTime = AssetMeta::Time(file);
    TextureImport imp = AssetMeta::Load<TextureImport>(file);

    int w = 0, h = 0, channels = 0;
    stbi_set_flip_vertically_on_load(imp.flipVertically ? 1 : 0);   // OpenGL's UV (0,0) is bottom-left
    std::string bytes;                                                // from the game archive or the disk
    unsigned char* pixels = Files::ReadAll(file, bytes) && bytes.size() <= (size_t)INT_MAX
        ? stbi_load_from_memory((const stbi_uc*)bytes.data(), (int)bytes.size(), &w, &h, &channels, 4) : nullptr;
    if (!pixels) {
        Log::Error("Could not load image %s: %s", file.c_str(), stbi_failure_reason());
        return false;
    }
    sourceWidth = w; sourceHeight = h;

    // Max Size: halve until it fits
    std::vector<unsigned char> resized;
    const unsigned char* data = pixels;
    int limit = TextureImport::MaxSizeValue(imp.maxSize);
    while (limit > 0 && (w > limit || h > limit)) {
        int nw, nh;
        resized = Halve(data, w, h, nw, nh);
        data = resized.data(); w = nw; h = nh;
    }

    GLint format = imp.compression == TextureImport::Compressed ? GL_COMPRESSED_RGBA :
                   imp.compression == TextureImport::SixteenBit ? GL_RGBA4 : GL_RGBA8;
    const GpuCaps& gpu = GpuCaps::Get();
    bool fixedSize = gpu.textureStorage && format != GL_COMPRESSED_RGBA;   // glTexStorage needs a sized format
    if (m_id) { glDeleteTextures(1, &m_id); m_id = 0; }                    // reload: a fresh texture (fixed-size ones can't be resized)
    if (!m_id) glGenTextures(1, &m_id);
    glBindTexture(GL_TEXTURE_2D, m_id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (fixedSize) {                                                       // OpenGL 4.2+: allocate once, then fill
        int levels = imp.mipmaps ? (int)std::floor(std::log2((float)std::max(w, h))) + 1 : 1;
        glTexStorage2D(GL_TEXTURE_2D, levels, (GLenum)format, w, h);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, data);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    }
    if (imp.mipmaps) glGenerateMipmap(GL_TEXTURE_2D);
    bool sharp = imp.filter == TextureImport::PixelArt;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, imp.mipmaps ? (sharp ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR)
                                                                     : (sharp ? GL_NEAREST : GL_LINEAR));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, sharp ? GL_NEAREST : GL_LINEAR);
    if (gpu.anisotropic && imp.mipmaps && !sharp)                          // OpenGL 4.6 / extension: sharp at shallow angles
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, gpu.maxAnisotropy);
    GLint wrap = imp.wrap == TextureImport::Clamp ? GL_CLAMP_TO_EDGE : imp.wrap == TextureImport::Mirror ? GL_MIRRORED_REPEAT : GL_REPEAT;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    // how much GPU memory it really takes (the driver decides the compressed size)
    GLint isCompressed = 0, compressedSize = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_COMPRESSED, &isCompressed);
    if (isCompressed) glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_COMPRESSED_IMAGE_SIZE, &compressedSize);
    compressed = isCompressed != 0;
    size_t base = compressed ? (size_t)compressedSize : (size_t)w * h * (imp.compression == TextureImport::SixteenBit ? 2 : 4);
    gpuBytes = imp.mipmaps ? base * 4 / 3 : base;
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(pixels);
    width = w; height = h;
    Log::Info("Loaded texture %s (%dx%d%s)", file.c_str(), w, h, compressed ? ", compressed" : "");
    return true;
}

bool Texture::FileChanged() const
{
    if (path.empty()) return false;
    std::error_code ec;
    auto t = std::filesystem::last_write_time(path, ec);
    return (!ec && t != m_time) || AssetMeta::Time(path) != m_metaTime;   // the file or its settings changed
}

void Texture::Bind(int unit) const
{
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, m_id);
}

void Texture::CreateSolid(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    unsigned char px[4] = { r, g, b, a };
    glGenTextures(1, &m_id);
    glBindTexture(GL_TEXTURE_2D, m_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    width = height = 1;
}

static std::unique_ptr<Texture> g_white, g_black, g_flatNormal, g_softParticle;

Texture* Texture::SoftParticle()
{
    if (g_softParticle) return g_softParticle.get();
    const int N = 64;
    std::vector<unsigned char> px((size_t)N * N * 4);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float dx = (x + 0.5f) / N * 2.0f - 1.0f, dy = (y + 0.5f) / N * 2.0f - 1.0f;
            float d = std::min(1.0f, std::sqrt(dx * dx + dy * dy));
            float a = (1.0f - d * d) * (1.0f - d * d);              // smooth falloff to the edge
            unsigned char* p = &px[((size_t)y * N + x) * 4];
            p[0] = p[1] = p[2] = 255; p[3] = (unsigned char)std::lround(a * 255.0f);
        }
    g_softParticle.reset(new Texture());
    Texture& t = *g_softParticle;
    glGenTextures(1, &t.m_id);
    glBindTexture(GL_TEXTURE_2D, t.m_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    t.width = t.height = N;
    return g_softParticle.get();
}

Texture* Texture::White()      { if (!g_white)      { g_white.reset(new Texture());      g_white->CreateSolid(255, 255, 255, 255); } return g_white.get(); }
Texture* Texture::Black()      { if (!g_black)      { g_black.reset(new Texture());      g_black->CreateSolid(0, 0, 0, 255); }       return g_black.get(); }
Texture* Texture::FlatNormal() { if (!g_flatNormal) { g_flatNormal.reset(new Texture()); g_flatNormal->CreateSolid(128, 128, 255, 255); } return g_flatNormal.get(); }
void Texture::ShutdownDefaults() { g_white.reset(); g_black.reset(); g_flatNormal.reset(); g_softParticle.reset(); }

} // namespace BE
