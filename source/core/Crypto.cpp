#include "core/Crypto.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstring>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>

namespace crypto {

namespace {
bool g_psOk = false;
std::vector<uint8_t> g_dataKey;
uint32_t g_fallbackState = 0x9E3779B9u;
}

bool init()
{
    g_psOk = R_SUCCEEDED(psInit());
    return g_psOk;
}

void fini()
{
    clearDataKey();
    if (g_psOk) psExit();
    g_psOk = false;
}

std::vector<uint8_t> randomBytes(size_t n)
{
    std::vector<uint8_t> out(n);
    if (g_psOk && R_SUCCEEDED(PS_GenerateRandomBytes(out.data(), n))) return out;
    // Fallback (emulators without ps): mix the tick counter. Not great, but salts
    // and IVs only need to be unique, not secret.
    for (size_t i = 0; i < n; i++) {
        g_fallbackState ^= (uint32_t)svcGetSystemTick();
        g_fallbackState = g_fallbackState * 1664525u + 1013904223u;
        out[i] = (uint8_t)(g_fallbackState >> 24);
    }
    return out;
}

bool secureRandom(uint8_t* out, size_t n)
{
    return g_psOk && R_SUCCEEDED(PS_GenerateRandomBytes(out, n));
}

std::string toHex(const std::vector<uint8_t>& bytes)
{
    static const char* const kDigits = "0123456789abcdef";
    std::string s;
    for (uint8_t b : bytes) { s += kDigits[b >> 4]; s += kDigits[b & 15]; }
    return s;
}

std::vector<uint8_t> fromHex(const std::string& hex)
{
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::vector<uint8_t> out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        int hi = nib(hex[i]), lo = nib(hex[i + 1]);
        if (hi < 0 || lo < 0) return {};
        out.push_back((uint8_t)(hi << 4 | lo));
    }
    return out;
}

std::vector<uint8_t> pbkdf2(const std::string& secret, const std::vector<uint8_t>& salt, int iterations, size_t outLen,
                            const Progress& progress)
{
    // RFC 8018 written out (as mbedtls_pkcs5_pbkdf2_hmac does it) so progress
    // can be reported along the way.
    constexpr size_t kHashLen = 32;
    std::vector<uint8_t> out(outLen);
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    bool ok = info && iterations > 0 && mbedtls_md_setup(&ctx, info, 1) == 0 &&
              mbedtls_md_hmac_starts(&ctx, (const unsigned char*)secret.data(), secret.size()) == 0;
    const size_t blocks = (outLen + kHashLen - 1) / kHashLen;
    unsigned char u[kHashLen], t[kHashLen];
    for (size_t block = 0; ok && block < blocks; block++) {
        const uint32_t n = (uint32_t)block + 1;
        const unsigned char counter[4] = {(unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8),
                                          (unsigned char)n};
        ok = mbedtls_md_hmac_reset(&ctx) == 0 && mbedtls_md_hmac_update(&ctx, salt.data(), salt.size()) == 0 &&
             mbedtls_md_hmac_update(&ctx, counter, 4) == 0 && mbedtls_md_hmac_finish(&ctx, u) == 0;
        memcpy(t, u, kHashLen);
        for (int i = 1; ok && i < iterations; i++) {
            ok = mbedtls_md_hmac_reset(&ctx) == 0 && mbedtls_md_hmac_update(&ctx, u, kHashLen) == 0 &&
                 mbedtls_md_hmac_finish(&ctx, u) == 0;
            for (size_t k = 0; k < kHashLen; k++) t[k] ^= u[k];
            if ((i & 127) == 0) progress.set(((float)block + (float)i / iterations) / blocks);
        }
        const size_t take = std::min(kHashLen, outLen - block * kHashLen);
        memcpy(out.data() + block * kHashLen, t, take);
    }
    mbedtls_platform_zeroize(u, sizeof u);
    mbedtls_platform_zeroize(t, sizeof t);
    mbedtls_md_free(&ctx);
    if (!ok) out.clear();
    progress.set(1.0f);
    return out;
}

bool equal(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
{
    if (a.size() != b.size() || a.empty()) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < a.size(); i++) diff |= a[i] ^ b[i];
    return diff == 0;
}

std::vector<uint8_t> seal(const std::vector<uint8_t>& key, const std::string& plain, const uint8_t* aad, size_t aadLen)
{
    if (key.size() != 32) return {};
    std::vector<uint8_t> out(12 + 16 + plain.size());
    std::vector<uint8_t> iv = randomBytes(12);
    memcpy(out.data(), iv.data(), 12);
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key.data(), 256);
    if (rc == 0)
        rc = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, plain.size(), iv.data(), 12, aad, aadLen,
                                       (const unsigned char*)plain.data(), out.data() + 28, 16, out.data() + 12);
    mbedtls_gcm_free(&gcm);
    if (rc != 0) out.clear();
    return out;
}

bool open(const std::vector<uint8_t>& key, const uint8_t* sealed, size_t len, std::string& plain, const uint8_t* aad,
          size_t aadLen)
{
    if (key.size() != 32 || len < 28) return false;
    plain.assign(len - 28, '\0');
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key.data(), 256);
    if (rc == 0)
        rc = mbedtls_gcm_auth_decrypt(&gcm, len - 28, sealed, 12, aad, aadLen, sealed + 12, 16, sealed + 28,
                                      (unsigned char*)&plain[0]);
    mbedtls_gcm_free(&gcm);
    if (rc != 0) plain.clear();
    return rc == 0;
}

void setDataKey(std::vector<uint8_t> key) { clearDataKey(); g_dataKey = std::move(key); }

void clearDataKey()
{
    if (!g_dataKey.empty()) mbedtls_platform_zeroize(g_dataKey.data(), g_dataKey.size());
    g_dataKey.clear();
}

bool hasDataKey() { return g_dataKey.size() == 32; }
const std::vector<uint8_t>& dataKey() { return g_dataKey; }

} // namespace crypto
