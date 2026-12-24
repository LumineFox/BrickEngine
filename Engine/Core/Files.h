// =============================================================================
//  Files.h  -  Small, safe file helpers shared by the engine.
//
//  WriteAtomic: saves go to "<file>.saving" first and then replace the real file
//  in one step, so a crash, power cut or full disk in the middle of a save leaves
//  the old file intact instead of half a scene.
//
//  IsInside: is a path really inside a folder (after resolving "..", and symlinks
//  for the parts that exist)? Used to keep scripts inside the project / save folder.
// =============================================================================
#pragma once
#include <string>
#include <cstdint>
#include <vector>
#include <utility>

namespace BE {
namespace Files {
    // Writes the whole file or nothing. privateFile: only this user may read it (Linux: 0600).
    bool WriteAtomic(const std::string& path, const std::string& contents, bool privateFile = false);

    // Copies one file (replacing `to`), keeping the source's permissions. Use this instead of
    // std::filesystem::copy / copy_file: MinGW's versions think any two files on the same Windows drive are the
    // same file (their file IDs are always 0 there) and fail with "File exists".
    bool Copy(const std::string& from, const std::string& to, std::string& error);
    // Copies a folder and everything in it into `to` (created if needed). skipExisting: files already in `to` stay.
    bool CopyFolder(const std::string& from, const std::string& to, bool skipExisting, std::string& error);

    // Reads a whole file. Returns false if it can't be opened or is bigger than maxBytes.
    bool ReadAll(const std::string& path, std::string& out, size_t maxBytes = (size_t)1 << 30);

    // Absolute, normalized form ("a/b/../c" -> "/.../a/c"; symlinks resolved where they exist)
    std::string Resolve(const std::string& path);

    // True if path is folder itself or something inside it (both resolved first)
    bool IsInside(const std::string& path, const std::string& folder);

    // ---- Game archive (.brickpak) --------------------------------------------------------
    // A built game keeps Assets/, Shaders/, Project.brick and its compiled code in one archive file.
    // It's memory-mapped and each file is copied out only when the engine asks for it (then those
    // pages are handed back to the OS), so the game's data streams from the archive instead of
    // sitting unpacked on disk or all in RAM. Each entry has a flags field reserved for encryption.
    //
    // While an archive is mounted, ReadAll / Exists look in it first (paths relative to the project
    // root, e.g. "Assets/Scenes/Main.scene"), then on disk (save files, logs).
    bool MountArchive(const std::string& archivePath, std::string& error);
    bool ArchiveMounted();
    bool Exists(const std::string& path);
    // A real file path for a program that needs one (ffmpeg): disk files as they are, archive files as
    // an in-memory file (Linux: /proc/self/fd/N, nothing written to disk; Windows: a temp file).
    std::string RealPath(const std::string& path);
    struct ArchiveStats {
        size_t files = 0;
        unsigned long long totalBytes = 0;     // all entries
        unsigned long long readBytes = 0;      // distinct entries read at least once
        unsigned long long residentBytes = 0;  // archive pages in RAM right now
        unsigned long long processBytes = 0;   // the whole game's memory (resident set)
    };
    ArchiveStats GetArchiveStats();

    // Writes an archive: files = { archive path, file on disk }. For the editor's Build tab.
    // key (32 bytes, Core/Crypto.h): encrypts the archive - the game then needs that key to start.
    bool WriteArchive(const std::string& outPath, const std::vector<std::pair<std::string, std::string>>& files, std::string& error,
                      const uint8_t* key = nullptr);
    // The key of an encrypted archive: give it before MountArchive (the player reads --key / --key-file)
    void SetArchiveKey(const uint8_t* key);

    // A name for a new file or folder typed by the user: no folders, "..", or characters
    // Windows can't store. Returns an empty string if it's fine, else what's wrong.
    std::string CheckFileName(const std::string& name);
}
}
