// =============================================================================
//  ImportSettings.h  -  per-file settings, like Unity's import settings.
//
//  Click a file in the Project panel: the Inspector shows its settings. They are
//  saved next to the file as  <file>.meta  (small JSON), and the engine uses them
//  when it loads the file. Change one and the file reloads right away.
//
//    images   filter, wrap, mipmaps, max size, compression
//    models   import scale, up axis
//    sounds / videos   see the Media section (Animated Texture, Sound)
// =============================================================================
#pragma once
#include "Core/Reflect.h"
#include "Core/Files.h"
#include "Core/JsonReflect.h"
#include <sstream>
#include <string>
#include <fstream>
#include <filesystem>

namespace BE {

namespace AssetMeta {
    inline std::string PathFor(const std::string& asset) { return asset + ".meta"; }

    // Reads <asset>.meta into the settings (keeps the defaults if there's none)
    template<class T> T Load(const std::string& asset)
    {
        T settings;
        std::string inText_;   // the game archive first (built games), then the disk
        bool inFound_ = Files::ReadAll(PathFor(asset), inText_);
        std::istringstream in(inText_);
        if (!inFound_) return settings;
        try { Json j = Json::parse(in); JsonReader r(j); settings.Reflect(r); } catch (...) {}
        return settings;
    }

    template<class T> bool Save(const std::string& asset, T& settings)
    {
        Json j = Json::object();
        JsonWriter w(j);
        settings.Reflect(w);
        j["importer"] = T::Kind();
        std::ofstream out(PathFor(asset));
        if (!out) return false;
        out << j.dump(2) << "\n";
        return true;
    }

    inline std::filesystem::file_time_type Time(const std::string& asset)
    {
        std::error_code ec;
        auto t = std::filesystem::last_write_time(PathFor(asset), ec);
        return ec ? std::filesystem::file_time_type::min() : t;
    }
}

struct TextureImport {
    static const char* Kind() { return "Texture"; }
    enum Filter { Smooth = 0, PixelArt = 1 };
    enum Wrap { Repeat = 0, Clamp = 1, Mirror = 2 };
    enum Compression { None = 0, Compressed = 1, SixteenBit = 2 };
    int  filter = Smooth;
    int  wrap = Repeat;
    bool mipmaps = true;
    int  maxSize = 0;              // index into MaxSizes(): 0 = full size
    int  compression = None;
    bool flipVertically = true;    // images are stored top-down, OpenGL reads bottom-up

    static int MaxSizeValue(int index) { static const int s[] = { 0, 8192, 4096, 2048, 1024, 512, 256, 128, 64, 32 }; return s[index < 0 || index > 9 ? 0 : index]; }

    void Reflect(Reflector& r)
    {
        r.Enum("Filter", filter, { "Smooth", "Pixel Art (sharp pixels)" });
        r.Enum("Wrap", wrap, { "Repeat", "Clamp", "Mirror" });
        r.Field("Mipmaps", mipmaps, Tooltip("Smaller copies for far away surfaces: less shimmering, a bit more memory"));
        r.Enum("Max Size", maxSize, { "Full size", "8192", "4096", "2048", "1024", "512", "256", "128", "64", "32" });
        r.Enum("Compression", compression, { "None (best quality)", "Compressed (about 4x smaller)", "16-bit (2x smaller, some banding)" });
        r.Field("Flip Vertically", flipVertically);
    }
};

struct ModelImport {
    static const char* Kind() { return "Model"; }
    float scale = 1.0f;
    int   upAxis = 0;              // 0 = Y up, 1 = Z up (Blender/3ds Max exports)
    bool  flipWinding = false;     // faces show inside out? tick this

    void Reflect(Reflector& r)
    {
        r.Field("Import Scale", scale, Tooltip("1 = the file's units are meters. 0.01 for centimeters"));
        r.Enum("Up Axis", upAxis, { "Y up", "Z up" });
        r.Field("Flip Faces", flipWinding, Tooltip("Tick if the model looks inside out"));
    }
};

struct AudioImport {
    static const char* Kind() { return "Audio"; }
    int   loadType = 0;            // 0 = decode into memory (short sounds), 1 = stream from disk (music)
    float volume = 1.0f;

    void Reflect(Reflector& r)
    {
        r.Enum("Load Type", loadType, { "Into Memory (short sounds)", "Stream From Disk (music, long sounds)" });
        r.Field("Volume", volume, Range(0.0f, 2.0f));
    }
};

} // namespace BE
