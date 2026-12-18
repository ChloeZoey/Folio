// Host-side unit tests for the Passwords and 2FA Codes logic. Run: tools/test.sh
// The console computes HMACs with mbedtls; here a small reference SHA-1 /
// SHA-256 / SHA-512 stands in (checked by the RFC vectors themselves), and the
// console's crypto self-test (AUTOOPEN=selftest) runs the same vectors
// through mbedtls.
#include "apps/VaultMath.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

int fails = 0;
#define CHECK(cond, ...)                                  \
    do {                                                  \
        if (!(cond)) {                                    \
            fails++;                                      \
            printf("FAIL line %d: ", __LINE__);           \
            printf(__VA_ARGS__);                          \
            printf("\n");                                 \
        }                                                 \
    } while (0)

// ------------------------------------------------------------ reference hashes
namespace ref {
typedef std::vector<uint8_t> Bytes;

uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

// Merkle-Damgard padding: 0x80, zeros, big-endian bit length in lenBytes.
Bytes pad(const Bytes& m, size_t block, size_t lenBytes)
{
    Bytes p = m;
    p.push_back(0x80);
    while (p.size() % block != block - lenBytes) p.push_back(0);
    const uint64_t bits = (uint64_t)m.size() * 8;
    for (size_t i = 0; i < lenBytes; i++) p.push_back(i < lenBytes - 8 ? 0 : (uint8_t)(bits >> (8 * (lenBytes - 1 - i))));
    return p;
}

Bytes sha1(const Bytes& m)
{
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    const Bytes p = pad(m, 64, 8);
    for (size_t off = 0; off < p.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t)p[off + 4 * i] << 24 | (uint32_t)p[off + 4 * i + 1] << 16 | (uint32_t)p[off + 4 * i + 2] << 8 | p[off + 4 * i + 3];
        for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    Bytes out;
    for (uint32_t x : h) for (int s = 24; s >= 0; s -= 8) out.push_back((uint8_t)(x >> s));
    return out;
}

Bytes sha256(const Bytes& m)
{
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98,
        0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
        0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8,
        0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819,
        0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
        0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
        0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    const Bytes p = pad(m, 64, 8);
    for (size_t off = 0; off < p.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t)p[off + 4 * i] << 24 | (uint32_t)p[off + 4 * i + 1] << 16 | (uint32_t)p[off + 4 * i + 2] << 8 | p[off + 4 * i + 3];
        for (int i = 16; i < 64; i++) {
            const uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            const uint32_t S1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25);
            const uint32_t ch = (e & f) ^ (~e & g);
            const uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            const uint32_t S0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22);
            const uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    Bytes out;
    for (uint32_t x : h) for (int s = 24; s >= 0; s -= 8) out.push_back((uint8_t)(x >> s));
    return out;
}

Bytes sha512(const Bytes& m)
{
    static const uint64_t K[80] = {
        0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL, 0x3956c25bf348b538ULL,
        0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL, 0xd807aa98a3030242ULL, 0x12835b0145706fbeULL,
        0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL, 0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL,
        0xc19bf174cf692694ULL, 0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
        0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL, 0x983e5152ee66dfabULL,
        0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL, 0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL,
        0x06ca6351e003826fULL, 0x142929670a0e6e70ULL, 0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL,
        0x53380d139d95b3dfULL, 0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
        0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL, 0xd192e819d6ef5218ULL,
        0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL, 0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL,
        0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL, 0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL,
        0x682e6ff3d6b2b8a3ULL, 0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
        0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL, 0xca273eceea26619cULL,
        0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL, 0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL,
        0x113f9804bef90daeULL, 0x1b710b35131c471bULL, 0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL,
        0x431d67c49c100d4cULL, 0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL};
    uint64_t h[8] = {0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
                     0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL};
    const Bytes p = pad(m, 128, 16);
    for (size_t off = 0; off < p.size(); off += 128) {
        uint64_t w[80];
        for (int i = 0; i < 16; i++) {
            w[i] = 0;
            for (int k = 0; k < 8; k++) w[i] = (w[i] << 8) | p[off + 8 * i + k];
        }
        for (int i = 16; i < 80; i++) {
            const uint64_t s0 = ror64(w[i - 15], 1) ^ ror64(w[i - 15], 8) ^ (w[i - 15] >> 7);
            const uint64_t s1 = ror64(w[i - 2], 19) ^ ror64(w[i - 2], 61) ^ (w[i - 2] >> 6);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint64_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 80; i++) {
            const uint64_t S1 = ror64(e, 14) ^ ror64(e, 18) ^ ror64(e, 41);
            const uint64_t ch = (e & f) ^ (~e & g);
            const uint64_t t1 = hh + S1 + ch + K[i] + w[i];
            const uint64_t S0 = ror64(a, 28) ^ ror64(a, 34) ^ ror64(a, 39);
            const uint64_t mj = (a & b) ^ (a & c) ^ (b & c);
            const uint64_t t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    Bytes out;
    for (uint64_t x : h) for (int s = 56; s >= 0; s -= 8) out.push_back((uint8_t)(x >> s));
    return out;
}

bool hmac(otp::Algo algo, const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t* out,
          size_t* outLen)
{
    Bytes (*H)(const Bytes&) = algo == otp::Algo::SHA1 ? sha1 : algo == otp::Algo::SHA256 ? sha256 : sha512;
    const size_t block = algo == otp::Algo::SHA512 ? 128 : 64;
    Bytes k(key, key + keyLen);
    if (k.size() > block) k = H(k);
    k.resize(block, 0);
    Bytes inner(block), outer(block);
    for (size_t i = 0; i < block; i++) { inner[i] = k[i] ^ 0x36; outer[i] = k[i] ^ 0x5c; }
    inner.insert(inner.end(), msg, msg + msgLen);
    const Bytes ih = H(inner);
    outer.insert(outer.end(), ih.begin(), ih.end());
    const Bytes r = H(outer);
    memcpy(out, r.data(), r.size());
    *outLen = r.size();
    return true;
}

std::string hex(const Bytes& b)
{
    std::string s;
    char buf[3];
    for (uint8_t x : b) { snprintf(buf, sizeof buf, "%02x", x); s += buf; }
    return s;
}
} // namespace ref

std::vector<uint8_t> bytesOf(const char* s) { return std::vector<uint8_t>(s, s + strlen(s)); }

// ------------------------------------------------------------------- tests
void testHashes()
{
    CHECK(ref::hex(ref::sha1(bytesOf("abc"))) == "a9993e364706816aba3e25717850c26c9cd0d89d", "sha1");
    CHECK(ref::hex(ref::sha256(bytesOf("abc"))) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256");
    CHECK(ref::hex(ref::sha512(bytesOf("abc"))).substr(0, 32) == "ddaf35a193617abacc417349ae204131", "sha512");
}

void testHotp()
{
    // RFC 4226 appendix D.
    const uint32_t want[10] = {755224, 287082, 359152, 969429, 338314, 254676, 287922, 162583, 399871, 520489};
    const std::vector<uint8_t> key = bytesOf("12345678901234567890");
    for (uint64_t c = 0; c < 10; c++) {
        uint32_t code = 0;
        CHECK(otp::hotp(ref::hmac, otp::Algo::SHA1, key, c, 6, code) && code == want[c], "hotp(%d) = %u, want %u",
              (int)c, code, want[c]);
    }
    uint32_t code;
    CHECK(!otp::hotp(ref::hmac, otp::Algo::SHA1, {}, 0, 6, code), "empty key refused");
    CHECK(!otp::hotp(ref::hmac, otp::Algo::SHA1, key, 0, 5, code), "5 digits refused");
    CHECK(!otp::hotp(nullptr, otp::Algo::SHA1, key, 0, 6, code), "no hmac refused");
}

void testTotp()
{
    // RFC 6238 appendix B (8 digits, 30 s).
    const struct { int64_t t; uint32_t sha1, sha256, sha512; } v[] = {
        {59, 94287082, 46119246, 90693936},
        {1111111109, 7081804, 68084774, 25091201},
        {1111111111, 14050471, 67062674, 99943326},
        {1234567890, 89005924, 91819424, 93441116},
        {2000000000, 69279037, 90698825, 38618901},
        {20000000000LL, 65353130, 77737706, 47863826},
    };
    const std::vector<uint8_t> k1 = bytesOf("12345678901234567890");
    const std::vector<uint8_t> k256 = bytesOf("12345678901234567890123456789012");
    const std::vector<uint8_t> k512 = bytesOf("1234567890123456789012345678901234567890123456789012345678901234");
    for (const auto& x : v) {
        uint32_t c = 0;
        CHECK(otp::totp(ref::hmac, otp::Algo::SHA1, k1, x.t, 30, 8, c) && c == x.sha1, "totp sha1 t=%lld: %u",
              (long long)x.t, c);
        CHECK(otp::totp(ref::hmac, otp::Algo::SHA256, k256, x.t, 30, 8, c) && c == x.sha256, "totp sha256 t=%lld: %u",
              (long long)x.t, c);
        CHECK(otp::totp(ref::hmac, otp::Algo::SHA512, k512, x.t, 30, 8, c) && c == x.sha512, "totp sha512 t=%lld: %u",
              (long long)x.t, c);
        CHECK(otp::formatCode(x.sha1, 8).size() == 8, "formatCode pads");
    }
    CHECK(otp::formatCode(7081804, 8) == "07081804", "leading zero kept");
    CHECK(otp::groupCode("123456") == "123 456", "group 6");
    CHECK(otp::groupCode("12345678") == "1234 5678", "group 8");
    CHECK(otp::groupCode("1234567") == "123 4567", "group 7");
    CHECK(otp::totpCounter(59, 30) == 1 && otp::totpCounter(60, 30) == 2, "counter");
    CHECK(otp::secondsLeft(59, 30) == 1 && otp::secondsLeft(60, 30) == 30 && otp::secondsLeft(75, 30) == 15, "left");
    CHECK(otp::totpCounter(100, 60) == 1, "period 60");
}

void testBase32()
{
    std::vector<uint8_t> out;
    std::string err;
    CHECK(otp::base32Decode("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", out) && out == bytesOf("12345678901234567890"), "decode");
    CHECK(otp::base32Encode(bytesOf("12345678901234567890")) == "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", "encode");
    // RFC 4648 section 10 vectors, with padding.
    const struct { const char* plain; const char* b32; } v[] = {
        {"f", "MY======"}, {"fo", "MZXQ===="}, {"foo", "MZXW6==="}, {"foob", "MZXW6YQ="}, {"fooba", "MZXW6YTB"},
        {"foobar", "MZXW6YTBOI======"},
    };
    for (const auto& x : v) {
        CHECK(otp::base32Decode(x.b32, out) && out == bytesOf(x.plain), "decode %s", x.b32);
        std::string noPad = x.b32;
        noPad.erase(noPad.find_last_not_of('=') + 1);
        CHECK(otp::base32Encode(bytesOf(x.plain)) == noPad, "encode %s", x.plain);
        CHECK(otp::base32Decode(noPad, out) && out == bytesOf(x.plain), "no padding %s", x.b32);
    }
    CHECK(otp::base32Decode("gezd gnbv gy3t qojq gezd gnbv gy3t qojq", out) && out == bytesOf("12345678901234567890"),
          "lowercase with spaces");
    CHECK(otp::base32Decode("GEZD-GNBV", out), "dashes ignored");
    CHECK(!otp::base32Decode("GEZDGNB1", out, &err) && err.find("1") != std::string::npos, "digit 1: %s", err.c_str());
    CHECK(!otp::base32Decode("GEZDGNB8", out, &err), "digit 8");
    CHECK(!otp::base32Decode("GEZ!", out, &err) && err.find("!") != std::string::npos, "symbol: %s", err.c_str());
    CHECK(!otp::base32Decode("", out, &err) && !err.empty(), "empty");
    CHECK(!otp::base32Decode("   ", out, &err), "blank");
    CHECK(!otp::base32Decode("MY==MY", out, &err), "letters after padding");
    CHECK(!otp::base32Decode("GEZD\xC3\xA9", out, &err), "non-ASCII");
    CHECK(otp::normalizeSecret("jbsw y3dp ehpk 3pxp") == "JBSWY3DPEHPK3PXP", "normalize");
    CHECK(otp::normalizeSecret("MZXW6", &err) == "MZXW6", "short keys are accepted");
    CHECK(otp::normalizeSecret("", &err).empty(), "an empty key isn't");
}

void testUri()
{
    otp::Account a;
    std::string err;
    CHECK(otp::parseUri("otpauth://totp/Example:alice@google.com?secret=JBSWY3DPEHPK3PXP&issuer=Example", a, err), "%s",
          err.c_str());
    CHECK(a.issuer == "Example" && a.name == "alice@google.com" && a.secret == "JBSWY3DPEHPK3PXP", "google example");
    CHECK(a.algo == otp::Algo::SHA1 && a.digits == 6 && a.period == 30 && !a.counterBased, "defaults");

    CHECK(otp::parseUri("  otpauth://totp/ACME%20Co:john.doe%40email.com?secret=HXDMVJECJJWSRB3HWIZR4IFUGFTMXBOZ"
                        "&issuer=ACME%20Co&algorithm=SHA256&digits=8&period=60\n", a, err), "%s", err.c_str());
    CHECK(a.issuer == "ACME Co" && a.name == "john.doe@email.com", "percent label: [%s] [%s]", a.issuer.c_str(),
          a.name.c_str());
    CHECK(a.algo == otp::Algo::SHA256 && a.digits == 8 && a.period == 60, "params");

    CHECK(otp::parseUri("OTPAUTH://TOTP/Prefix%3A%20bob?secret=jbswy3dpehpk3pxp", a, err), "%s", err.c_str());
    CHECK(a.issuer == "Prefix" && a.name == "bob" && a.secret == "JBSWY3DPEHPK3PXP", "encoded colon, lowercase secret");

    CHECK(otp::parseUri("otpauth://totp/LabelIssuer:carol?secret=JBSWY3DPEHPK3PXP&issuer=ParamIssuer", a, err), "%s",
          err.c_str());
    CHECK(a.issuer == "ParamIssuer", "issuer param wins");

    CHECK(otp::parseUri("otpauth://totp/dave?secret=JBSWY3DPEHPK3PXP&algorithm=sha512", a, err), "%s", err.c_str());
    CHECK(a.issuer.empty() && a.name == "dave" && a.algo == otp::Algo::SHA512, "no issuer");

    CHECK(otp::parseUri("otpauth://hotp/Bank:eve?secret=JBSWY3DPEHPK3PXP&counter=42", a, err) && a.counterBased &&
              a.counter == 42, "hotp %s", err.c_str());

    const char* bad[] = {
        "https://example.com/?secret=JBSWY3DPEHPK3PXP",
        "otpauth://totp/x",                                            // no secret
        "otpauth://totp/x?issuer=y",                                   // no secret
        "otpauth://totp/x?secret=",                                    // empty secret
        "otpauth://totp/x?secret=JBSWY3DP1HPK3PXP",                    // bad base32
        "otpauth://totp/x?secret=JBSWY3DPEHPK3PXP&digits=5",
        "otpauth://totp/x?secret=JBSWY3DPEHPK3PXP&digits=abc",
        "otpauth://totp/x?secret=JBSWY3DPEHPK3PXP&digits=9",
        "otpauth://totp/x?secret=JBSWY3DPEHPK3PXP&period=0",
        "otpauth://totp/x?secret=JBSWY3DPEHPK3PXP&period=-30",
        "otpauth://totp/x?secret=JBSWY3DPEHPK3PXP&algorithm=MD5",
        "otpauth://hotp/x?secret=JBSWY3DPEHPK3PXP",                    // no counter
        "otpauth://steam/x?secret=JBSWY3DPEHPK3PXP",
        "otpauth://totp/?secret=JBSWY3DPEHPK3PXP",                     // no name
        "otpauth://totp",
        "",
    };
    for (const char* u : bad) {
        err.clear();
        CHECK(!otp::parseUri(u, a, err) && !err.empty(), "should reject: %s", u);
    }
    CHECK(otp::percentDecode("a%2Bb+c", true) == "a+b c" && otp::percentDecode("a+b", false) == "a+b", "percent");
    CHECK(otp::percentDecode("100%", false) == "100%" && otp::percentDecode("%zz", false) == "%zz", "bad escapes kept");
}

// Deterministic "random" bytes for the generator tests: a counter through
// SHA-256, so every byte value is about equally likely.
struct TestRandom {
    uint64_t n = 0;
    std::vector<uint8_t> pool;
    size_t used = 0;
    bool fill(uint8_t* buf, size_t len)
    {
        for (size_t i = 0; i < len; i++) {
            if (used == pool.size()) {
                std::vector<uint8_t> c(8);
                for (int k = 0; k < 8; k++) c[k] = (uint8_t)(n >> (8 * k));
                n++;
                pool = ref::sha256(c);
                used = 0;
            }
            buf[i] = pool[used++];
        }
        return true;
    }
};

void testGenerator()
{
    // uniformIndex: one byte per call, every value 0-255 in turn: each index
    // comes out exactly 256/n times and only the 256 % n values past the last
    // full multiple are rejected.
    for (size_t n : {3, 10, 62, 85, 94}) {
        std::vector<int> counts(n, 0);
        int rejected = 0;
        for (int v = 0; v < 256; v++) {
            bool first = true;
            pwgen::ByteSource one = [&](uint8_t* buf, size_t len) {
                if (!first) { rejected++; return false; }   // a rejected value: stop
                first = false;
                for (size_t i = 0; i < len; i++) buf[i] = (uint8_t)v;
                return true;
            };
            size_t idx;
            if (pwgen::uniformIndex(one, n, idx)) counts[idx]++;
        }
        const int per = 256 / (int)n;
        bool even = true;
        for (int c : counts) even = even && c == per;
        CHECK(even && rejected == 256 % (int)n, "exactly uniform for n=%d (rejected %d)", (int)n, rejected);
    }
    size_t idx;
    CHECK(!pwgen::uniformIndex([](uint8_t*, size_t) { return false; }, 10, idx), "failing source");
    CHECK(!pwgen::uniformIndex([](uint8_t* b, size_t n) { memset(b, 0xFF, n); return true; }, 10, idx), "stuck source");
    CHECK(!pwgen::uniformIndex(nullptr, 10, idx) && !pwgen::uniformIndex([](uint8_t*, size_t) { return true; }, 0, idx),
          "bad args");

    TestRandom tr;
    pwgen::ByteSource rnd = [&](uint8_t* b, size_t n) { return tr.fill(b, n); };
    pwgen::Options o;
    std::string pw;

    // Lengths, clamped to 8..64.
    for (int len : {1, 8, 9, 20, 33, 64, 100}) {
        o.length = len;
        CHECK(pwgen::generate(o, rnd, pw) && (int)pw.size() == std::max(8, std::min(64, len)), "length %d -> %d", len,
              (int)pw.size());
    }

    // Character sets: only allowed characters, at least one of each class.
    struct SetCase { bool letters, digits, symbols, avoid; };
    const SetCase cases[] = {{true, false, false, false}, {false, true, false, false}, {false, false, true, false},
                             {true, true, false, true},   {true, true, true, true},    {true, true, true, false}};
    for (const SetCase& c : cases) {
        o = pwgen::Options();
        o.letters = c.letters; o.digits = c.digits; o.symbols = c.symbols; o.avoidLookAlike = c.avoid;
        o.length = 12;
        const std::vector<std::string> cls = pwgen::classes(o);
        std::string all;
        for (const auto& s : cls) all += s;
        for (int i = 0; i < 300; i++) {
            if (!pwgen::generate(o, rnd, pw)) { CHECK(false, "generate"); break; }
            bool ok = true;
            for (char ch : pw) ok = ok && all.find(ch) != std::string::npos;
            for (const auto& s : cls) ok = ok && pw.find_first_of(s) != std::string::npos;
            if (c.avoid) ok = ok && pw.find_first_of(pwgen::kLookAlike) == std::string::npos;
            if (!c.letters) ok = ok && pw.find_first_of("abcxyzABCXYZ") == std::string::npos;
            if (!c.digits) ok = ok && pw.find_first_of("0123456789") == std::string::npos;
            if (!ok) { CHECK(false, "bad password %s", pw.c_str()); break; }
        }
    }
    o = pwgen::Options();
    o.letters = o.digits = o.symbols = false;
    CHECK(!pwgen::generate(o, rnd, pw) && pw.empty(), "nothing selected");
    o = pwgen::Options();
    CHECK(!pwgen::generate(o, [](uint8_t*, size_t) { return false; }, pw), "no random source");

    // Look-alikes: present without the option, absent with it.
    o = pwgen::Options();
    o.avoidLookAlike = false;
    std::string seen;
    for (int i = 0; i < 200; i++) { pwgen::generate(o, rnd, pw); seen += pw; }
    CHECK(seen.find_first_of(pwgen::kLookAlike) != std::string::npos, "look-alikes appear when allowed");

    // No bias: character frequencies over many passwords, chi-square against
    // uniform (letters + digits, 62 symbols: 61 degrees of freedom; 99.9%
    // critical value ~100).
    o = pwgen::Options();
    o.symbols = false;
    o.avoidLookAlike = false;
    o.length = 64;
    std::map<char, long> freq;
    long total = 0;
    for (int i = 0; i < 3000; i++) {
        pwgen::generate(o, rnd, pw);
        for (char ch : pw) { freq[ch]++; total++; }
    }
    CHECK(freq.size() == 62, "all 62 characters seen (%d)", (int)freq.size());
    const double expect = (double)total / 62;
    double chi = 0;
    for (auto& kv : freq) chi += (kv.second - expect) * (kv.second - expect) / expect;
    CHECK(chi < 100.0, "chi-square %.1f over %ld characters", chi, total);
    // And a biased source (modulo instead of rejection) would be caught: with
    // n = 62, values 0..7 would come up 5/4 as often. Sanity-check the test's power.
    {
        std::vector<long> m(62, 0);
        TestRandom t2;
        long tot = 0;
        for (int i = 0; i < 192000; i++) { uint8_t b; t2.fill(&b, 1); m[b % 62]++; tot++; }
        double c2 = 0;
        const double e = (double)tot / 62;
        for (long x : m) c2 += (x - e) * (x - e) / e;
        CHECK(c2 > 100.0, "modulo bias would be detected (chi %.1f)", c2);
    }
}


void testPassphrase()
{
    // Entropy of random passwords: one class is exact, log2(26^L).
    pwgen::Options o;
    o.letters = true; o.digits = false; o.symbols = false; o.avoidLookAlike = false; o.length = 10;
    // Letters are two classes (lower and upper, each required): 52^10 minus
    // the all-lower and all-upper ones.
    const double want = log2(pow(52.0, 10) - 2 * pow(26.0, 10));
    CHECK(fabs(pwgen::entropy(o) - want) < 1e-6, "letters entropy %.4f vs %.4f", pwgen::entropy(o), want);
    o.letters = false; o.digits = true;
    CHECK(fabs(pwgen::entropy(o) - 10 * log2(10.0)) < 1e-9, "digits only %.4f", pwgen::entropy(o));
    o = pwgen::Options();
    o.symbols = false; o.avoidLookAlike = true; o.length = 8;
    // lower 24 (no l o), upper 24 (no I O), digits 8 (no 0 1): inclusion-exclusion by hand.
    const double L = 24, U = 24, D = 8, T = L + U + D;
    const double count = pow(T, 8) - pow(U + D, 8) - pow(L + D, 8) - pow(L + U, 8) + pow(D, 8) + pow(U, 8) + pow(L, 8);
    CHECK(pwgen::classes(o).size() == 3 && pwgen::classes(o)[0].size() == 24 && pwgen::classes(o)[1].size() == 24 &&
              pwgen::classes(o)[2].size() == 8, "class sizes without look-alikes");
    CHECK(fabs(pwgen::entropy(o) - log2(count)) < 1e-6, "inclusion-exclusion %.4f vs %.4f", pwgen::entropy(o), log2(count));
    o = pwgen::Options();
    o.length = 20;
    CHECK(pwgen::entropy(o) > 120 && pwgen::entropy(o) < 20 * log2(94.0), "default 20 chars: %.1f bits", pwgen::entropy(o));
    o.letters = o.digits = o.symbols = false;
    CHECK(pwgen::entropy(o) == 0, "nothing selected");

    // Passphrase entropy: words * log2(7776) (= 12.925 bits a word).
    pwgen::PhraseOptions p;
    CHECK(fabs(pwgen::passphraseEntropy(p, 7776) - 5 * log2(7776.0)) < 1e-9, "5 words %.3f", pwgen::passphraseEntropy(p, 7776));
    p.words = 3;
    CHECK(fabs(pwgen::passphraseEntropy(p, 7776) - 38.77) < 0.01, "3 words");
    p.addExtra = true;
    CHECK(fabs(pwgen::passphraseEntropy(p, 7776) - (3 * log2(7776.0) + log2(24.0) + log2(3.0))) < 1e-9, "extra");
    p.capitalize = true;
    p.separator = 3;
    CHECK(fabs(pwgen::passphraseEntropy(p, 7776) - (3 * log2(7776.0) + log2(24.0) + log2(3.0))) < 1e-9,
          "capitals and separator add nothing");
    p.words = 50;
    CHECK(fabs(pwgen::passphraseEntropy(pwgen::PhraseOptions{10, 0, false, false}, 7776) - 10 * log2(7776.0)) < 1e-9 &&
              fabs(pwgen::passphraseEntropy(p, 7776) - pwgen::passphraseEntropy(pwgen::PhraseOptions{10, 3, true, true}, 7776)) < 1e-9,
          "clamped to 10 words");
    CHECK(std::string(pwgen::entropyLabel(30)) == "Weak" && std::string(pwgen::entropyLabel(50)) == "Fair" &&
              std::string(pwgen::entropyLabel(70)) == "Good" && std::string(pwgen::entropyLabel(90)) == "Strong", "labels");
    CHECK(std::string(pwgen::entropyLabel(pwgen::passphraseEntropy(pwgen::PhraseOptions(), 7776))) == "Good", "5 words: Good");

    // Format and options.
    std::vector<std::string> list;
    for (int i = 0; i < 7776; i++) list.push_back("w" + std::to_string(i));
    TestRandom tr;
    pwgen::ByteSource rnd = [&](uint8_t* b, size_t n) { return tr.fill(b, n); };
    std::string out;
    for (int words = 1; words <= 12; words++) {
        for (int sep = 0; sep < pwgen::kSeparatorCount; sep++) {
            pwgen::PhraseOptions q;
            q.words = words; q.separator = sep;
            if (!pwgen::passphrase(q, list, rnd, out)) { CHECK(false, "passphrase"); continue; }
            const int n = std::max(3, std::min(10, words));
            const std::string sp = pwgen::kSeparators[sep];
            if (!sp.empty()) {
                int count = 0;
                for (size_t at = out.find(sp); at != std::string::npos; at = out.find(sp, at + 1)) count++;
                CHECK(count == n - 1, "%d words sep '%s': %s", n, sp.c_str(), out.c_str());
            } else {
                int count = 0;
                for (char ch : out) count += ch == 'w';
                CHECK(count == n, "no separator: %s", out.c_str());
            }
        }
    }
    std::vector<std::string> real = {"abacus", "badge", "cactus", "dazzle"};
    pwgen::PhraseOptions cap;
    cap.capitalize = true; cap.separator = 1; cap.words = 4;
    CHECK(pwgen::passphrase(cap, real, rnd, out), "capitals");
    {
        bool ok = true;
        size_t start = 0;
        while (start < out.size()) {
            ok = ok && isupper((unsigned char)out[start]);
            const size_t dash = out.find('-', start);
            if (dash == std::string::npos) break;
            start = dash + 1;
        }
        CHECK(ok, "every word capitalized: %s", out.c_str());
    }
    pwgen::PhraseOptions ex;
    ex.addExtra = true; ex.separator = 0;
    for (int i = 0; i < 200; i++) {
        pwgen::passphrase(ex, real, rnd, out);
        int extras = 0;
        for (char ch : out) extras += strchr(pwgen::kExtraChars, ch) != nullptr;
        if (extras != 1) { CHECK(false, "one extra character: %s", out.c_str()); break; }
    }
    CHECK(!pwgen::passphrase(pwgen::PhraseOptions(), {}, rnd, out), "empty list");
    CHECK(!pwgen::passphrase(pwgen::PhraseOptions(), real, [](uint8_t*, size_t) { return false; }, out) && out.empty(),
          "no random source");

    // Uniform word choice: 2-byte values, every value 0-65535 once: each of the
    // 7776 words exactly 8 times, and only 65536 % 7776 = 3328 values rejected.
    {
        std::vector<int> counts(7776, 0);
        int rejected = 0;
        for (int v = 0; v < 65536; v++) {
            bool first = true;
            pwgen::ByteSource two = [&](uint8_t* buf, size_t len) {
                if (!first) { rejected++; return false; }
                first = false;
                for (size_t i = 0; i + 1 < len; i += 2) { buf[i] = (uint8_t)(v >> 8); buf[i + 1] = (uint8_t)v; }
                return true;
            };
            size_t idx;
            if (pwgen::uniformIndex(two, 7776, idx)) counts[idx]++;
        }
        bool even = true;
        for (int c : counts) even = even && c == 8;
        CHECK(even && rejected == 3328, "7776 words exactly uniform (rejected %d)", rejected);
    }
    // And statistically, through passphrase(): word frequencies over many draws.
    {
        std::vector<std::string> small;
        for (int i = 0; i < 300; i++) small.push_back(std::to_string(i));
        std::vector<long> f(300, 0);
        long total = 0;
        pwgen::PhraseOptions q;
        q.words = 10;
        for (int i = 0; i < 9000; i++) {
            pwgen::passphrase(q, small, rnd, out);
            size_t start = 0;
            while (true) {
                const size_t sp = out.find(' ', start);
                f[atoi(out.substr(start, sp - start).c_str())]++;
                total++;
                if (sp == std::string::npos) break;
                start = sp + 1;
            }
        }
        const double e = (double)total / 300;
        double chi = 0;
        for (long x : f) chi += (x - e) * (x - e) / e;
        // 299 degrees of freedom: 99.9% critical value ~ 386.
        CHECK(total == 90000 && chi < 386, "word choice chi-square %.1f", chi);
    }
    // 4-byte values for big lists.
    size_t idx;
    CHECK(pwgen::uniformIndex(rnd, 100000, idx) && idx < 100000, "n > 65536");
    CHECK(!pwgen::uniformIndex(rnd, (size_t)(1ULL << 33), idx), "n > 2^32 refused");
}

void testTime()
{
    // 2026-12-17 12:00:00 local on the console clock (ms since 1900).
    const uint64_t unix = 1797508800ULL;   // 2026-12-17 12:00:00 UTC
    const uint64_t console = (unix + 2208988800ULL) * 1000ULL;
    CHECK(vaulttime::utcMs(console, 0, 0) == (int64_t)unix * 1000, "UTC zone");
    // Console in New York (UTC-5): local noon is 17:00 UTC.
    CHECK(vaulttime::utcMs(console, -300, 0) == (int64_t)(unix + 5 * 3600) * 1000, "UTC-5");
    // Summer time in Berlin (UTC+1 plus DST = +120 minutes).
    CHECK(vaulttime::utcMs(console, 120, 0) == (int64_t)(unix - 2 * 3600) * 1000, "UTC+2");
    // India, +5:30
    CHECK(vaulttime::utcMs(console, 330, 0) == (int64_t)(unix - 330 * 60) * 1000, "UTC+5:30");
    // Clock correction: the console runs 42 s slow, so add 42.
    CHECK(vaulttime::utcMs(console, 0, 42) == (int64_t)(unix + 42) * 1000, "correction +42");
    CHECK(vaulttime::utcMs(console + 500, -300, -7) == (int64_t)(unix + 5 * 3600 - 7) * 1000 + 500, "ms kept");
    CHECK(vaulttime::formatUtc((int64_t)unix * 1000 + 3723000) == "13:02:03 UTC", "format %s",
          vaulttime::formatUtc((int64_t)unix * 1000 + 3723000).c_str());
    // A TOTP code from the corrected UTC equals the code for the true time.
    const std::vector<uint8_t> k = bytesOf("12345678901234567890");
    uint32_t a = 0, b = 0;
    const int64_t t = vaulttime::utcMs((1111111109ULL + 2208988800ULL - 3600) * 1000ULL, -60, 0) / 1000;
    otp::totp(ref::hmac, otp::Algo::SHA1, k, t, 30, 8, a);
    otp::totp(ref::hmac, otp::Algo::SHA1, k, 1111111109, 30, 8, b);
    CHECK(a == b && a == 7081804, "zone-corrected TOTP %u", a);
}

int main()
{
    testHashes();
    testHotp();
    testTotp();
    testBase32();
    testUri();
    testGenerator();
    testPassphrase();
    testTime();
    if (fails) {
        printf("vault_test: %d failure(s)\n", fails);
        return 1;
    }
    printf("vault_test: all passed\n");
    return 0;
}
