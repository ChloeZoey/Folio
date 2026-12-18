#include "apps/VaultStore.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <mbedtls/md.h>

#include "apps/VaultJson.hpp"
#include "core/AppVault.hpp"
#include "core/Clock.hpp"

namespace vault {

bool hmac(otp::Algo algo, const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t* out,
          size_t* outLen)
{
    const mbedtls_md_type_t t = algo == otp::Algo::SHA256 ? MBEDTLS_MD_SHA256
                              : algo == otp::Algo::SHA512 ? MBEDTLS_MD_SHA512 : MBEDTLS_MD_SHA1;
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(t);
    if (!info) return false;
    if (mbedtls_md_hmac(info, key, keyLen, msg, msgLen, out) != 0) return false;
    *outLen = mbedtls_md_get_size(info);
    return true;
}

bool code(const otp::Account& a, int64_t unixSeconds, uint32_t& now, uint32_t* next)
{
    std::vector<uint8_t> key;
    if (!otp::base32Decode(a.secret, key)) return false;
    bool ok;
    if (a.counterBased) {
        ok = otp::hotp(hmac, a.algo, key, a.counter, a.digits, now);
    } else {
        ok = otp::totp(hmac, a.algo, key, unixSeconds, a.period, a.digits, now);
        if (ok && next) ok = otp::totp(hmac, a.algo, key, unixSeconds + a.period, a.period, a.digits, *next);
    }
    secmem::wipe(key);
    return ok;
}

namespace {
SecureString lower(const std::string& s)
{
    SecureString o = s;
    for (char& c : o) c = (char)tolower((unsigned char)c);
    return o;
}
} // namespace
} // namespace vault

// ================================================================= logins
namespace logins {
namespace {
std::vector<Login> g_all;
} // namespace

std::vector<Login>& all() { return g_all; }

Login* find(int id)
{
    for (Login& l : g_all) if (l.id == id) return &l;
    return nullptr;
}

int newId()
{
    int id = 1;
    for (const Login& l : g_all) id = std::max(id, l.id + 1);
    return id;
}

void sort()
{
    std::stable_sort(g_all.begin(), g_all.end(),
                     [](const Login& a, const Login& b) { return vault::lower(a.title) < vault::lower(b.title); });
}

void wipe() { vaultjson::wipe(g_all); }

bool load()
{
    wipe();
    SecureString text;
    if (!AppVault::get(AppVault::Passwords).read(text)) return false;
    if (!vaultjson::parseLogins(text, g_all)) return false;
    sort();
    return true;
}

bool save()
{
    const SecureString text = vaultjson::dumpLogins(g_all);
    return !text.empty() && AppVault::get(AppVault::Passwords).write(text);
}

void seedDemo()
{
    wipe();
    // FAKE entries, for screenshots only: the demo vault never saves.
    const long long now = (long long)rtc::nowMs();
    const struct { const char* t; const char* u; const char* p; const char* w; const char* n; } ls[] = {
        {"Library card", "sam.rivera", "Il1|O0o-maple-42", "library.example.org", "Card number on the back"},
        {"Book club forum", "samr", "x7#Kq!pV2m9Z", "books.example.net", ""},
        {"Home Wi-Fi", "", "otter-lantern-quiet-river", "", "Router in the hall closet"},
        {"Recipe site", "sam@example.com", "t8Wd&Ye3rQ", "recipes.example.com", ""},
        {"Game shop", "samplays", "Pb4!zN8w$uJ6", "shop.example.com", "Old account"},
        {"Bike lock", "", "4721", "", "Combination"},
    };
    int id = 1;
    for (const auto& x : ls) {
        Login l;
        l.id = id++; l.title = x.t; l.username = x.u; l.password = x.p; l.website = x.w; l.notes = x.n;
        l.modified = now;
        g_all.push_back(l);
    }
    sort();
}
} // namespace logins

// ================================================================== codes
namespace codes {
namespace {
std::vector<OtpEntry> g_all;
}

std::vector<OtpEntry>& all() { return g_all; }

OtpEntry* find(int id)
{
    for (OtpEntry& e : g_all) if (e.id == id) return &e;
    return nullptr;
}

int newId()
{
    int id = 1;
    for (const OtpEntry& e : g_all) id = std::max(id, e.id + 1);
    return id;
}

void wipe() { vaultjson::wipe(g_all); }

bool load()
{
    wipe();
    SecureString text;
    if (!AppVault::get(AppVault::Codes).read(text)) return false;
    return vaultjson::parseCodes(text, g_all);
}

bool save()
{
    const SecureString text = vaultjson::dumpCodes(g_all);
    return !text.empty() && AppVault::get(AppVault::Codes).write(text);
}

void seedDemo()
{
    wipe();
    // FAKE accounts with made-up secrets, for screenshots only.
    const struct { const char* i; const char* n; const char* s; int digits; int period; bool hotp; } cs[] = {
        {"Example Mail", "sam@example.com", "JBSWY3DPEHPK3PXP", 6, 30, false},
        {"Book club forum", "samr", "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", 6, 30, false},
        {"Cloud Notes", "sam.rivera", "MFRGGZDFMZTWQ2LKNNWG23TPOBYXE43U", 8, 30, false},
        {"Game shop", "samplays", "KRSXG5CTMVRXEZLUKN2XAZLSKNSWG4TF", 6, 60, false},
        {"Old bank token", "", "ONSWG4TFORPWC3DJMNSQ", 6, 30, true},
    };
    int id = 1;
    for (const auto& x : cs) {
        OtpEntry e;
        e.id = id++;
        e.account.issuer = x.i; e.account.name = x.n; e.account.secret = x.s;
        e.account.digits = x.digits; e.account.period = x.period; e.account.counterBased = x.hotp;
        e.account.counter = x.hotp ? 7 : 0;
        g_all.push_back(e);
    }
}
} // namespace codes
