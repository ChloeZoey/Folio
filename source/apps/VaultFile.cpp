#include "apps/VaultFile.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "core/SecureMem.hpp"

namespace vaultfile {

std::string encodeHeader(const Header& h)
{
    std::string s(kMagic, 4);
    s += (char)h.version;
    s += (char)h.kdf;
    for (int shift = 24; shift >= 0; shift -= 8) s += (char)((h.iterations >> shift) & 0xFF);
    s += (char)h.salt.size();
    s.append((const char*)h.salt.data(), h.salt.size());
    return s;
}

bool isVault(const std::string& file) { return file.size() >= 4 && memcmp(file.data(), kMagic, 4) == 0; }

bool parseHeader(const std::string& file, Header& h, size_t& headerLen, std::string* error)
{
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!isVault(file)) return fail("not a vault file");
    if (file.size() < 11) return fail("header cut short");
    const uint8_t* b = (const uint8_t*)file.data();
    h.version = b[4];
    h.kdf = b[5];
    h.iterations = (uint32_t)b[6] << 24 | (uint32_t)b[7] << 16 | (uint32_t)b[8] << 8 | b[9];
    const size_t saltLen = b[10];
    if (h.version != 1) return fail("unknown version");
    if (h.kdf != 1) return fail("unknown key derivation");
    if (h.iterations < kMinIterations || h.iterations > kMaxIterations) return fail("bad iteration count");
    if (saltLen < 16 || saltLen > 64) return fail("bad salt length");
    if (file.size() < 11 + saltLen) return fail("header cut short");
    h.salt.assign(b + 11, b + 11 + saltLen);
    headerLen = 11 + saltLen;
    return true;
}

std::string seal(const Crypto& c, const Key& key, const Header& h, const std::string& plain)
{
    if (key.size() != 32 || h.salt.size() < 16) return "";
    const std::string header = encodeHeader(h);
    const std::vector<uint8_t> sealed = c.seal(key, plain, (const uint8_t*)header.data(), header.size());
    if (sealed.size() < 28) return "";
    return header + std::string((const char*)sealed.data(), sealed.size());
}

Open open(const Crypto& c, const Key& key, const std::string& file, std::string& plain)
{
    secmem::wipe(plain);
    if (!isVault(file)) return Open::NotVault;
    Header h;
    size_t len = 0;
    if (!parseHeader(file, h, len)) return Open::BadHeader;
    if (file.size() < len + 28) return Open::WrongKey;   // damaged: too short to hold a tag
    if (!c.open(key, (const uint8_t*)file.data() + len, file.size() - len, plain, (const uint8_t*)file.data(), len))
        return Open::WrongKey;
    return Open::Ok;
}

Open unlock(const Crypto& c, const std::string& password, const std::string& file, std::string& plain, Key& key)
{
    secmem::wipe(key);
    Header h;
    size_t len = 0;
    if (!isVault(file)) return Open::NotVault;
    if (!parseHeader(file, h, len)) return Open::BadHeader;
    Key k = c.kdf(password, h.salt, h.iterations);
    const Open r = open(c, k, file, plain);
    if (r == Open::Ok) key.swap(k);
    secmem::wipe(k);
    return r;
}

bool hasOuter(const std::string& file) { return file.size() >= 4 && memcmp(file.data(), kOuterMagic, 4) == 0; }

std::string wrapOuter(const Crypto& c, const Key& dataKey, const std::string& inner)
{
    const std::vector<uint8_t> sealed = c.seal(dataKey, inner, nullptr, 0);
    if (sealed.empty()) return "";
    return std::string(kOuterMagic, 4) + std::string((const char*)sealed.data(), sealed.size());
}

bool unwrapOuter(const Crypto& c, const Key& dataKey, const std::string& file, std::string& inner)
{
    if (!hasOuter(file)) return false;
    return c.open(dataKey, (const uint8_t*)file.data() + 4, file.size() - 4, inner, nullptr, 0);
}

int strength(const std::string& pw)
{
    if (pw.size() < 8) return 0;
    bool lower = false, upper = false, digit = false, other = false;
    for (unsigned char ch : pw) {
        if (islower(ch)) lower = true;
        else if (isupper(ch)) upper = true;
        else if (isdigit(ch)) digit = true;
        else other = true;
    }
    const int kinds = lower + upper + digit + other;
    // Length matters most (a long passphrase of plain words is strong).
    int s = pw.size() >= 24 ? 4 : pw.size() >= 20 ? 3 : pw.size() >= 14 ? 2 : 1;
    if (kinds >= 3 && pw.size() >= 10) s++;
    bool same = true;   // "aaaaaaaa" or "11111111"
    for (char ch : pw) same = same && ch == pw[0];
    if (same) s = 1;
    return s > 4 ? 4 : s;
}

const char* strengthName(int s)
{
    switch (s) {
    case 0: return "Too short (at least 8)";
    case 1: return "Weak";
    case 2: return "Fair";
    case 3: return "Good";
    default: return "Strong";
    }
}

} // namespace vaultfile
