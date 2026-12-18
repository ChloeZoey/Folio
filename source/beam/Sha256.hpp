#pragma once
// SHA-256, HMAC-SHA256 and PBKDF2 in plain C++ for Beam's pairing code (the
// 3DS build has mbedtls, but this one also runs in the host tests).

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace beam {

using Digest = std::array<uint8_t, 32>;

class Sha256 {
public:
    Sha256();
    void update(const void* data, size_t n);
    Digest finish();

private:
    void block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t buf_[64];
    size_t used_ = 0;
    uint64_t total_ = 0;
};

Digest sha256(const void* data, size_t n);
Digest hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen);
inline Digest hmacSha256(const std::vector<uint8_t>& key, const std::vector<uint8_t>& msg)
{
    return hmacSha256(key.data(), key.size(), msg.data(), msg.size());
}
std::vector<uint8_t> pbkdf2Sha256(const std::string& password, const std::string& salt, int iterations, size_t len);
std::string toHex(const uint8_t* p, size_t n);
// Equal contents, in time that doesn't depend on where they differ.
bool sameBytes(const uint8_t* a, const uint8_t* b, size_t n);

} // namespace beam
