#pragma once
// Small wrappers over mbedtls and the console's random number service.

#include <cstdint>
#include <string>
#include <vector>

#include "core/Busy.hpp"

namespace crypto {

bool init();
void fini();

std::vector<uint8_t> randomBytes(size_t n);
// Random bytes from the console's PS service only (no fallback): false if
// it isn't available. For secrets such as generated passwords.
bool secureRandom(uint8_t* out, size_t n);
std::string toHex(const std::vector<uint8_t>& bytes);
std::vector<uint8_t> fromHex(const std::string& hex);

// PBKDF2-HMAC-SHA256. Slow on purpose: reports how far along it is.
std::vector<uint8_t> pbkdf2(const std::string& secret, const std::vector<uint8_t>& salt, int iterations, size_t outLen,
                            const Progress& progress = Progress());

// Constant-time comparison.
bool equal(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b);

// AES-256-GCM. Sealed format: 12-byte IV | 16-byte tag | ciphertext.
// Optional additional data (aad) is authenticated but not stored (the
// Passwords vault binds its file header this way).
std::vector<uint8_t> seal(const std::vector<uint8_t>& key, const std::string& plain, const uint8_t* aad = nullptr,
                          size_t aadLen = 0);
bool open(const std::vector<uint8_t>& key, const uint8_t* sealed, size_t len, std::string& plain,
          const uint8_t* aad = nullptr, size_t aadLen = 0);

// The key for encrypted data files, held in memory after unlocking.
void setDataKey(std::vector<uint8_t> key);
void clearDataKey();
bool hasDataKey();
const std::vector<uint8_t>& dataKey();

} // namespace crypto
