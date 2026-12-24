// Png.h - writes the engine's icon as a .png (an AppImage's icon, the Linux app menu's)
#pragma once
#include <algorithm>
#include <string>

namespace BE {

// A PNG of RGBA pixels (stored, not compressed - it's for the small icons)
inline std::string MakePng(const unsigned char* rgba, int w, int h)
{
    auto crc = [](const std::string& d) {
        unsigned c = 0xFFFFFFFFu;
        for (unsigned char b : d) { c ^= b; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
        return c ^ 0xFFFFFFFFu;
    };
    auto be32 = [](unsigned v) { std::string r(4, 0); for (int i = 0; i < 4; ++i) r[i] = (char)(v >> (24 - 8 * i)); return r; };
    auto chunk = [&](const char* type, const std::string& data) {
        std::string td = std::string(type, 4) + data;
        return be32((unsigned)data.size()) + td + be32(crc(td));
    };
    std::string raw;
    for (int y = 0; y < h; ++y) { raw += '\0'; raw.append((const char*)rgba + (size_t)y * w * 4, (size_t)w * 4); }
    std::string z = "\x78\x01";                         // zlib header, stored blocks
    unsigned a = 1, b = 0;
    for (unsigned char c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    for (size_t p = 0; p < raw.size(); p += 65535) {
        size_t n = std::min<size_t>(65535, raw.size() - p);
        z += (char)(p + n >= raw.size() ? 1 : 0);
        z += (char)(n & 0xFF); z += (char)(n >> 8); z += (char)(~n & 0xFF); z += (char)((~n >> 8) & 0xFF);
        z.append(raw, p, n);
    }
    z += be32((b << 16) | a);
    std::string ihdr = be32(w) + be32(h) + std::string("\x08\x06\x00\x00\x00", 5);
    return std::string("\x89PNG\r\n\x1a\n", 8) + chunk("IHDR", ihdr) + chunk("IDAT", z) + chunk("IEND", "");
}

} // namespace BE
