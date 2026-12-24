#include "Core/Crypto.h"
#include <cstring>
#include <fstream>
#include <sstream>
#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  extern "C" BOOLEAN NTAPI SystemFunction036(PVOID buffer, ULONG length);   // RtlGenRandom (advapi32)
#else
  #include <fcntl.h>
  #include <unistd.h>
  #include <sys/random.h>
#endif

namespace BE {
namespace Crypto {

static inline uint32_t Rotl(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }
static inline uint32_t Load32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

#define BE_QR(a, b, c, d) \
    a += b; d ^= a; d = Rotl(d, 16); c += d; b ^= c; b = Rotl(b, 12); \
    a += b; d ^= a; d = Rotl(d, 8);  c += d; b ^= c; b = Rotl(b, 7);

static void Block(const uint32_t in[16], uint8_t out[64])
{
    uint32_t x[16];
    std::memcpy(x, in, sizeof(x));
    for (int i = 0; i < 10; ++i) {
        BE_QR(x[0], x[4], x[8],  x[12]) BE_QR(x[1], x[5], x[9],  x[13])
        BE_QR(x[2], x[6], x[10], x[14]) BE_QR(x[3], x[7], x[11], x[15])
        BE_QR(x[0], x[5], x[10], x[15]) BE_QR(x[1], x[6], x[11], x[12])
        BE_QR(x[2], x[7], x[8],  x[13]) BE_QR(x[3], x[4], x[9],  x[14])
    }
    for (int i = 0; i < 16; ++i) {
        uint32_t v = x[i] + in[i];
        out[i * 4] = (uint8_t)v; out[i * 4 + 1] = (uint8_t)(v >> 8); out[i * 4 + 2] = (uint8_t)(v >> 16); out[i * 4 + 3] = (uint8_t)(v >> 24);
    }
}
#undef BE_QR

void ChaCha20(const uint8_t* key, const uint8_t* nonce, uint32_t counter, uint8_t* data, size_t size)
{
    uint32_t state[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 };   // "expand 32-byte k"
    for (int i = 0; i < 8; ++i) state[4 + i] = Load32(key + i * 4);
    state[12] = counter;
    for (int i = 0; i < 3; ++i) state[13 + i] = Load32(nonce + i * 4);
    uint8_t stream[64];
    for (size_t done = 0; done < size; done += 64) {
        Block(state, stream);
        size_t n = size - done < 64 ? size - done : 64;
        for (size_t i = 0; i < n; ++i) data[done + i] ^= stream[i];
        ++state[12];
    }
}

bool RandomBytes(uint8_t* out, size_t size)
{
#if defined(_WIN32)
    return SystemFunction036(out, (ULONG)size) != FALSE;
#else
    size_t done = 0;
    while (done < size) {
        ssize_t n = getrandom(out + done, size - done, 0);
        if (n <= 0) break;
        done += (size_t)n;
    }
    if (done == size) return true;
    int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    while (done < size) {
        ssize_t n = ::read(fd, out + done, size - done);
        if (n <= 0) break;
        done += (size_t)n;
    }
    ::close(fd);
    return done == size;
#endif
}

std::string ToHex(const uint8_t* data, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < size; ++i) { s += digits[data[i] >> 4]; s += digits[data[i] & 15]; }
    return s;
}

static int HexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool FromHex(const std::string& text, uint8_t* out, size_t size)
{
    size_t b = text.find_first_not_of(" \t\r\n"), e = text.find_last_not_of(" \t\r\n");
    if (b == std::string::npos || e - b + 1 != size * 2) return false;
    for (size_t i = 0; i < size; ++i) {
        int hi = HexDigit(text[b + i * 2]), lo = HexDigit(text[b + i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)(hi << 4 | lo);
    }
    return true;
}

std::string KeyFileText(const uint8_t* key)
{
    return "BRICKKEY 1\n" + ToHex(key, kKeySize) + "\n"
           "# The key of an encrypted Brick Engine game. Whoever has this file can open the game's files.\n";
}

bool ReadKeyFile(const std::string& path, uint8_t* key, std::string& error)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "can't open the key file " + path; return false; }
    std::string first, second;
    std::getline(in, first);
    std::getline(in, second);
    if (first.rfind("BRICKKEY", 0) != 0 || !FromHex(second, key, kKeySize)) { error = path + " isn't a Brick Engine key file"; return false; }
    return true;
}

} // namespace Crypto
} // namespace BE
