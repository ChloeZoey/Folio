#pragma once
// Pure logic for the Passwords and 2FA Codes apps (no 3DS APIs, host-tested
// in tests/vault_test.cpp): Base32, otpauth:// URIs, HOTP/TOTP (RFC 4226 /
// RFC 6238), the password generator and UTC from the console clock.
//
// The HMAC itself is passed in: on the console it is mbedtls (see
// apps/VaultStore.cpp), in the host tests a small reference implementation.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "core/SecureMem.hpp"

namespace otp {

enum class Algo { SHA1 = 0, SHA256 = 1, SHA512 = 2 };
const char* algoName(Algo a);   // "SHA1"

// HMAC-<algo>(key, msg) into out (room for 64 bytes); sets outLen. False on error.
using HmacFn = bool (*)(Algo algo, const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen,
                        uint8_t* out, size_t* outLen);

// Base32 (RFC 4648). Spaces, dashes and '=' padding are ignored, lowercase is
// accepted. False (with a message for the user) on anything else.
bool base32Decode(const std::string& in, std::vector<uint8_t>& out, std::string* error = nullptr);
std::string base32Encode(const std::vector<uint8_t>& bytes);   // uppercase, no padding
// The secret as stored: uppercase, no spaces or padding. Empty if invalid.
SecureString normalizeSecret(const std::string& in, std::string* error = nullptr);

// RFC 4226 HOTP. digits 6-8. False if the HMAC fails or the key is empty.
bool hotp(HmacFn hmac, Algo algo, const std::vector<uint8_t>& key, uint64_t counter, int digits, uint32_t& code);
// RFC 6238: the counter for a time, and seconds left in its period.
uint64_t totpCounter(int64_t unixSeconds, int period);
int secondsLeft(int64_t unixSeconds, int period);
bool totp(HmacFn hmac, Algo algo, const std::vector<uint8_t>& key, int64_t unixSeconds, int period, int digits,
          uint32_t& code);

// "012345"; grouped for reading: "012 345", "0123 4567", 7 digits "012 3456".
std::string formatCode(uint32_t code, int digits);
std::string groupCode(const std::string& digits);

struct Account {             // the strings wipe themselves (core/SecureMem.hpp)
    SecureString issuer;     // "GitHub"
    SecureString name;       // "sam@example.com"
    SecureString secret;     // normalized Base32
    Algo algo = Algo::SHA1;
    int digits = 6;
    int period = 30;         // TOTP
    bool counterBased = false;   // HOTP
    uint64_t counter = 0;        // HOTP: the next counter to use
};

// otpauth://totp/Issuer:name?secret=...&issuer=...&algorithm=SHA1&digits=6&period=30
// (and otpauth://hotp/...&counter=N). Leading/trailing spaces are ignored.
bool parseUri(const std::string& uri, Account& out, std::string& error);
std::string percentDecode(const std::string& s, bool plusIsSpace);

bool validDigits(int d);    // 6, 7 or 8
bool validPeriod(int p);    // 10 to 300 seconds

} // namespace otp

namespace pwgen {

struct Options {
    int length = 20;              // kMinLength..kMaxLength
    bool letters = true;          // a-z and A-Z
    bool digits = true;
    bool symbols = true;
    bool avoidLookAlike = true;   // no I l 1 | O 0 o
};
constexpr int kMinLength = 8, kMaxLength = 64;

extern const char* const kLookAlike;   // characters left out by avoidLookAlike

// Fills buf with random bytes; false if no secure random source is available.
using ByteSource = std::function<bool(uint8_t* buf, size_t n)>;

// The character classes Options selects, each without look-alikes if asked.
std::vector<std::string> classes(const Options& o);

// A uniform index below n (1 to 2^32) by rejection sampling: values are read
// as 1, 2 or 4 big-endian bytes (as few as n needs), and those at or above the
// largest multiple of n are thrown away, so there is no modulo bias.
bool uniformIndex(const ByteSource& rnd, size_t n, size_t& out);

// A password of o.length characters drawn uniformly from the selected
// classes, with at least one of each (passwords missing one are drawn again,
// so the result stays uniform over the passwords that qualify). False if no
// class is selected or the random source fails.
bool generate(const Options& o, const ByteSource& rnd, std::string& out);

// Bits of entropy of generate(o): log2 of the number of passwords it can
// produce with equal chance (inclusion-exclusion over the required classes).
double entropy(const Options& o);

// Passphrases: words drawn uniformly from a list (the EFF large wordlist,
// romfs/eff_large_wordlist.txt, 7,776 words).
struct PhraseOptions {
    int words = 5;                // kMinWords..kMaxWords
    int separator = 0;            // index into kSeparators
    bool capitalize = false;      // Every Word Capitalized
    bool addExtra = false;        // one random digit or symbol after a random word
};
constexpr int kMinWords = 3, kMaxWords = 10;
constexpr int kSeparatorCount = 5;
extern const char* const kSeparators[kSeparatorCount];       // " ", "-", ".", "_", ""
extern const char* const kSeparatorNames[kSeparatorCount];   // "Space", "-", ".", "_", "None"
extern const char* const kExtraChars;                         // digits and symbols for addExtra

bool passphrase(const PhraseOptions& o, const std::vector<std::string>& list, const ByteSource& rnd,
                std::string& out);
// log2(list size) per word, plus the extra character and where it went.
double passphraseEntropy(const PhraseOptions& o, size_t listSize);

// "Weak" (< 45 bits), "Fair" (< 60), "Good" (< 80), "Strong".
const char* entropyLabel(double bits);

} // namespace pwgen

namespace vaulttime {

// osGetTime() counts milliseconds of *local* time since 1900. Unix
// milliseconds (UTC) from it, given the time zone set in Folio (minutes east
// of UTC, daylight saving already added) and a manual correction in seconds.
int64_t utcMs(uint64_t consoleMs, int zoneOffsetMinutes, int correctionSeconds);

// "14:03:27 UTC"
std::string formatUtc(int64_t unixMs);

} // namespace vaulttime
