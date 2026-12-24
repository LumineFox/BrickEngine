#include "Android/Apk.h"
#include "Core/Files.h"
#include <cstring>
#include <cstdlib>

// stb_image's inflate (compiled into the engine by Graphics/Texture.cpp)
extern "C" char* stbi_zlib_decode_noheader_malloc(const char* buffer, int len, int* outlen);

namespace BE {
namespace Android {

namespace {
    void U16(Bytes& b, uint32_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
    void U32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(v >> (i * 8))); }
    void U64(Bytes& b, uint64_t v) { for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(v >> (i * 8))); }
    void Append(Bytes& b, const Bytes& x) { b.insert(b.end(), x.begin(), x.end()); }
    Bytes Lp(const Bytes& x) { Bytes b; U32(b, (uint32_t)x.size()); Append(b, x); return b; }   // length-prefixed

    uint32_t Crc32(const Bytes& d)
    {
        static uint32_t table[256];
        static bool made = false;
        if (!made) {
            for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; }
            made = true;
        }
        uint32_t c = 0xFFFFFFFFu;
        for (uint8_t x : d) c = table[(c ^ x) & 0xFF] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    }

    // APK Signature Scheme v2 content digest: 1 MB chunks, each hashed as 0xa5|len|chunk, then 0x5a|count|digests
    void AddChunks(const uint8_t* p, size_t n, std::vector<Bytes>& digests)
    {
        const size_t kChunk = 1 << 20;
        for (size_t at = 0; at < n; at += kChunk) {
            size_t len = n - at < kChunk ? n - at : kChunk;
            Bytes head{ 0xa5 };
            U32(head, (uint32_t)len);
            Sha256 s;
            s.Add(head.data(), head.size());
            s.Add(p + at, len);
            Bytes d(32);
            s.Finish(d.data());
            digests.push_back(d);
        }
    }

    const uint32_t kSigRsaPkcs1Sha256 = 0x0103;
    const uint32_t kV2BlockId = 0x7109871a, kPaddingId = 0x42726577;
}

void ApkWriter::Add(const std::string& name, Bytes data, uint32_t align)
{
    for (Entry& e : m_entries) if (e.name == name) { e.data = std::move(data); e.align = align; return; }
    m_entries.push_back({ name, std::move(data), align ? align : 1 });
}

bool ApkWriter::Has(const std::string& name) const
{
    for (const Entry& e : m_entries) if (e.name == name) return true;
    return false;
}

bool ApkWriter::WriteSigned(const std::string& path, const RsaKey& key, const Bytes& certificate, std::string& error) const
{
    // ---- the zip: every file stored, aligned with an "alignment" extra field (0xd935, as zipalign/apksigner do) ----
    Bytes files, central;
    for (const Entry& e : m_entries) {
        uint32_t offset = (uint32_t)files.size(), crc = Crc32(e.data), size = (uint32_t)e.data.size();
        size_t base = offset + 30 + e.name.size() + 6;
        uint32_t pad = (uint32_t)((e.align - base % e.align) % e.align);
        Bytes h;
        U32(h, 0x04034b50); U16(h, 10); U16(h, 0x0800); U16(h, 0);          // version, flags: UTF-8 name, stored
        U16(h, 0); U16(h, 0x0021);                                         // time, date: 1980-01-01 (builds are repeatable)
        U32(h, crc); U32(h, size); U32(h, size);
        U16(h, (uint32_t)e.name.size()); U16(h, 6 + pad);
        h.insert(h.end(), e.name.begin(), e.name.end());
        U16(h, 0xd935); U16(h, 2 + pad); U16(h, e.align > 0xFFFF ? 0xFFFF : e.align);
        h.insert(h.end(), pad, 0);
        Append(files, h);
        Append(files, e.data);
        Bytes c;
        U32(c, 0x02014b50); U16(c, 20); U16(c, 10); U16(c, 0x0800); U16(c, 0);
        U16(c, 0); U16(c, 0x0021); U32(c, crc); U32(c, size); U32(c, size);
        U16(c, (uint32_t)e.name.size()); U16(c, 0); U16(c, 0); U16(c, 0); U16(c, 0); U32(c, 0); U32(c, offset);
        c.insert(c.end(), e.name.begin(), e.name.end());
        Append(central, c);
    }
    if (files.size() > 0xFFFFFFF0u) { error = "the APK is over 4 GB"; return false; }
    auto eocd = [&](uint32_t cdOffset) {
        Bytes z;
        U32(z, 0x06054b50); U16(z, 0); U16(z, 0); U16(z, (uint32_t)m_entries.size()); U16(z, (uint32_t)m_entries.size());
        U32(z, (uint32_t)central.size()); U32(z, cdOffset); U16(z, 0);
        return z;
    };

    // ---- v2 signature: digest of (files, central directory, end record pointing at the signing block) ----
    std::vector<Bytes> chunks;
    AddChunks(files.data(), files.size(), chunks);
    AddChunks(central.data(), central.size(), chunks);
    Bytes end = eocd((uint32_t)files.size());
    AddChunks(end.data(), end.size(), chunks);
    Bytes top{ 0x5a };
    U32(top, (uint32_t)chunks.size());
    Sha256 all;
    all.Add(top.data(), top.size());
    for (const Bytes& c : chunks) all.Add(c.data(), c.size());
    Bytes digest(32);
    all.Finish(digest.data());

    Bytes digestRecord; U32(digestRecord, kSigRsaPkcs1Sha256); Append(digestRecord, Lp(digest));
    Bytes signedData;
    Append(signedData, Lp(Lp(digestRecord)));                   // digests
    Append(signedData, Lp(Lp(certificate)));                    // certificates
    U32(signedData, 0);                                         // additional attributes: none
    Bytes signature = RsaSignSha256(key, signedData.data(), signedData.size());
    Bytes sigRecord; U32(sigRecord, kSigRsaPkcs1Sha256); Append(sigRecord, Lp(signature));
    Bytes signer;
    Append(signer, Lp(signedData));
    Append(signer, Lp(Lp(sigRecord)));
    Append(signer, Lp(DerSubjectPublicKeyInfo(key)));
    Bytes v2 = Lp(Lp(signer));

    Bytes pairs;
    U64(pairs, 4 + v2.size()); U32(pairs, kV2BlockId); Append(pairs, v2);
    size_t total = 8 + pairs.size() + 8 + 16;
    size_t need = (4096 - total % 4096) % 4096;                  // pad the block to whole 4 KB pages, like apksigner
    if (need > 0 && need < 12) need += 4096;
    if (need) { U64(pairs, need - 8); U32(pairs, kPaddingId); pairs.insert(pairs.end(), need - 12, 0); }
    Bytes block;
    U64(block, pairs.size() + 8 + 16);
    Append(block, pairs);
    U64(block, pairs.size() + 8 + 16);
    const char magic[] = "APK Sig Block 42";
    block.insert(block.end(), magic, magic + 16);

    Bytes apk = files;
    Append(apk, block);
    Append(apk, central);
    Append(apk, eocd((uint32_t)(files.size() + block.size())));
    if (!Files::WriteAtomic(path, std::string((const char*)apk.data(), apk.size()))) { error = "can't write " + path; return false; }
    return true;
}


} // namespace Android
} // namespace BE
