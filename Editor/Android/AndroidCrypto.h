// =============================================================================
//  AndroidCrypto.h  -  what signing an Android app needs, written here so building an APK needs no
//  Java (apksigner) and no crypto library: SHA-1 / SHA-256, RSA keys (made and used for signing),
//  the X.509 certificate that goes with a key, and the PEM files keys are kept in.
//
//  Keys are saved as standard PEM (a certificate + a PKCS#8 private key), so other tools can use them:
//      openssl pkcs12 -export -in key.pem -inkey key.pem -out key.p12      (e.g. for Google Play's upload key)
// =============================================================================
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace BE {
namespace Android {

using Bytes = std::vector<uint8_t>;

// ---- Hashes ----
struct Sha256 {
    Sha256();
    void Add(const void* data, size_t size);
    void Finish(uint8_t out[32]);
private:
    void Block(const uint8_t* p);
    uint32_t h[8];
    uint8_t buf[64];
    uint64_t total = 0;
    size_t used = 0;
};
struct Sha1 {
    Sha1();
    void Add(const void* data, size_t size);
    void Finish(uint8_t out[20]);
private:
    void Block(const uint8_t* p);
    uint32_t h[5];
    uint8_t buf[64];
    uint64_t total = 0;
    size_t used = 0;
};
Bytes Sha256Of(const void* data, size_t size);
std::string Sha1Hex(const void* data, size_t size);

// ---- Big numbers (just what RSA needs) ----
struct BigInt {
    std::vector<uint32_t> w;                  // little-endian 32-bit words, no leading zero words
    static BigInt FromBytes(const uint8_t* p, size_t n);   // big-endian bytes
    static BigInt FromWord(uint32_t v);
    Bytes ToBytes(size_t minSize = 0) const;               // big-endian
    size_t Bits() const;
    bool IsZero() const { return w.empty(); }
    bool IsOdd() const { return !w.empty() && (w[0] & 1); }
    void Trim();
};
int    Compare(const BigInt& a, const BigInt& b);
BigInt Add(const BigInt& a, const BigInt& b);
BigInt Sub(const BigInt& a, const BigInt& b);               // a >= b
BigInt Mul(const BigInt& a, const BigInt& b);
void   DivMod(const BigInt& a, const BigInt& b, BigInt* q, BigInt* r);
BigInt Mod(const BigInt& a, const BigInt& m);
BigInt PowMod(const BigInt& base, const BigInt& exp, const BigInt& m);
bool   ModInverse(const BigInt& a, const BigInt& m, BigInt& out);

// ---- RSA ----
struct RsaKey {
    BigInt n, e, d, p, q, dp, dq, qinv;
    bool Valid() const { return !n.IsZero() && !d.IsZero(); }
};
bool  GenerateRsaKey(RsaKey& key, int bits, std::string& error);    // bits: 2048 / 4096
Bytes RsaSignSha256(const RsaKey& key, const uint8_t* data, size_t size);   // RSASSA-PKCS1-v1_5 with SHA-256

// ---- DER (ASN.1) ----
Bytes DerSubjectPublicKeyInfo(const RsaKey& key);
// A self-signed X.509 v3 certificate: "CN=<commonName>, O=<organization>", valid for 'years'
Bytes SelfSignedCertificate(const RsaKey& key, const std::string& commonName, const std::string& organization, int years);

// ---- Key files (PEM: CERTIFICATE + PRIVATE KEY) ----
std::string Base64(const uint8_t* data, size_t size);
bool        FromBase64(const std::string& text, Bytes& out);
std::string KeyPem(const RsaKey& key, const Bytes& certificate);
bool        ReadKeyPem(const std::string& text, RsaKey& key, Bytes& certificate, std::string& error);

} // namespace Android
} // namespace BE
