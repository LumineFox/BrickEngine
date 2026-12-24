// =============================================================================
//  Crypto.h  -  what game encryption needs: the ChaCha20 cipher (RFC 8439), random bytes
//  from the OS, and the key file format. Written here so the engine needs no crypto library.
//
//  A built game's archive (.brickpak) can be encrypted with a 32-byte key (Build window >
//  Encrypt the game files). The game gets the key from its launcher (--key <hex>), a key file
//  (--key-file <path>, or <game>.brickkey next to it). See Files::SetArchiveKey.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace BE {
namespace Crypto {

const size_t kKeySize = 32;

// XORs data with the ChaCha20 key stream for (key, nonce), starting at block 'counter' (64 bytes each).
// The same call encrypts and decrypts. key: 32 bytes, nonce: 12 bytes.
void ChaCha20(const uint8_t* key, const uint8_t* nonce, uint32_t counter, uint8_t* data, size_t size);

// Random bytes from the operating system (Linux: getrandom / /dev/urandom, Windows: RtlGenRandom)
bool RandomBytes(uint8_t* out, size_t size);

// "a1b2..." <-> bytes. FromHex is false unless the text is exactly 2 * size hex digits (spaces around are fine).
std::string ToHex(const uint8_t* data, size_t size);
bool FromHex(const std::string& text, uint8_t* out, size_t size);

// Key files: "BRICKKEY 1" on the first line, the key as 64 hex digits on the second
std::string KeyFileText(const uint8_t* key);
bool ReadKeyFile(const std::string& path, uint8_t* key, std::string& error);

} // namespace Crypto
} // namespace BE
