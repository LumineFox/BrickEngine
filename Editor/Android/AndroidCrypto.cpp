#include "Android/AndroidCrypto.h"
#include "Core/Crypto.h"
#include <cstring>
#include <ctime>
#include <cstdio>
#include <utility>

namespace BE {
namespace Android {

// =============================================================================
//  SHA-256 / SHA-1 (FIPS 180-4)
// =============================================================================
static inline uint32_t Ror(uint32_t v, int n) { return (v >> n) | (v << (32 - n)); }
static inline uint32_t Rol(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }
static inline uint32_t Be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static const uint32_t kSha256K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };

Sha256::Sha256()
{
    static const uint32_t init[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    std::memcpy(h, init, sizeof(h));
}

void Sha256::Block(const uint8_t* p)
{
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) w[i] = Be32(p + i * 4);
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = Ror(w[i - 15], 7) ^ Ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = Ror(w[i - 2], 17) ^ Ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t t1 = k + (Ror(e, 6) ^ Ror(e, 11) ^ Ror(e, 25)) + ((e & f) ^ (~e & g)) + kSha256K[i] + w[i];
        uint32_t t2 = (Ror(a, 2) ^ Ror(a, 13) ^ Ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}

void Sha256::Add(const void* data, size_t size)
{
    const uint8_t* p = (const uint8_t*)data;
    total += size;
    while (size) {
        size_t n = 64 - used < size ? 64 - used : size;
        std::memcpy(buf + used, p, n);
        used += n; p += n; size -= n;
        if (used == 64) { Block(buf); used = 0; }
    }
}

void Sha256::Finish(uint8_t out[32])
{
    uint64_t bits = total * 8;
    uint8_t pad = 0x80, zero = 0;
    Add(&pad, 1);
    while (used != 56) Add(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = (uint8_t)(bits >> (56 - i * 8));
    Add(len, 8);
    for (int i = 0; i < 8; ++i) { out[i * 4] = (uint8_t)(h[i] >> 24); out[i * 4 + 1] = (uint8_t)(h[i] >> 16); out[i * 4 + 2] = (uint8_t)(h[i] >> 8); out[i * 4 + 3] = (uint8_t)h[i]; }
}

Sha1::Sha1()
{
    static const uint32_t init[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    std::memcpy(h, init, sizeof(h));
}

void Sha1::Block(const uint8_t* p)
{
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = Be32(p + i * 4);
    for (int i = 16; i < 80; ++i) w[i] = Rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDC; }
        else             { f = b ^ c ^ d;                    k = 0xCA62C1D6; }
        uint32_t t = Rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = Rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void Sha1::Add(const void* data, size_t size)
{
    const uint8_t* p = (const uint8_t*)data;
    total += size;
    while (size) {
        size_t n = 64 - used < size ? 64 - used : size;
        std::memcpy(buf + used, p, n);
        used += n; p += n; size -= n;
        if (used == 64) { Block(buf); used = 0; }
    }
}

void Sha1::Finish(uint8_t out[20])
{
    uint64_t bits = total * 8;
    uint8_t pad = 0x80, zero = 0;
    Add(&pad, 1);
    while (used != 56) Add(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = (uint8_t)(bits >> (56 - i * 8));
    Add(len, 8);
    for (int i = 0; i < 5; ++i) { out[i * 4] = (uint8_t)(h[i] >> 24); out[i * 4 + 1] = (uint8_t)(h[i] >> 16); out[i * 4 + 2] = (uint8_t)(h[i] >> 8); out[i * 4 + 3] = (uint8_t)h[i]; }
}

Bytes Sha256Of(const void* data, size_t size)
{
    Sha256 s;
    s.Add(data, size);
    Bytes out(32);
    s.Finish(out.data());
    return out;
}

std::string Sha1Hex(const void* data, size_t size)
{
    Sha1 s;
    s.Add(data, size);
    uint8_t d[20];
    s.Finish(d);
    return Crypto::ToHex(d, 20);
}

// =============================================================================
//  Big numbers
// =============================================================================
void BigInt::Trim() { while (!w.empty() && w.back() == 0) w.pop_back(); }

BigInt BigInt::FromBytes(const uint8_t* p, size_t n)
{
    BigInt r;
    r.w.assign((n + 3) / 4, 0);
    for (size_t i = 0; i < n; ++i) r.w[(n - 1 - i) / 4] |= (uint32_t)p[i] << (((n - 1 - i) % 4) * 8);
    r.Trim();
    return r;
}

BigInt BigInt::FromWord(uint32_t v) { BigInt r; if (v) r.w.push_back(v); return r; }

Bytes BigInt::ToBytes(size_t minSize) const
{
    size_t n = (Bits() + 7) / 8;
    if (n < minSize) n = minSize;
    Bytes out(n, 0);
    for (size_t i = 0; i < n; ++i) {
        size_t byteIndex = n - 1 - i;           // from the least significant byte
        size_t word = i / 4;
        if (word < w.size()) out[byteIndex] = (uint8_t)(w[word] >> ((i % 4) * 8));
    }
    return out;
}

size_t BigInt::Bits() const
{
    if (w.empty()) return 0;
    size_t bits = (w.size() - 1) * 32;
    uint32_t top = w.back();
    while (top) { ++bits; top >>= 1; }
    return bits;
}

int Compare(const BigInt& a, const BigInt& b)
{
    if (a.w.size() != b.w.size()) return a.w.size() < b.w.size() ? -1 : 1;
    for (size_t i = a.w.size(); i-- > 0;)
        if (a.w[i] != b.w[i]) return a.w[i] < b.w[i] ? -1 : 1;
    return 0;
}

BigInt Add(const BigInt& a, const BigInt& b)
{
    BigInt r;
    size_t n = a.w.size() > b.w.size() ? a.w.size() : b.w.size();
    r.w.resize(n + 1);
    uint64_t carry = 0;
    for (size_t i = 0; i < n; ++i) {
        uint64_t s = carry + (i < a.w.size() ? a.w[i] : 0) + (i < b.w.size() ? b.w[i] : 0);
        r.w[i] = (uint32_t)s;
        carry = s >> 32;
    }
    r.w[n] = (uint32_t)carry;
    r.Trim();
    return r;
}

BigInt Sub(const BigInt& a, const BigInt& b)
{
    BigInt r;
    r.w.resize(a.w.size());
    int64_t borrow = 0;
    for (size_t i = 0; i < a.w.size(); ++i) {
        int64_t d = (int64_t)a.w[i] - (i < b.w.size() ? b.w[i] : 0) - borrow;
        borrow = d < 0;
        r.w[i] = (uint32_t)(d + (borrow ? ((int64_t)1 << 32) : 0));
    }
    r.Trim();
    return r;
}

BigInt Mul(const BigInt& a, const BigInt& b)
{
    BigInt r;
    if (a.IsZero() || b.IsZero()) return r;
    r.w.assign(a.w.size() + b.w.size(), 0);
    for (size_t i = 0; i < a.w.size(); ++i) {
        uint64_t carry = 0;
        for (size_t j = 0; j < b.w.size(); ++j) {
            uint64_t t = (uint64_t)a.w[i] * b.w[j] + r.w[i + j] + carry;
            r.w[i + j] = (uint32_t)t;
            carry = t >> 32;
        }
        r.w[i + b.w.size()] = (uint32_t)carry;
    }
    r.Trim();
    return r;
}

static int Nlz(uint32_t x) { int n = 0; if (!x) return 32; while (!(x & 0x80000000u)) { x <<= 1; ++n; } return n; }

// Knuth's algorithm D (as in Hacker's Delight, divmnu)
void DivMod(const BigInt& a, const BigInt& b, BigInt* q, BigInt* r)
{
    if (b.IsZero()) { if (q) *q = BigInt(); if (r) *r = BigInt(); return; }
    if (Compare(a, b) < 0) { if (q) *q = BigInt(); if (r) *r = a; return; }
    const size_t m = a.w.size(), n = b.w.size();
    BigInt quot;
    quot.w.assign(m - n + 1, 0);
    if (n == 1) {
        uint64_t rem = 0;
        for (size_t i = m; i-- > 0;) {
            uint64_t cur = rem << 32 | a.w[i];
            quot.w[i] = (uint32_t)(cur / b.w[0]);
            rem = cur % b.w[0];
        }
        quot.Trim();
        if (q) *q = quot;
        if (r) *r = BigInt::FromWord((uint32_t)rem);
        return;
    }
    const int s = Nlz(b.w[n - 1]);
    auto shl = [s](uint32_t hi, uint32_t lo) { return s ? (hi << s) | (lo >> (32 - s)) : hi; };
    std::vector<uint32_t> vn(n), un(m + 1);
    for (size_t i = n - 1; i > 0; --i) vn[i] = shl(b.w[i], b.w[i - 1]);
    vn[0] = b.w[0] << s;
    un[m] = s ? a.w[m - 1] >> (32 - s) : 0;
    for (size_t i = m - 1; i > 0; --i) un[i] = shl(a.w[i], a.w[i - 1]);
    un[0] = a.w[0] << s;
    const uint64_t base = (uint64_t)1 << 32;
    for (size_t j = m - n + 1; j-- > 0;) {
        uint64_t num = (uint64_t)un[j + n] << 32 | un[j + n - 1];
        uint64_t qhat = num / vn[n - 1], rhat = num - qhat * vn[n - 1];
        while (qhat >= base || qhat * vn[n - 2] > (rhat << 32 | un[j + n - 2])) {
            --qhat;
            rhat += vn[n - 1];
            if (rhat >= base) break;
        }
        int64_t k = 0, t = 0;
        for (size_t i = 0; i < n; ++i) {
            uint64_t p = qhat * vn[i];
            t = (int64_t)un[i + j] - k - (int64_t)(p & 0xFFFFFFFFu);
            un[i + j] = (uint32_t)t;
            k = (int64_t)(p >> 32) - (t >> 32);
        }
        t = (int64_t)un[j + n] - k;
        un[j + n] = (uint32_t)t;
        quot.w[j] = (uint32_t)qhat;
        if (t < 0) {                                  // took one too many: add back
            --quot.w[j];
            uint64_t c = 0;
            for (size_t i = 0; i < n; ++i) {
                uint64_t sum = (uint64_t)un[i + j] + vn[i] + c;
                un[i + j] = (uint32_t)sum;
                c = sum >> 32;
            }
            un[j + n] += (uint32_t)c;
        }
    }
    quot.Trim();
    if (q) *q = quot;
    if (r) {
        BigInt rem;
        rem.w.resize(n);
        for (size_t i = 0; i < n; ++i) rem.w[i] = s ? (un[i] >> s) | (un[i + 1] << (32 - s)) : un[i];
        rem.Trim();
        *r = rem;
    }
}

BigInt Mod(const BigInt& a, const BigInt& m) { BigInt r; DivMod(a, m, nullptr, &r); return r; }

BigInt PowMod(const BigInt& base, const BigInt& exp, const BigInt& m)
{
    BigInt result = BigInt::FromWord(1), b = Mod(base, m);
    for (size_t i = exp.Bits(); i-- > 0;) {
        result = Mod(Mul(result, result), m);
        if (exp.w[i / 32] >> (i % 32) & 1) result = Mod(Mul(result, b), m);
    }
    return Mod(result, m);
}

bool ModInverse(const BigInt& a, const BigInt& m, BigInt& out)
{
    // extended Euclid, keeping the coefficient in [0, m)
    BigInt oldR = Mod(a, m), r = m, oldS = BigInt::FromWord(1), s;
    while (!r.IsZero()) {
        BigInt q, rem;
        DivMod(oldR, r, &q, &rem);
        oldR = r; r = rem;
        BigInt qs = Mod(Mul(q, s), m);
        BigInt next = Compare(oldS, qs) >= 0 ? Sub(oldS, qs) : Sub(Add(oldS, m), qs);
        oldS = s; s = next;
    }
    if (Compare(oldR, BigInt::FromWord(1)) != 0) return false;
    out = oldS;
    return true;
}

// =============================================================================
//  RSA
// =============================================================================
static BigInt RandomBits(size_t bits, bool topTwo, bool odd)
{
    Bytes b((bits + 7) / 8);
    Crypto::RandomBytes(b.data(), b.size());
    size_t extra = b.size() * 8 - bits;
    b[0] &= (uint8_t)(0xFF >> extra);
    if (topTwo) b[0] |= (uint8_t)(0xC0 >> extra);
    if (odd) b.back() |= 1;
    return BigInt::FromBytes(b.data(), b.size());
}

static uint32_t ModWord(const BigInt& a, uint32_t m)
{
    uint64_t r = 0;
    for (size_t i = a.w.size(); i-- > 0;) r = ((r << 32) | a.w[i]) % m;
    return (uint32_t)r;
}

static bool ProbablyPrime(const BigInt& n)
{
    static std::vector<uint32_t> small;
    if (small.empty())
        for (uint32_t c = 3; small.size() < 2000; c += 2) {
            bool prime = true;
            for (uint32_t p : small) { if (p * p > c) break; if (c % p == 0) { prime = false; break; } }
            if (prime) small.push_back(c);
        }
    for (uint32_t p : small) if (ModWord(n, p) == 0) return false;
    // Miller-Rabin
    BigInt one = BigInt::FromWord(1), nm1 = Sub(n, one), d = nm1;
    size_t r = 0;
    while (!d.IsOdd()) { BigInt q; DivMod(d, BigInt::FromWord(2), &q, nullptr); d = q; ++r; }
    for (int round = 0; round < 24; ++round) {
        BigInt a = round == 0 ? BigInt::FromWord(2) : Add(Mod(RandomBits(n.Bits() - 1, false, false), Sub(n, BigInt::FromWord(3))), BigInt::FromWord(2));
        BigInt x = PowMod(a, d, n);
        if (Compare(x, one) == 0 || Compare(x, nm1) == 0) continue;
        bool composite = true;
        for (size_t i = 1; i < r; ++i) {
            x = Mod(Mul(x, x), n);
            if (Compare(x, nm1) == 0) { composite = false; break; }
        }
        if (composite) return false;
    }
    return true;
}

static BigInt RandomPrime(size_t bits, const BigInt& e)
{
    for (;;) {
        BigInt c = RandomBits(bits, true, true);
        BigInt cm1 = Sub(c, BigInt::FromWord(1));
        if (ModWord(cm1, e.w[0]) == 0) continue;      // e must not divide p - 1 (e is prime)
        if (ProbablyPrime(c)) return c;
    }
}

bool GenerateRsaKey(RsaKey& key, int bits, std::string& error)
{
    uint8_t probe[4];
    if (!Crypto::RandomBytes(probe, 4)) { error = "the system gave no random numbers"; return false; }
    key.e = BigInt::FromWord(65537);
    for (int attempt = 0; attempt < 16; ++attempt) {
        key.p = RandomPrime((size_t)bits / 2, key.e);
        key.q = RandomPrime((size_t)bits / 2, key.e);
        int c = Compare(key.p, key.q);
        if (c == 0) continue;
        if (c < 0) std::swap(key.p, key.q);           // p > q (the usual CRT layout)
        key.n = Mul(key.p, key.q);
        if (key.n.Bits() != (size_t)bits) continue;
        BigInt one = BigInt::FromWord(1), pm1 = Sub(key.p, one), qm1 = Sub(key.q, one);
        if (!ModInverse(key.e, Mul(pm1, qm1), key.d)) continue;
        key.dp = Mod(key.d, pm1);
        key.dq = Mod(key.d, qm1);
        if (!ModInverse(key.q, key.p, key.qinv)) continue;
        return true;
    }
    error = "couldn't make an RSA key";
    return false;
}

Bytes RsaSignSha256(const RsaKey& key, const uint8_t* data, size_t size)
{
    static const uint8_t kDigestInfo[] = { 0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20 };
    const size_t k = (key.n.Bits() + 7) / 8;
    Bytes hash = Sha256Of(data, size);
    Bytes em(k, 0xFF);
    em[0] = 0x00; em[1] = 0x01;
    size_t t = sizeof(kDigestInfo) + 32;
    em[k - t - 1] = 0x00;
    std::memcpy(&em[k - t], kDigestInfo, sizeof(kDigestInfo));
    std::memcpy(&em[k - 32], hash.data(), 32);
    BigInt m = BigInt::FromBytes(em.data(), em.size());
    // CRT: s = m^d mod n, computed mod p and mod q
    BigInt m1 = PowMod(m, key.dp, key.p), m2 = PowMod(m, key.dq, key.q);
    BigInt diff = Compare(m1, m2) >= 0 ? Sub(m1, m2) : Sub(Add(m1, key.p), Mod(m2, key.p));
    BigInt h = Mod(Mul(key.qinv, diff), key.p);
    BigInt s = Add(m2, Mul(h, key.q));
    return s.ToBytes(k);
}

// =============================================================================
//  DER
// =============================================================================
static void PutLength(Bytes& out, size_t n)
{
    if (n < 0x80) { out.push_back((uint8_t)n); return; }
    uint8_t tmp[8]; int c = 0;
    while (n) { tmp[c++] = (uint8_t)n; n >>= 8; }
    out.push_back((uint8_t)(0x80 | c));
    while (c) out.push_back(tmp[--c]);
}
static Bytes Tlv(uint8_t tag, const Bytes& content)
{
    Bytes out{ tag };
    PutLength(out, content.size());
    out.insert(out.end(), content.begin(), content.end());
    return out;
}
static Bytes Cat(std::initializer_list<Bytes> parts)
{
    Bytes out;
    for (const Bytes& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}
static Bytes Seq(std::initializer_list<Bytes> parts) { return Tlv(0x30, Cat(parts)); }
static Bytes Int(const BigInt& v)
{
    Bytes b = v.ToBytes(1);
    if (b[0] & 0x80) b.insert(b.begin(), 0x00);
    return Tlv(0x02, b);
}
static Bytes IntWord(uint32_t v) { return Int(BigInt::FromWord(v)); }
static Bytes Raw(std::initializer_list<uint8_t> b) { return Bytes(b); }
static Bytes Null() { return Raw({ 0x05, 0x00 }); }
static Bytes OidRsa()    { return Raw({ 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01 }); }
static Bytes OidSha256Rsa() { return Raw({ 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x0B }); }
static Bytes Utf8(const std::string& s) { return Tlv(0x0C, Bytes(s.begin(), s.end())); }

static Bytes RsaPublicKey(const RsaKey& key) { return Seq({ Int(key.n), Int(key.e) }); }

Bytes DerSubjectPublicKeyInfo(const RsaKey& key)
{
    Bytes bits{ 0x00 };                                   // no unused bits
    Bytes pub = RsaPublicKey(key);
    bits.insert(bits.end(), pub.begin(), pub.end());
    return Seq({ Seq({ OidRsa(), Null() }), Tlv(0x03, bits) });
}

static Bytes Time(std::time_t t)
{
    std::tm tm {};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    int year = tm.tm_year + 1900;
    if (year < 2050) {                                    // UTCTime, else GeneralizedTime (RFC 5280)
        std::snprintf(buf, sizeof(buf), "%02d%02d%02d%02d%02d%02dZ", year % 100, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
        return Tlv(0x17, Bytes(buf, buf + std::strlen(buf)));
    }
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d%02d%02d%02dZ", year, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return Tlv(0x18, Bytes(buf, buf + std::strlen(buf)));
}

Bytes SelfSignedCertificate(const RsaKey& key, const std::string& commonName, const std::string& organization, int years)
{
    uint8_t serial[16];
    Crypto::RandomBytes(serial, sizeof(serial));
    serial[0] &= 0x7F; serial[0] |= 0x01;                 // positive, 16 bytes
    Bytes name = Seq({ Tlv(0x31, Seq({ Raw({ 0x06, 0x03, 0x55, 0x04, 0x03 }), Utf8(commonName) })),
                       Tlv(0x31, Seq({ Raw({ 0x06, 0x03, 0x55, 0x04, 0x0A }), Utf8(organization) })) });
    std::time_t now = std::time(nullptr) - 60;
    std::time_t until = now + (std::time_t)years * 365 * 24 * 3600 + (std::time_t)(years / 4) * 24 * 3600;
    Bytes tbs = Seq({ Tlv(0xA0, IntWord(2)),              // version 3
                      Tlv(0x02, Bytes(serial, serial + 16)),
                      Seq({ OidSha256Rsa(), Null() }),
                      name,
                      Seq({ Time(now), Time(until) }),
                      name,
                      DerSubjectPublicKeyInfo(key) });
    Bytes sig{ 0x00 };
    Bytes s = RsaSignSha256(key, tbs.data(), tbs.size());
    sig.insert(sig.end(), s.begin(), s.end());
    return Seq({ tbs, Seq({ OidSha256Rsa(), Null() }), Tlv(0x03, sig) });
}

// A tiny DER reader: one element at a time
struct Der {
    const uint8_t* p; size_t n;
    bool Next(uint8_t& tag, Der& content)
    {
        if (n < 2) return false;
        tag = p[0];
        size_t len = p[1], hdr = 2;
        if (len & 0x80) {
            size_t c = len & 0x7F;
            if (c == 0 || c > 4 || n < 2 + c) return false;
            len = 0;
            for (size_t i = 0; i < c; ++i) len = len << 8 | p[2 + i];
            hdr += c;
        }
        if (n - hdr < len) return false;
        content = { p + hdr, len };
        p += hdr + len; n -= hdr + len;
        return true;
    }
    bool Int(BigInt& v)
    {
        uint8_t tag; Der c{};
        if (!Next(tag, c) || tag != 0x02) return false;
        v = BigInt::FromBytes(c.p, c.n);
        return true;
    }
};

// =============================================================================
//  PEM
// =============================================================================
static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Base64(const uint8_t* data, size_t size)
{
    std::string out;
    for (size_t i = 0; i < size; i += 3) {
        uint32_t v = (uint32_t)data[i] << 16 | (i + 1 < size ? (uint32_t)data[i + 1] << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
        out += kB64[v >> 18 & 63];
        out += kB64[v >> 12 & 63];
        out += i + 1 < size ? kB64[v >> 6 & 63] : '=';
        out += i + 2 < size ? kB64[v & 63] : '=';
    }
    return out;
}

bool FromBase64(const std::string& text, Bytes& out)
{
    out.clear();
    uint32_t v = 0; int bits = 0;
    for (char c : text) {
        if (c == '=' ) break;
        const char* f = std::strchr(kB64, c);
        if (!f || !c) { if (c == '\n' || c == '\r' || c == ' ' || c == '\t') continue; return false; }
        v = v << 6 | (uint32_t)(f - kB64);
        bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((uint8_t)(v >> bits)); }
    }
    return true;
}

static std::string PemBlock(const char* label, const Bytes& der)
{
    std::string b64 = Base64(der.data(), der.size()), out = std::string("-----BEGIN ") + label + "-----\n";
    for (size_t i = 0; i < b64.size(); i += 64) out += b64.substr(i, 64) + "\n";
    return out + "-----END " + label + "-----\n";
}

static bool FindPem(const std::string& text, const char* label, Bytes& der)
{
    std::string begin = std::string("-----BEGIN ") + label + "-----", end = std::string("-----END ") + label + "-----";
    size_t b = text.find(begin);
    if (b == std::string::npos) return false;
    b += begin.size();
    size_t e = text.find(end, b);
    return e != std::string::npos && FromBase64(text.substr(b, e - b), der) && !der.empty();
}

std::string KeyPem(const RsaKey& key, const Bytes& certificate)
{
    Bytes rsa = Seq({ IntWord(0), Int(key.n), Int(key.e), Int(key.d), Int(key.p), Int(key.q), Int(key.dp), Int(key.dq), Int(key.qinv) });
    Bytes pkcs8 = Seq({ Tlv(0x02, Bytes{ 0x00 }), Seq({ OidRsa(), Null() }), Tlv(0x04, rsa) });
    return "# Android signing key made by Brick Engine (a certificate + its private key). Keep it private.\n" +
           PemBlock("CERTIFICATE", certificate) + PemBlock("PRIVATE KEY", pkcs8);
}

bool ReadKeyPem(const std::string& text, RsaKey& key, Bytes& certificate, std::string& error)
{
    Bytes der;
    if (!FindPem(text, "CERTIFICATE", certificate)) { error = "no certificate in the key file"; return false; }
    if (!FindPem(text, "PRIVATE KEY", der)) { error = "no private key (BEGIN PRIVATE KEY) in the key file"; return false; }
    Der all{ der.data(), der.size() }, info{}, alg{}, octets{}, rsaContent{};
    uint8_t tag;
    BigInt version;
    if (!all.Next(tag, info) || tag != 0x30 || !info.Int(version) || !info.Next(tag, alg) || tag != 0x30 ||
        !info.Next(tag, octets) || tag != 0x04 || !octets.Next(tag, rsaContent) || tag != 0x30) {
        error = "the private key isn't an RSA key in PKCS#8 form";
        return false;
    }
    BigInt v;
    if (!rsaContent.Int(v) || !rsaContent.Int(key.n) || !rsaContent.Int(key.e) || !rsaContent.Int(key.d) || !rsaContent.Int(key.p) ||
        !rsaContent.Int(key.q) || !rsaContent.Int(key.dp) || !rsaContent.Int(key.dq) || !rsaContent.Int(key.qinv)) {
        error = "the RSA private key is damaged";
        return false;
    }
    return true;
}

} // namespace Android
} // namespace BE
