#include "Core/Files.h"
#include "Core/Crypto.h"
#if defined(__ANDROID__)
#include "Platform/Android/AndroidApp.h"
#include <android/asset_manager.h>
#endif
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#endif

namespace fs = std::filesystem;

namespace BE {
namespace Files {

bool WriteAtomic(const std::string& path, const std::string& contents, bool privateFile)
{
    std::error_code ec;
    fs::path target(path);
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
    std::string temp = path + ".saving";
#if defined(_WIN32)
    (void)privateFile;   // files under the user's folders are already private on Windows
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(contents.data(), (std::streamsize)contents.size());
        out.flush();
        if (!out) { out.close(); fs::remove(temp, ec); return false; }
    }
#else
    // O_NOFOLLOW: never write through a symlink someone left at the temp name
    int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, privateFile ? 0600 : 0644);
    if (fd < 0) return false;
    if (privateFile) (void)::fchmod(fd, 0600);
    size_t done = 0;
    while (done < contents.size()) {
        ssize_t n = ::write(fd, contents.data() + done, contents.size() - done);
        if (n <= 0) { ::close(fd); ::unlink(temp.c_str()); return false; }
        done += (size_t)n;
    }
    ::fsync(fd);    // the data is on disk before the rename makes it the real file
    ::close(fd);
#endif
#if defined(_WIN32)
    if (!MoveFileExW(fs::path(temp).wstring().c_str(), target.wstring().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        fs::remove(temp, ec);
        return false;
    }
#else
    fs::rename(temp, target, ec);   // replaces the old file in one step
    if (ec) { fs::remove(temp, ec); return false; }
#endif
    return true;
}

static bool ReadArchived(const std::string& path, std::string& out);   // below

bool ReadAll(const std::string& path, std::string& out, size_t maxBytes)
{
    if (ReadArchived(path, out)) return out.size() <= maxBytes;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    std::streamoff size = in.tellg();
    if (size < 0 || (unsigned long long)size > (unsigned long long)maxBytes) return false;
    in.seekg(0, std::ios::beg);
    out.resize((size_t)size);
    if (size > 0) in.read(&out[0], size);
    return (bool)in || in.eof();
}

// =============================================================================
//  Game archive (.brickpak)
//
//  layout:  header | entry data, each starting on a 4096-byte page | index
//    header: "BRICKPAK" | u32 version | u32 flags | u32 entryCount | u32 0 | u64 indexOffset
//            version 2 adds: u8 salt[8] | u8 keyCheck[8]                        (version 1: 32 bytes, 2: 48)
//    index:  per entry: u16 pathLength, path (UTF-8, '/'), u64 offset, u64 size, u32 flags, u32 crc32
//  header flags bit 0 = encrypted: the index and every entry (entry flags bit 0) are ChaCha20-encrypted with
//  the game's 32-byte key (Core/Crypto.h). Nonce = salt + entry number (the index: 0xFFFFFFFE, the key
//  check: 0xFFFFFFFF - 8 zero bytes encrypted, so a wrong key is noticed before anything else is read).
//  The crc32 is of the plain data, so a damaged or wrongly decrypted file is caught too.
// =============================================================================
namespace {
    const char     kMagic[8] = { 'B','R','I','C','K','P','A','K' };
    const uint32_t kVersion = 1, kVersionEncrypted = 2;
    const uint64_t kPage = 4096;
    const uint32_t kIndexNonce = 0xFFFFFFFEu, kCheckNonce = 0xFFFFFFFFu;

    struct Entry { uint64_t offset = 0, size = 0; uint32_t flags = 0, crc = 0; size_t index = 0; };
    struct Archive {
        bool mounted = false;
        bool encrypted = false;
        uint64_t fileOffset = 0;      // where the archive starts in its file (Android: inside the APK)
        uint8_t salt[8] = {};
        std::unordered_map<std::string, Entry> entries;
        std::vector<bool> wasRead;
        const uint8_t* base = nullptr;
        uint64_t size = 0, totalBytes = 0, readBytes = 0;
#if defined(_WIN32)
        HANDLE file = INVALID_HANDLE_VALUE, mapping = nullptr;
#else
        int fd = -1;
#endif
        std::unordered_map<std::string, std::string> realPaths;   // archive path -> in-memory file
        std::mutex lock;
    };
    Archive g_pak;
    uint8_t g_key[Crypto::kKeySize] = {};
    bool    g_haveKey = false;

    void Nonce(const uint8_t salt[8], uint32_t n, uint8_t out[12])
    {
        std::memcpy(out, salt, 8);
        std::memcpy(out + 8, &n, 4);
    }

    uint32_t Crc32(const uint8_t* p, size_t n)
    {
        static uint32_t table[256];
        static bool made = false;
        if (!made) {
            for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; }
            made = true;
        }
        uint32_t c = 0xFFFFFFFFu;
        for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    }

    template <typename T> T Get(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof(T)); return v; }
    template <typename T> void Put(std::string& out, T v) { out.append((const char*)&v, sizeof(T)); }

    // "./Assets\\x/../a.png" -> "Assets/a.png"; absolute paths aren't in the archive
    std::string KeyOf(const std::string& path)
    {
        std::string p = path;
        std::replace(p.begin(), p.end(), '\\', '/');
        if (p.empty() || p[0] == '/' || (p.size() > 1 && p[1] == ':')) return std::string();
        std::string k = fs::path(p).lexically_normal().generic_string();
        while (k.rfind("./", 0) == 0) k.erase(0, 2);
        if (k.rfind("../", 0) == 0 || k == "..") return std::string();
        return k;
    }

    // Hand the pages of an entry back to the OS once it's been copied out: the archive streams
    // through memory instead of staying in it.
    void Release(const Entry& e)
    {
#if !defined(_WIN32)
        uint64_t start = e.offset / kPage * kPage, end = std::min(g_pak.size, (e.offset + e.size + kPage - 1) / kPage * kPage);
        if (end > start) {
            madvise((void*)(g_pak.base + start), (size_t)(end - start), MADV_DONTNEED);
            posix_fadvise(g_pak.fd, (off_t)(g_pak.fileOffset + start), (off_t)(end - start), POSIX_FADV_DONTNEED);
        }
#else
        (void)e;
#endif
    }

    // Copies an entry out of the archive, decrypting it if needed (flags bit 0), and checks it
    bool DecodeEntry(const Entry& e, std::string& out)
    {
        out.assign((const char*)g_pak.base + e.offset, (size_t)e.size);
        if (e.flags & 1) {
            if (!g_haveKey) return false;
            uint8_t nonce[12];
            Nonce(g_pak.salt, (uint32_t)e.index, nonce);
            Crypto::ChaCha20(g_key, nonce, 0, (uint8_t*)&out[0], out.size());
        }
        return Crc32((const uint8_t*)out.data(), out.size()) == e.crc;
    }
}

static bool ReadArchived(const std::string& path, std::string& out)
{
    if (!g_pak.mounted) return false;
    std::string key = KeyOf(path);
    if (key.empty()) return false;
    std::lock_guard<std::mutex> guard(g_pak.lock);
    auto it = g_pak.entries.find(key);
    if (it == g_pak.entries.end()) return false;
    const Entry& e = it->second;
    bool ok = DecodeEntry(e, out);
    if (!g_pak.wasRead[e.index]) { g_pak.wasRead[e.index] = true; g_pak.readBytes += e.size; }
    Release(e);
    if (!ok) { out.clear(); std::fprintf(stderr, "[ERROR] game archive: %s is damaged or encrypted\n", key.c_str()); }
    return ok;
}

bool MountArchive(const std::string& archivePath, std::string& error)
{
    std::lock_guard<std::mutex> guard(g_pak.lock);
    if (g_pak.mounted) { error = "an archive is already mounted"; return false; }
#if defined(_WIN32)
    g_pak.file = CreateFileW(fs::path(archivePath).wstring().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_pak.file == INVALID_HANDLE_VALUE) { error = "can't open " + archivePath; return false; }
    LARGE_INTEGER sz; GetFileSizeEx(g_pak.file, &sz); g_pak.size = (uint64_t)sz.QuadPart;
    g_pak.mapping = CreateFileMappingW(g_pak.file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    g_pak.base = g_pak.mapping ? (const uint8_t*)MapViewOfFile(g_pak.mapping, FILE_MAP_READ, 0, 0, 0) : nullptr;
#elif defined(__ANDROID__)
    if (archivePath.rfind("apk:", 0) != 0) { error = "on Android the game's archive is inside the APK (apk:...)"; return false; }
    {
        // assets/<name> in the APK, stored uncompressed and page-aligned by the Build window: mapped in place
        AAsset* asset = AndroidApp::Assets() ? AAssetManager_open(AndroidApp::Assets(), archivePath.substr(4).c_str(), AASSET_MODE_RANDOM) : nullptr;
        if (!asset) { error = "the APK has no " + archivePath.substr(4); return false; }
        off64_t start = 0, length = 0;
        g_pak.fd = AAsset_openFileDescriptor64(asset, &start, &length);
        AAsset_close(asset);
        if (g_pak.fd < 0) { error = archivePath.substr(4) + " is compressed in the APK (it must be stored)"; return false; }
        long page = sysconf(_SC_PAGESIZE);
        if (page <= 0 || start % page != 0) { error = archivePath.substr(4) + " isn't page-aligned in the APK"; return false; }
        g_pak.fileOffset = (uint64_t)start;
        g_pak.size = (uint64_t)length;
        void* m = g_pak.size ? mmap(nullptr, (size_t)g_pak.size, PROT_READ, MAP_PRIVATE, g_pak.fd, (off_t)start) : MAP_FAILED;
        g_pak.base = m == MAP_FAILED ? nullptr : (const uint8_t*)m;
        if (g_pak.base) madvise(m, (size_t)g_pak.size, MADV_RANDOM);
    }
#else
    g_pak.fd = ::open(archivePath.c_str(), O_RDONLY | O_CLOEXEC);
    if (g_pak.fd < 0) { error = "can't open " + archivePath; return false; }
    struct stat st {};
    fstat(g_pak.fd, &st);
    g_pak.size = (uint64_t)st.st_size;
    void* m = g_pak.size ? mmap(nullptr, (size_t)g_pak.size, PROT_READ, MAP_PRIVATE, g_pak.fd, 0) : MAP_FAILED;
    g_pak.base = m == MAP_FAILED ? nullptr : (const uint8_t*)m;
    if (g_pak.base) {
        // only what's asked for comes into memory: no read-ahead of the neighbouring files
        madvise(m, (size_t)g_pak.size, MADV_RANDOM);
        posix_fadvise(g_pak.fd, 0, 0, POSIX_FADV_RANDOM);
    }
#endif
    if (!g_pak.base || g_pak.size < 32 || std::memcmp(g_pak.base, kMagic, 8) != 0) { error = archivePath + " isn't a Brick game archive"; return false; }
    uint32_t version = Get<uint32_t>(g_pak.base + 8);
    if (version != kVersion && version != kVersionEncrypted) { error = "archive version " + std::to_string(version) + " isn't supported"; return false; }
    uint32_t count = Get<uint32_t>(g_pak.base + 16);
    uint64_t indexOffset = Get<uint64_t>(g_pak.base + 24);
    if (indexOffset > g_pak.size) { error = "archive index is damaged"; return false; }
    // the index, as plain bytes (an encrypted archive's index is decrypted first)
    std::string indexData((const char*)g_pak.base + indexOffset, (size_t)(g_pak.size - indexOffset));
    if (version == kVersionEncrypted && (Get<uint32_t>(g_pak.base + 12) & 1)) {
        if (g_pak.size < 48) { error = "archive header is damaged"; return false; }
        g_pak.encrypted = true;
        std::memcpy(g_pak.salt, g_pak.base + 32, 8);
        if (!g_haveKey) {
            error = "this game's files are locked - start it with its launcher, or give it its key "
                    "(--key-file <file> or a .brickkey file named like the game next to it)";
            return false;
        }
        uint8_t check[8] = {}, nonce[12];
        Nonce(g_pak.salt, kCheckNonce, nonce);
        Crypto::ChaCha20(g_key, nonce, 0, check, sizeof(check));
        if (std::memcmp(check, g_pak.base + 40, 8) != 0) { error = "the key doesn't fit this game (a key from another build?)"; return false; }
        Nonce(g_pak.salt, kIndexNonce, nonce);
        Crypto::ChaCha20(g_key, nonce, 0, (uint8_t*)&indexData[0], indexData.size());
    }
    const uint8_t* ix = (const uint8_t*)indexData.data();
    const uint64_t ixSize = indexData.size();
    // every field is checked against the file size: a damaged archive is an error, not a crash
    uint64_t p = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (p + 2 > ixSize) { error = "archive index is damaged"; return false; }
        uint16_t len = Get<uint16_t>(ix + p); p += 2;
        if (p + len + 24 > ixSize) { error = "archive index is damaged"; return false; }
        std::string name((const char*)ix + p, len); p += len;
        Entry e;
        e.offset = Get<uint64_t>(ix + p); e.size = Get<uint64_t>(ix + p + 8);
        e.flags = Get<uint32_t>(ix + p + 16); e.crc = Get<uint32_t>(ix + p + 20); p += 24;
        if (e.offset > indexOffset || e.size > indexOffset - e.offset || KeyOf(name) != name) { error = "archive entry " + name + " is damaged"; return false; }
        e.index = i;
        g_pak.totalBytes += e.size;
        g_pak.entries[name] = e;
    }
    g_pak.wasRead.assign(count, false);
    g_pak.mounted = true;
    Release(Entry{ indexOffset, g_pak.size - indexOffset, 0, 0, 0 });   // the index was read once: give it back too
    Release(Entry{ 0, 48, 0, 0, 0 });                                    // and the header
    return true;
}

bool ArchiveMounted() { return g_pak.mounted; }

void SetArchiveKey(const uint8_t* key)
{
    std::lock_guard<std::mutex> guard(g_pak.lock);
    std::memcpy(g_key, key, Crypto::kKeySize);
    g_haveKey = true;
}

bool Exists(const std::string& path)
{
    if (g_pak.mounted) {
        std::string key = KeyOf(path);
        if (!key.empty()) {
            std::lock_guard<std::mutex> guard(g_pak.lock);
            if (g_pak.entries.count(key)) return true;
            // a folder in the archive
            std::string prefix = key + "/";
            for (auto& kv : g_pak.entries) if (kv.first.rfind(prefix, 0) == 0) return true;
        }
    }
    std::error_code ec;
    return fs::exists(path, ec);
}

std::string RealPath(const std::string& path)
{
    std::string key = KeyOf(path);
    if (!g_pak.mounted || key.empty()) return path;
    {
        std::lock_guard<std::mutex> guard(g_pak.lock);
        if (!g_pak.entries.count(key)) return path;
        auto it = g_pak.realPaths.find(key);
        if (it != g_pak.realPaths.end()) return it->second;
    }
    std::string data;
    if (!ReadArchived(key, data)) return path;
    std::string real;
#if defined(_WIN32)
    wchar_t dir[MAX_PATH]; GetTempPathW(MAX_PATH, dir);
    fs::path tmp = fs::path(dir) / ("brick_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(std::hash<std::string>()(key)) + fs::path(key).extension().string());
    std::ofstream(tmp, std::ios::binary).write(data.data(), (std::streamsize)data.size());
    MoveFileExW(tmp.wstring().c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);   // cleaned up at the latest on reboot
    real = tmp.string();
#else
    // an in-memory file: nothing on disk. Not close-on-exec, so ffmpeg (started by us) can open it too.
    int fd = memfd_create(fs::path(key).filename().string().c_str(), 0);
    if (fd < 0) return path;
    size_t done = 0;
    while (done < data.size()) { ssize_t n = ::write(fd, data.data() + done, data.size() - done); if (n <= 0) break; done += (size_t)n; }
    real = "/proc/self/fd/" + std::to_string(fd);
#endif
    std::lock_guard<std::mutex> guard(g_pak.lock);
    g_pak.realPaths[key] = real;
    return real;
}

ArchiveStats GetArchiveStats()
{
    ArchiveStats s;
    std::lock_guard<std::mutex> guard(g_pak.lock);
    if (g_pak.mounted) {
        s.files = g_pak.entries.size();
        s.totalBytes = g_pak.totalBytes;
        s.readBytes = g_pak.readBytes;
#if !defined(_WIN32)
        size_t pages = (size_t)((g_pak.size + kPage - 1) / kPage);
        std::vector<unsigned char> in(pages);
        if (mincore((void*)g_pak.base, (size_t)g_pak.size, in.data()) == 0)
            for (unsigned char c : in) if (c & 1) s.residentBytes += kPage;
        s.residentBytes = std::min<unsigned long long>(s.residentBytes, g_pak.size);
#endif
    }
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc {};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) s.processBytes = pmc.WorkingSetSize;
#else
    std::ifstream statm("/proc/self/statm");
    unsigned long long sizePages = 0, residentPages = 0;
    if (statm >> sizePages >> residentPages) s.processBytes = residentPages * (unsigned long long)sysconf(_SC_PAGESIZE);
#endif
    return s;
}

bool WriteArchive(const std::string& outPath, const std::vector<std::pair<std::string, std::string>>& files, std::string& error,
                  const uint8_t* cryptKey)
{
    std::string temp = outPath + ".saving";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) { error = "can't write " + outPath; return false; }
    uint8_t salt[8] = {}, nonce[12];
    if (cryptKey && !Crypto::RandomBytes(salt, sizeof(salt))) { error = "the system gave no random numbers for the encryption"; return false; }
    std::string header(kMagic, 8);
    Put<uint32_t>(header, cryptKey ? kVersionEncrypted : kVersion); Put<uint32_t>(header, cryptKey ? 1u : 0u);
    Put<uint32_t>(header, (uint32_t)files.size()); Put<uint32_t>(header, 0);
    Put<uint64_t>(header, 0);                                     // index offset, filled in at the end
    if (cryptKey) {
        uint8_t check[8] = {};
        Nonce(salt, kCheckNonce, nonce);
        Crypto::ChaCha20(cryptKey, nonce, 0, check, sizeof(check));
        header.append((const char*)salt, 8);
        header.append((const char*)check, 8);
    }
    out.write(header.data(), (std::streamsize)header.size());
    uint64_t pos = header.size();
    std::string index;
    for (auto& f : files) {
        std::string key = KeyOf(f.first);
        if (key.empty() || key != f.first || key.size() > 60000) { error = "bad archive path: " + f.first; return false; }
        std::string data;
        if (!ReadAll(f.second, data, (size_t)4 << 30)) { error = "can't read " + f.second; return false; }
        uint64_t aligned = (pos + kPage - 1) / kPage * kPage;      // each file on its own pages
        uint32_t crc = Crc32((const uint8_t*)data.data(), data.size());
        if (cryptKey) {
            Nonce(salt, (uint32_t)(&f - &files[0]), nonce);
            Crypto::ChaCha20(cryptKey, nonce, 0, (uint8_t*)&data[0], data.size());
        }
        out.write(std::string((size_t)(aligned - pos), '\0').data(), (std::streamsize)(aligned - pos));
        out.write(data.data(), (std::streamsize)data.size());
        Put<uint16_t>(index, (uint16_t)key.size()); index += key;
        Put<uint64_t>(index, aligned); Put<uint64_t>(index, (uint64_t)data.size());
        Put<uint32_t>(index, cryptKey ? 1u : 0u); Put<uint32_t>(index, crc);
        pos = aligned + data.size();
    }
    if (cryptKey && !index.empty()) {
        Nonce(salt, kIndexNonce, nonce);
        Crypto::ChaCha20(cryptKey, nonce, 0, (uint8_t*)&index[0], index.size());
    }
    out.write(index.data(), (std::streamsize)index.size());
    out.seekp(24);
    out.write((const char*)&pos, 8);
    out.close();
    if (!out) { error = "writing " + outPath + " failed (disk full?)"; return false; }
    std::error_code ec;
    fs::remove(outPath, ec);
    fs::rename(temp, outPath, ec);
    if (ec) { error = "can't replace " + outPath + ": " + ec.message(); return false; }
    return true;
}

std::string Resolve(const std::string& path)
{
    std::error_code ec;
    fs::path p = fs::absolute(fs::path(path), ec);
    if (ec) return std::string();
    fs::path r = fs::weakly_canonical(p, ec);     // resolves symlinks of the parts that exist
    if (ec) r = p.lexically_normal();
    std::string s = r.generic_string();
    while (s.size() > 1 && s.back() == '/') s.pop_back();
#if defined(_WIN32)
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
#endif
    return s;
}

bool IsInside(const std::string& path, const std::string& folder)
{
    std::string p = Resolve(path), f = Resolve(folder);
    if (p.empty() || f.empty()) return false;
    if (p == f) return true;
    if (f.back() != '/') f += '/';
    return p.compare(0, f.size(), f) == 0;
}

std::string CheckFileName(const std::string& name)
{
    if (name.empty()) return "Please enter a name.";
    if (name.find_first_of("/\\:*?\"<>|") != std::string::npos) return "The name can't contain / \\ : * ? \" < > |";
    for (unsigned char c : name) if (c < 32) return "The name can't contain control characters.";
    if (name == "." || name == ".." ) return "That name is reserved.";
    if (name.back() == ' ' || name.back() == '.') return "The name can't end with a space or a dot (Windows can't store it).";
    // Windows device names (con, nul, com1 ...) can't be files, even with an extension
    std::string stem = name.substr(0, name.find('.'));
    std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return (char)std::toupper(c); });
    static const char* reserved[] = { "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7",
                                      "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9" };
    for (const char* r : reserved) if (stem == r) return "That name is reserved by Windows.";
    if (name.size() > 200) return "That name is too long.";
    return std::string();
}

bool Copy(const std::string& from, const std::string& to, std::string& error)
{
#ifndef _WIN32
    // Linux: std::filesystem's copy works correctly here
    std::error_code ec;
    fs::copy_file(fs::u8path(from), fs::u8path(to), fs::copy_options::overwrite_existing, ec);
    if (ec) { error = "can't copy " + from + ": " + ec.message(); return false; }
    return true;
#else
    // Windows: MinGW's std::filesystem copy refuses any two files on the same drive ("File exists")
    std::ifstream in(fs::u8path(from), std::ios::binary);
    if (!in) { error = "can't read " + from; return false; }
    std::error_code ec;
    fs::path tmp = fs::u8path(to + ".copying");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) { error = "can't write " + to; return false; }
        char buffer[1 << 16];
        while (in.read(buffer, sizeof(buffer)) || in.gcount() > 0) out.write(buffer, in.gcount());
        out.flush();
        if (!out || in.bad()) { out.close(); fs::remove(tmp, ec); error = "can't copy " + from + " to " + to + " (disk full?)"; return false; }
    }
    fs::permissions(tmp, fs::status(fs::u8path(from), ec).permissions() | fs::perms::owner_read | fs::perms::owner_write,
                    fs::perm_options::replace, ec);
    fs::remove(fs::u8path(to), ec);                // a read-only file there can't be replaced otherwise (Windows)
    fs::rename(tmp, fs::u8path(to), ec);
    if (ec) { fs::remove(tmp, ec); error = "can't replace " + to + ": " + ec.message(); return false; }
    return true;
#endif
}

bool CopyFolder(const std::string& from, const std::string& to, bool skipExisting, std::string& error)
{
    std::error_code ec;
    fs::path src = fs::u8path(from), dst = fs::u8path(to);
    fs::create_directories(dst, ec);
    if (ec) { error = "can't create " + to + ": " + ec.message(); return false; }
    for (auto it = fs::recursive_directory_iterator(src, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) { error = "can't read " + from + ": " + ec.message(); return false; }
        fs::path rel = fs::relative(it->path(), src, ec), target = dst / rel;
        if (it->is_symlink(ec)) continue;                           // links are never followed out of the folder
        if (it->is_directory(ec)) { fs::create_directories(target, ec); continue; }
        if (!it->is_regular_file(ec)) continue;
        if (skipExisting && fs::exists(target, ec)) continue;
        if (!Copy(it->path().u8string(), target.u8string(), error)) return false;
    }
    return true;
}

} // namespace Files
} // namespace BE
