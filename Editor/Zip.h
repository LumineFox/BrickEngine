// Zip files: write a folder into a .zip, read one file from a .zip, unpack a .zip.
#pragma once
#include <string>
#include <vector>
#include <functional>

namespace BE {
namespace Zip {

unsigned    Crc32(const std::string& data);
std::string Deflate(const std::string& data);          // raw deflate (no zlib header)

// Packs every file under folder into zipPath, inside a top folder named root/ ("" = no top folder).
// skip(relative path): true leaves that file out (extra: files added that aren't on disk). Without skip, earlier .zip / .AppImage packages are left out.
bool WriteFolder(const std::string& folder, const std::string& root, const std::string& zipPath, std::string& error,
                 const std::function<bool(const std::string&)>& skip = nullptr,
                 const std::vector<std::pair<std::string, std::string>>& extra = {});   // more files: name, contents

std::vector<std::string> List(const std::string& zipPath);                 // the names inside ("" list = not a zip)
bool ReadFile(const std::string& zipPath, const std::string& name, std::string& out, size_t maxSize = 64u << 20);
// Unpacks into folder. Never writes outside it, and makes no symbolic links (zips from other people).
bool Extract(const std::string& zipPath, const std::string& folder, std::string& error);

} // namespace Zip
} // namespace BE
