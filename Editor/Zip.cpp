// Zip files: writing a folder into a .zip (deflate, fixed Huffman codes + LZ77; any unzip / Windows Explorer opens
// it), reading one file out of a .zip, and unpacking one. Used by the Build window (game packages) and templates.
#include "Zip.h"
#include "Android/AndroidSdk.h"
#include "Core/Files.h"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <vector>
#include <ctime>
#include <cstdlib>
#include <cstdint>

extern "C" char* stbi_zlib_decode_noheader_malloc(const char* buffer, int len, int* outlen);   // stb_image's inflate

namespace fs = std::filesystem;

namespace BE {
namespace Zip {

unsigned Crc32(const std::string& d)
{
    static unsigned table[256];
    static bool ready = false;
    if (!ready) {
        for (unsigned i = 0; i < 256; ++i) { unsigned c = i; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); table[i] = c; }
        ready = true;
    }
    unsigned c = 0xFFFFFFFFu;
    for (unsigned char b : d) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

std::string Deflate(const std::string& in)
{
    std::string out;
    out.reserve(in.size() / 2);
    unsigned long long bits = 0; int count = 0;
    auto put = [&](unsigned v, int n) {                // n bits of v, LSB first
        bits |= (unsigned long long)v << count; count += n;
        while (count >= 8) { out += (char)(bits & 0xFF); bits >>= 8; count -= 8; }
    };
    auto putCode = [&](unsigned code, int n) {          // Huffman codes go MSB first
        unsigned r = 0;
        for (int i = 0; i < n; ++i) r |= ((code >> i) & 1u) << (n - 1 - i);
        put(r, n);
    };
    auto lit = [&](unsigned v) {
        if (v < 144) putCode(0x30 + v, 8);
        else if (v < 256) putCode(0x190 + v - 144, 9);
        else if (v < 280) putCode(v - 256, 7);
        else putCode(0xC0 + v - 280, 8);
    };
    static const unsigned short lenBase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const unsigned char  lenExtra[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const unsigned short distBase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const unsigned char  distExtra[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    put(1, 1); put(1, 2);                              // the last block, fixed codes
    const size_t n = in.size(), window = 32768;
    const unsigned char* d = (const unsigned char*)in.data();
    std::vector<int> head(1 << 16, -1), prev(window, -1);
    auto hash = [&](size_t i) { return (unsigned)(((d[i] << 8) ^ (d[i + 1] << 4) ^ d[i + 2]) & 0xFFFF); };
    auto insert = [&](size_t i) { if (i + 2 < n) { unsigned h = hash(i); prev[i % window] = head[h]; head[h] = (int)i; } };
    size_t i = 0;
    while (i < n) {
        int bestLen = 0, bestDist = 0;
        if (i + 2 < n) {
            int cand = head[hash(i)], chain = 48;
            size_t maxLen = std::min<size_t>(258, n - i);
            while (cand >= 0 && i - (size_t)cand < window && chain-- > 0) {
                size_t l = 0;
                while (l < maxLen && d[cand + l] == d[i + l]) ++l;
                if ((int)l > bestLen) { bestLen = (int)l; bestDist = (int)(i - cand); if (l == maxLen) break; }
                int nx = prev[cand % window];
                if (nx >= cand) break;                     // the slot was reused by a newer position
                cand = nx;
            }
        }
        if (bestLen >= 3) {
            int c = 0; while (c < 28 && lenBase[c + 1] <= bestLen) ++c;
            lit(257 + c); put(bestLen - lenBase[c], lenExtra[c]);
            int dc = 0; while (dc < 29 && distBase[dc + 1] <= bestDist) ++dc;
            putCode(dc, 5); put(bestDist - distBase[dc], distExtra[dc]);
            for (int k = 0; k < bestLen; ++k) insert(i + k);
            i += bestLen;
        } else { lit(d[i]); insert(i); ++i; }
    }
    lit(256);
    if (count > 0) out += (char)(bits & 0xFF);
    return out;
}

bool WriteFolder(const std::string& folder, const std::string& root, const std::string& zipPath, std::string& error,
                 const std::function<bool(const std::string&)>& skip,
                 const std::vector<std::pair<std::string, std::string>>& extra)
{
    auto le16 = [](unsigned v) { std::string r(2, 0); r[0] = (char)v; r[1] = (char)(v >> 8); return r; };
    auto le32 = [](unsigned v) { std::string r(4, 0); for (int k = 0; k < 4; ++k) r[k] = (char)(v >> (8 * k)); return r; };
    std::time_t now = std::time(nullptr);
    std::tm tmv {};
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    unsigned dosTime = (tmv.tm_hour << 11) | (tmv.tm_min << 5) | (tmv.tm_sec / 2);
    unsigned dosDate = ((tmv.tm_year - 80) << 9) | ((tmv.tm_mon + 1) << 5) | tmv.tm_mday;
    std::string zip, central;
    unsigned entries = 0;
    std::error_code ec;
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(folder, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (skip) {
            std::string rel = fs::relative(it->path(), folder, ec).generic_string();
            if (skip(it->is_directory(ec) ? rel + "/" : rel)) {
                if (it->is_directory(ec)) it.disable_recursion_pending();   // the whole folder stays out
                continue;
            }
        }
        if (!it->is_regular_file(ec)) continue;
        std::string ext = it->path().extension().string();
        if (!skip && (ext == ".zip" || ext == ".AppImage")) continue;   // earlier packages in the same folder
        files.push_back(it->path());
    }
    std::sort(files.begin(), files.end());
    auto add = [&](const std::string& name, const std::string& data, bool exec) {
        std::string packed = Deflate(data);
        unsigned method = 8;
        if (packed.size() >= data.size()) { packed = data; method = 0; }
        if (zip.size() + packed.size() > 0xF0000000ull) { error = "too big for a .zip (over 4 GB)"; return false; }
        unsigned crc = Crc32(data), offset = (unsigned)zip.size();
        std::string common = le16(20) + le16(0x0800) + le16(method) + le16(dosTime) + le16(dosDate) + le32(crc) +
                             le32((unsigned)packed.size()) + le32((unsigned)data.size()) + le16((unsigned)name.size()) + le16(0);
        zip += le32(0x04034b50) + common + name + packed;
        central += le32(0x02014b50) + le16((3 << 8) | 20) + common + le16(0) + le16(0) + le16(0) +
                   le32((exec ? 0100755u : 0100644u) << 16) + le32(offset) + name;
        ++entries;
        return true;
    };
    for (auto& f : files) {
        std::string data;
        if (!Files::ReadAll(f.string(), data)) { error = "can't read " + f.string(); return false; }
        std::string name = (root.empty() ? "" : root + "/") + fs::relative(f, folder, ec).generic_string();
        bool exec = (fs::status(f, ec).permissions() & fs::perms::owner_exec) != fs::perms::none;
        if (!add(name, data, exec)) return false;
    }
    for (auto& e : extra)
        if (!add((root.empty() ? "" : root + "/") + e.first, e.second, false)) return false;
    unsigned cdOffset = (unsigned)zip.size();
    zip += central + le32(0x06054b50) + le16(0) + le16(0) + le16(entries) + le16(entries) +
           le32((unsigned)central.size()) + le32(cdOffset) + le16(0);
    if (!Files::WriteAtomic(zipPath, zip)) { error = "can't write " + zipPath; return false; }
    return true;
}

namespace {
    uint32_t U16(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
    uint32_t U32(const uint8_t* p) { return U16(p) | U16(p + 2) << 16; }

    // The central directory of a (non-zip64) zip: name -> (method, compressed size, size, local header offset)
    struct Entry { std::string name; uint32_t method = 0, csize = 0, size = 0, offset = 0; };
    bool ReadDirectory(std::ifstream& in, std::vector<Entry>& out, uint64_t& fileSize)
    {
        in.seekg(0, std::ios::end);
        fileSize = (uint64_t)in.tellg();
        if (fileSize < 22) return false;
        uint64_t tailStart = fileSize > 65557 ? fileSize - 65557 : 0;
        std::vector<uint8_t> tail((size_t)(fileSize - tailStart));
        in.seekg((std::streamoff)tailStart);
        in.read((char*)tail.data(), (std::streamsize)tail.size());
        if (!in) return false;
        size_t e = std::string::npos;
        for (size_t i = tail.size() - 22 + 1; i-- > 0;) if (U32(&tail[i]) == 0x06054b50) { e = i; break; }
        if (e == std::string::npos) return false;
        uint32_t count = U16(&tail[e + 10]), cdSize = U32(&tail[e + 12]), cd = U32(&tail[e + 16]);
        if ((uint64_t)cd + cdSize > fileSize) return false;
        std::vector<uint8_t> dir(cdSize);
        in.seekg(cd);
        in.read((char*)dir.data(), cdSize);
        if (!in) return false;
        size_t at = 0;
        for (uint32_t i = 0; i < count; ++i) {
            if (at + 46 > dir.size() || U32(&dir[at]) != 0x02014b50) return false;
            Entry en;
            en.method = U16(&dir[at + 10]); en.csize = U32(&dir[at + 20]); en.size = U32(&dir[at + 24]);
            uint32_t nameLen = U16(&dir[at + 28]), extra = U16(&dir[at + 30]), comment = U16(&dir[at + 32]);
            en.offset = U32(&dir[at + 42]);
            if (at + 46 + nameLen > dir.size()) return false;
            en.name.assign((const char*)&dir[at + 46], nameLen);
            out.push_back(en);
            at += 46 + nameLen + extra + comment;
        }
        return true;
    }
}

std::vector<std::string> List(const std::string& zipPath)
{
    std::vector<std::string> names;
    std::ifstream in(zipPath, std::ios::binary);
    std::vector<Entry> entries;
    uint64_t size = 0;
    if (in && ReadDirectory(in, entries, size)) for (auto& e : entries) names.push_back(e.name);
    return names;
}

bool ReadFile(const std::string& zipPath, const std::string& name, std::string& out, size_t maxSize)
{
    std::ifstream in(zipPath, std::ios::binary);
    std::vector<Entry> entries;
    uint64_t size = 0;
    if (!in || !ReadDirectory(in, entries, size)) return false;
    for (auto& e : entries) {
        if (e.name != name) continue;
        if (e.size > maxSize || e.csize > maxSize) return false;
        uint8_t local[30];
        in.seekg(e.offset);
        in.read((char*)local, 30);
        if (!in || U32(local) != 0x04034b50) return false;
        uint64_t dataAt = (uint64_t)e.offset + 30 + U16(&local[26]) + U16(&local[28]);
        if (dataAt + e.csize > size) return false;
        std::string data(e.csize, '\0');
        in.seekg((std::streamoff)dataAt);
        in.read(&data[0], e.csize);
        if (!in) return false;
        if (e.method == 0) { out = data; return true; }
        if (e.method != 8) return false;
        int len = 0;
        char* raw = stbi_zlib_decode_noheader_malloc(data.data(), (int)data.size(), &len);
        if (!raw) return false;
        out.assign(raw, (size_t)len);
        std::free(raw);
        return true;
    }
    return false;
}

bool Extract(const std::string& zipPath, const std::string& folder, std::string& error)
{
    return Android::Unzip(zipPath, folder, error, nullptr, /*allowLinks*/ false);
}

} // namespace Zip
} // namespace BE
