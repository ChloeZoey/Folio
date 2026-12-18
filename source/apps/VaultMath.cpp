#include "apps/VaultMath.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace otp {

const char* algoName(Algo a)
{
    switch (a) {
    case Algo::SHA256: return "SHA256";
    case Algo::SHA512: return "SHA512";
    default: return "SHA1";
    }
}

bool base32Decode(const std::string& in, std::vector<uint8_t>& out, std::string* error)
{
    secmem::wipe(out);
    out.reserve(in.size() * 5 / 8 + 1);   // never moved while it grows (the key is secret)
    uint32_t buffer = 0;
    int bits = 0;
    bool padding = false;
    for (char ch : in) {
        if (ch == ' ' || ch == '\t' || ch == '-' || ch == '\n' || ch == '\r') continue;
        if (ch == '=') { padding = true; continue; }
        int v;
        if (ch >= 'A' && ch <= 'Z') v = ch - 'A';
        else if (ch >= 'a' && ch <= 'z') v = ch - 'a';
        else if (ch >= '2' && ch <= '7') v = ch - '2' + 26;
        else {
            if (error) {
                if (ch == '0' || ch == '1' || ch == '8' || ch == '9')
                    *error = std::string("The key can't contain the digit ") + ch + " (only 2-7 and letters)";
                else if ((unsigned char)ch < 0x20 || (unsigned char)ch >= 0x7F)
                    *error = "The key has a character that isn't a letter or 2-7";
                else
                    *error = std::string("The key can't contain \"") + ch + "\" (only letters and 2-7)";
            }
            secmem::wipe(out);
            return false;
        }
        if (padding) {   // letters after '=' padding
            if (error) *error = "The key has letters after the = padding";
            secmem::wipe(out);
            return false;
        }
        buffer = (buffer << 5) | (uint32_t)v;
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((uint8_t)(buffer >> bits));
        }
        buffer &= (1u << bits) - 1;
    }
    if (out.empty()) {
        if (error) *error = "The key is empty";
        return false;
    }
    return true;
}

std::string base32Encode(const std::vector<uint8_t>& bytes)
{
    static const char* const kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    std::string s;
    uint32_t buffer = 0;
    int bits = 0;
    for (uint8_t b : bytes) {
        buffer = (buffer << 8) | b;
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            s += kAlphabet[(buffer >> bits) & 31];
        }
        buffer &= (1u << bits) - 1;
    }
    if (bits > 0) s += kAlphabet[(buffer << (5 - bits)) & 31];
    return s;
}

SecureString normalizeSecret(const std::string& in, std::string* error)
{
    std::vector<uint8_t> key;
    if (!base32Decode(in, key, error)) { secmem::wipe(key); return ""; }
    // No minimum length: some services and test pages use short keys, and
    // refusing them only stops the user from adding the account.
    if (key.empty()) {
        if (error) *error = "The key is empty";
        secmem::wipe(key);
        return "";
    }
    SecureString s;
    s.reserve(in.size());
    for (char ch : in) {
        if (ch == ' ' || ch == '\t' || ch == '-' || ch == '=' || ch == '\n' || ch == '\r') continue;
        s += (char)toupper((unsigned char)ch);
    }
    secmem::wipe(key);
    return s;
}

bool validDigits(int d) { return d >= 6 && d <= 8; }
bool validPeriod(int p) { return p >= 10 && p <= 300; }

bool hotp(HmacFn hmac, Algo algo, const std::vector<uint8_t>& key, uint64_t counter, int digits, uint32_t& code)
{
    if (!hmac || key.empty() || !validDigits(digits)) return false;
    uint8_t msg[8];
    for (int i = 7; i >= 0; i--) { msg[i] = (uint8_t)(counter & 0xFF); counter >>= 8; }
    uint8_t mac[64];
    size_t len = 0;
    if (!hmac(algo, key.data(), key.size(), msg, 8, mac, &len) || len < 20) return false;
    // Dynamic truncation (RFC 4226 5.3): the low nibble of the last byte picks
    // where 31 bits are read from.
    const int off = mac[len - 1] & 0x0F;
    const uint32_t bin = ((uint32_t)(mac[off] & 0x7F) << 24) | ((uint32_t)mac[off + 1] << 16) |
                         ((uint32_t)mac[off + 2] << 8) | (uint32_t)mac[off + 3];
    uint32_t mod = 1;
    for (int i = 0; i < digits; i++) mod *= 10;
    code = bin % mod;
    memset(mac, 0, sizeof mac);
    return true;
}

uint64_t totpCounter(int64_t unixSeconds, int period)
{
    if (period <= 0 || unixSeconds < 0) return 0;
    return (uint64_t)unixSeconds / (uint64_t)period;
}

int secondsLeft(int64_t unixSeconds, int period)
{
    if (period <= 0 || unixSeconds < 0) return 0;
    return period - (int)(unixSeconds % period);
}

bool totp(HmacFn hmac, Algo algo, const std::vector<uint8_t>& key, int64_t unixSeconds, int period, int digits,
          uint32_t& code)
{
    if (period <= 0) return false;
    return hotp(hmac, algo, key, totpCounter(unixSeconds, period), digits, code);
}

std::string formatCode(uint32_t code, int digits)
{
    char buf[16];
    snprintf(buf, sizeof buf, "%0*u", digits, (unsigned)code);
    return buf;
}

std::string groupCode(const std::string& d)
{
    if (d.size() < 6) return d;
    const size_t split = d.size() == 8 ? 4 : 3;
    return d.substr(0, split) + " " + d.substr(split);
}

std::string percentDecode(const std::string& s, bool plusIsSpace)
{
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (c == '+' && plusIsSpace) { out += ' '; continue; }
        if (c == '%' && i + 2 < s.size() + 0 && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            const char hex[3] = {s[i + 1], s[i + 2], 0};
            out += (char)strtol(hex, nullptr, 16);
            i += 2;
            continue;
        }
        out += c;
    }
    return out;
}

namespace {
std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::string lower(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

bool parseInt(const std::string& s, long long& v)
{
    if (s.empty() || s.size() > 18) return false;
    for (char c : s) if (!isdigit((unsigned char)c)) return false;
    v = atoll(s.c_str());
    return true;
}
} // namespace

bool parseUri(const std::string& raw, Account& out, std::string& error)
{
    // The link holds the secret: every copy of it here wipes itself.
    const SecureString uri = trim(raw);
    static const char kScheme[] = "otpauth://";
    if (lower(uri.substr(0, sizeof kScheme - 1)) != kScheme) {
        error = "It should start with otpauth://";
        return false;
    }
    SecureString rest = uri.substr(sizeof kScheme - 1);
    const size_t slash = rest.find('/');
    if (slash == std::string::npos) { error = "The link has no account name"; return false; }
    const std::string type = lower(rest.substr(0, slash));
    Account a;
    if (type == "totp") a.counterBased = false;
    else if (type == "hotp") a.counterBased = true;
    else { error = "Only totp and hotp links are supported"; return false; }
    rest = rest.substr(slash + 1);
    const size_t q = rest.find('?');
    const std::string label = percentDecode(rest.substr(0, q), false);
    const SecureString query = q == std::string::npos ? "" : rest.substr(q + 1);

    // Label: "Issuer:account" or just "account" (spaces after ':' allowed).
    const size_t colon = label.find(':');
    std::string labelIssuer;
    if (colon != std::string::npos) {
        labelIssuer = trim(label.substr(0, colon));
        a.name = trim(label.substr(colon + 1));
    } else {
        a.name = trim(label);
    }

    SecureString secret, issuer;
    bool haveSecret = false, haveCounter = false;
    size_t pos = 0;
    while (pos <= query.size() && !query.empty()) {
        size_t amp = query.find('&', pos);
        if (amp == std::string::npos) amp = query.size();
        const SecureString pair = query.substr(pos, amp - pos);
        pos = amp + 1;
        if (pair.empty()) { if (amp >= query.size()) break; continue; }
        const size_t eq = pair.find('=');
        const std::string key = lower(percentDecode(pair.substr(0, eq), true));
        const SecureString val = eq == std::string::npos ? "" : trim(percentDecode(pair.substr(eq + 1), true));
        long long n = 0;
        if (key == "secret") { secret = val; haveSecret = true; }
        else if (key == "issuer") issuer = val;
        else if (key == "algorithm") {
            const std::string v = lower(val);
            if (v == "sha1") a.algo = Algo::SHA1;
            else if (v == "sha256") a.algo = Algo::SHA256;
            else if (v == "sha512") a.algo = Algo::SHA512;
            else { error = "Unknown algorithm \"" + val + "\" (SHA1, SHA256 or SHA512)"; return false; }
        } else if (key == "digits") {
            if (!parseInt(val, n) || !validDigits((int)n)) { error = "Digits must be 6, 7 or 8"; return false; }
            a.digits = (int)n;
        } else if (key == "period") {
            if (!parseInt(val, n) || !validPeriod((int)n)) { error = "Period must be 10 to 300 seconds"; return false; }
            a.period = (int)n;
        } else if (key == "counter") {
            if (!parseInt(val, n)) { error = "The counter must be a whole number"; return false; }
            a.counter = (uint64_t)n;
            haveCounter = true;
        }
        if (amp >= query.size()) break;
    }
    if (!haveSecret || secret.empty()) { error = "The link has no secret"; return false; }
    std::string why;
    a.secret = normalizeSecret(secret, &why);
    if (a.secret.empty()) { error = why; return false; }
    if (a.counterBased && !haveCounter) { error = "An hotp link needs a counter"; return false; }
    a.issuer = !issuer.empty() ? issuer : labelIssuer;
    if (a.name.empty() && a.issuer.empty()) { error = "The link has no account name"; return false; }
    out = a;
    return true;
}

} // namespace otp

// ======================================================================= pwgen
namespace pwgen {

const char* const kLookAlike = "Il1|O0o";

std::vector<std::string> classes(const Options& o)
{
    std::vector<std::string> out;
    auto add = [&](const char* chars) {
        std::string s;
        for (const char* p = chars; *p; p++)
            if (!o.avoidLookAlike || !strchr(kLookAlike, *p)) s += *p;
        if (!s.empty()) out.push_back(s);
    };
    if (o.letters) {
        add("abcdefghijklmnopqrstuvwxyz");
        add("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    }
    if (o.digits) add("0123456789");
    if (o.symbols) add("!#$%&*+-=?@^_~()[]{}<>.,:;/");
    return out;
}

bool uniformIndex(const ByteSource& rnd, size_t n, size_t& out)
{
    if (n == 0 || (uint64_t)n > (1ULL << 32) || !rnd) return false;
    const int width = n <= 256 ? 1 : n <= 65536 ? 2 : 4;            // bytes per value
    const uint64_t range = 1ULL << (8 * width);
    const uint64_t limit = range - (range % n);                     // a multiple of n
    uint8_t buf[32];
    for (int round = 0; round < 64; round++) {   // each value is rejected with p < 1/2
        if (!rnd(buf, sizeof buf)) return false;
        for (int i = 0; i + width <= (int)sizeof buf; i += width) {
            uint64_t v = 0;
            for (int k = 0; k < width; k++) v = (v << 8) | buf[i + k];
            if (v < limit) {
                out = (size_t)(v % n);
                memset(buf, 0, sizeof buf);
                return true;
            }
        }
    }
    return false;   // a stuck source
}

bool generate(const Options& o, const ByteSource& rnd, std::string& out)
{
    secmem::wipe(out);
    const std::vector<std::string> cls = classes(o);
    if (cls.empty()) return false;
    std::string all;
    for (const std::string& c : cls) all += c;
    const int length = o.length < kMinLength ? kMinLength : o.length > kMaxLength ? kMaxLength : o.length;
    for (int attempt = 0; attempt < 200; attempt++) {
        SecureString pw;   // wipes itself (drawn again, or swapped out)
        pw.reserve(length);
        for (int i = 0; i < length; i++) {
            size_t k;
            if (!uniformIndex(rnd, all.size(), k)) return false;
            pw += all[k];
        }
        bool every = true;
        for (const std::string& c : cls) every = every && pw.find_first_of(c) != std::string::npos;
        if (every || (int)cls.size() > length) {
            out.swap(pw);
            return true;
        }
    }
    return false;
}

double entropy(const Options& o)
{
    const std::vector<std::string> cls = classes(o);
    if (cls.empty()) return 0;
    const int length = o.length < kMinLength ? kMinLength : o.length > kMaxLength ? kMaxLength : o.length;
    size_t total = 0;
    for (const std::string& c : cls) total += c.size();
    // Passwords of `length` over all classes that use every class at least
    // once: sum over subsets S of the classes left out, (-1)^|S| (total - |S chars|)^length.
    // Computed relative to total^length so it stays in range.
    const int k = (int)cls.size();
    double ratio = 0;
    for (int mask = 0; mask < (1 << k); mask++) {
        size_t left = total;
        int bits = 0;
        for (int i = 0; i < k; i++)
            if (mask & (1 << i)) { left -= cls[i].size(); bits++; }
        const double term = pow((double)left / (double)total, length);
        ratio += (bits & 1) ? -term : term;
    }
    if (ratio <= 0) return 0;
    return length * log2((double)total) + log2(ratio);
}

const char* const kSeparators[kSeparatorCount] = {" ", "-", ".", "_", ""};
const char* const kSeparatorNames[kSeparatorCount] = {"Space", "-", ".", "_", "None"};
const char* const kExtraChars = "0123456789!#$%&*+-=?@^_~";

bool passphrase(const PhraseOptions& o, const std::vector<std::string>& list, const ByteSource& rnd, std::string& out)
{
    secmem::wipe(out);
    if (list.empty()) return false;
    const int n = o.words < kMinWords ? kMinWords : o.words > kMaxWords ? kMaxWords : o.words;
    const char* sep = kSeparators[(o.separator % kSeparatorCount + kSeparatorCount) % kSeparatorCount];
    size_t extraWord = 0, extraChar = 0;
    if (o.addExtra) {
        if (!uniformIndex(rnd, (size_t)n, extraWord) || !uniformIndex(rnd, strlen(kExtraChars), extraChar)) return false;
    }
    SecureString s;   // wipes itself (on failure, or holding out's old value after the swap)
    s.reserve((size_t)n * 12);
    for (int i = 0; i < n; i++) {
        size_t k;
        if (!uniformIndex(rnd, list.size(), k)) return false;
        SecureString w = list[k];
        if (o.capitalize && !w.empty()) w[0] = (char)toupper((unsigned char)w[0]);
        if (i) s += sep;
        s += w;
        if (o.addExtra && (size_t)i == extraWord) s += kExtraChars[extraChar];
    }
    out.swap(s);
    return true;
}

double passphraseEntropy(const PhraseOptions& o, size_t listSize)
{
    if (listSize == 0) return 0;
    const int n = o.words < kMinWords ? kMinWords : o.words > kMaxWords ? kMaxWords : o.words;
    double bits = n * log2((double)listSize);
    if (o.addExtra) bits += log2((double)strlen(kExtraChars)) + log2((double)n);
    return bits;
}

const char* entropyLabel(double bits)
{
    if (bits < 45) return "Weak";
    if (bits < 60) return "Fair";
    if (bits < 80) return "Good";
    return "Strong";
}

} // namespace pwgen

// =================================================================== vaulttime
namespace vaulttime {

int64_t utcMs(uint64_t consoleMs, int zoneOffsetMinutes, int correctionSeconds)
{
    constexpr int64_t kMsFrom1900To1970 = 2208988800LL * 1000;
    return (int64_t)consoleMs - kMsFrom1900To1970 - (int64_t)zoneOffsetMinutes * 60000 +
           (int64_t)correctionSeconds * 1000;
}

std::string formatUtc(int64_t unixMs)
{
    const int64_t s = unixMs >= 0 ? unixMs / 1000 : 0;
    const int day = (int)(s % 86400);
    char buf[24];
    snprintf(buf, sizeof buf, "%02d:%02d:%02d UTC", day / 3600, day / 60 % 60, day % 60);
    return buf;
}

} // namespace vaulttime
