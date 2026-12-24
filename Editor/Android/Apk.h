// =============================================================================
//  Apk.h  -  writes an Android app package (.apk) and signs it, without Google's Java tools.
//
//  An APK is a zip file. Files the system maps straight from it (native libraries: 16 KB pages,
//  resources.arsc, the game's archive) are stored uncompressed at an aligned offset - what
//  zipalign does. Then it's signed with APK Signature Scheme v2 (what apksigner does): a signing
//  block goes between the files and the zip's directory, with a SHA-256 digest of the whole APK
//  signed by the developer's RSA key. v2 works on Android 7.0+; the engine's Android games need 10+.
// =============================================================================
#pragma once
#include "Android/AndroidCrypto.h"
#include <string>
#include <vector>

namespace BE {
namespace Android {

class ApkWriter {
public:
    // Adds a file, stored uncompressed, with its data starting at a multiple of 'align' bytes
    void Add(const std::string& name, Bytes data, uint32_t align = 4);
    void Add(const std::string& name, const std::string& data, uint32_t align = 4) { Add(name, Bytes(data.begin(), data.end()), align); }
    bool Has(const std::string& name) const;
    // Writes the zip, signs it (v2) and saves it to path
    bool WriteSigned(const std::string& path, const RsaKey& key, const Bytes& certificate, std::string& error) const;
private:
    struct Entry { std::string name; Bytes data; uint32_t align; };
    std::vector<Entry> m_entries;
};


} // namespace Android
} // namespace BE
