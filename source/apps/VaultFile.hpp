#pragma once
// The inner encryption layer of the Passwords and 2FA Codes files
// (passwords.vault, codes.vault). Pure logic; the cryptography is passed in
// (mbedtls on the console via core/Crypto, OpenSSL in tests/vault_test.cpp).
//
// File (inner layer):
//   "FVLT" | version (1) | kdf (1 = PBKDF2-HMAC-SHA256) | iterations (u32, big-endian)
//   | salt length (1 byte, 16-64) | salt | sealed
// sealed = AES-256-GCM of the JSON with a fresh 12-byte nonce per save:
//   nonce (12) | tag (16) | ciphertext, with the whole header as additional
//   authenticated data, so the iteration count or salt can't be altered
//   unnoticed. The key is PBKDF2(app password, salt, iterations). A wrong
//   password shows as a GCM authentication failure: no password hash is stored.
//
// Outer layer (only while Folio's data encryption is on): core/PrivateStore
// writes the inner bytes as "PKE1" | sealed with Folio's data key, like every
// other private file. wrapOuter/unwrapOuter reproduce that format for tests.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vaultfile {

using Key = std::vector<uint8_t>;

struct Crypto {
    // 32-byte key from the password (PBKDF2-HMAC-SHA256).
    std::function<Key(const std::string& password, const std::vector<uint8_t>& salt, uint32_t iterations)> kdf;
    // nonce | tag | ciphertext, or empty on failure.
    std::function<std::vector<uint8_t>(const Key& key, const std::string& plain, const uint8_t* aad, size_t aadLen)>
        seal;
    std::function<bool(const Key& key, const uint8_t* sealed, size_t len, std::string& plain, const uint8_t* aad,
                       size_t aadLen)>
        open;
};

// About 1 s on an Old 3DS (Folio's lock uses 10000 for ~0.5 s).
constexpr uint32_t kIterations = 20000;
constexpr uint32_t kMinIterations = 1000, kMaxIterations = 5000000;
constexpr size_t kSaltLen = 16;
constexpr char kMagic[4] = {'F', 'V', 'L', 'T'};
constexpr char kOuterMagic[4] = {'P', 'K', 'E', '1'};

struct Header {
    uint8_t version = 1;
    uint8_t kdf = 1;                    // 1 = PBKDF2-HMAC-SHA256
    uint32_t iterations = kIterations;
    std::vector<uint8_t> salt;          // kSaltLen random bytes
};

std::string encodeHeader(const Header& h);
// Reads the header at the start of an inner file; headerLen is where the
// sealed part starts. False (with a reason) if it isn't a valid vault file.
bool parseHeader(const std::string& file, Header& h, size_t& headerLen, std::string* error = nullptr);
bool isVault(const std::string& file);   // starts with the magic

// Encrypts plain under key (derived for h) into a whole inner file; empty on failure.
std::string seal(const Crypto& c, const Key& key, const Header& h, const std::string& plain);

enum class Open { Ok, NotVault, BadHeader, WrongKey };   // WrongKey: wrong password or damaged
Open open(const Crypto& c, const Key& key, const std::string& file, std::string& plain);
// Derives the key from the password (slow) and opens; the key is returned
// for saving later.
Open unlock(const Crypto& c, const std::string& password, const std::string& file, std::string& plain, Key& key);

// --- outer layer (as core/PrivateStore writes it), for tests -------------
bool hasOuter(const std::string& file);
std::string wrapOuter(const Crypto& c, const Key& dataKey, const std::string& inner);
bool unwrapOuter(const Crypto& c, const Key& dataKey, const std::string& file, std::string& inner);

// --- password strength hint -------------------------------------------------
// Rough, for a hint only: 0 too short (< 8), 1 weak, 2 fair, 3 good, 4 strong,
// from the length and the kinds of characters used.
int strength(const std::string& password);
const char* strengthName(int s);

} // namespace vaultfile
