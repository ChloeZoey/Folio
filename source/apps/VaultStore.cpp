#include "apps/VaultStore.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>

#include "core/AppVault.hpp"
#include "core/Clock.hpp"
#include "core/Json.hpp"

namespace vault {

void wipe(std::string& s)
{
    if (!s.empty()) mbedtls_platform_zeroize(&s[0], s.size());
    s.clear();
    s.shrink_to_fit();
}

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
    mbedtls_platform_zeroize(key.data(), key.size());
    return ok;
}

namespace {
// Text from jansson: dumped, copied, and the dump zeroed before it is freed.
std::string dump(json_t* root)
{
    char* dumped = json_dumps(root, JSON_COMPACT | JSON_PRESERVE_ORDER);
    if (!dumped) return "";
    std::string text = dumped;
    mbedtls_platform_zeroize(dumped, strlen(dumped));
    free(dumped);
    return text;
}

std::string lower(const std::string& s)
{
    std::string o = s;
    for (char& c : o) c = (char)tolower((unsigned char)c);
    return o;
}
} // namespace
} // namespace vault

// ================================================================= logins
namespace logins {
namespace {
std::vector<Login> g_all;

void wipeOne(Login& l)
{
    vault::wipe(l.title); vault::wipe(l.username); vault::wipe(l.password); vault::wipe(l.website); vault::wipe(l.notes);
}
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

void wipe()
{
    for (Login& l : g_all) wipeOne(l);
    std::vector<Login>().swap(g_all);
}

bool load()
{
    wipe();
    std::string text;
    if (!AppVault::get(AppVault::Passwords).read(text)) return false;
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    vault::wipe(text);
    if (!root || !json_is_object(root.get())) return false;
    size_t i;
    json_t* it;
    json_array_foreach(json_object_get(root.get(), "logins"), i, it) {
        Login l;
        l.id = (int)json::integer(it, "id");
        l.title = json::str(it, "title");
        l.username = json::str(it, "username");
        l.password = json::str(it, "password");
        l.website = json::str(it, "website");
        l.notes = json::str(it, "notes");
        l.modified = json::integer(it, "modified");
        g_all.push_back(std::move(l));
    }
    sort();
    return true;
}

bool save()
{
    json::Ref root(json_object());
    json_t* arr = json_array();
    for (const Login& l : g_all) {
        json_t* o = json_object();
        json::set(o, "id", l.id);
        json::set(o, "title", l.title);
        json::set(o, "username", l.username);
        json::set(o, "password", l.password);
        json::set(o, "website", l.website);
        json::set(o, "notes", l.notes);
        json::set(o, "modified", l.modified);
        json_array_append_new(arr, o);
    }
    json_object_set_new(root.get(), "logins", arr);
    std::string text = vault::dump(root.get());
    const bool ok = !text.empty() && AppVault::get(AppVault::Passwords).write(text);
    vault::wipe(text);
    return ok;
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

void wipe()
{
    for (OtpEntry& e : g_all) {
        vault::wipe(e.account.issuer); vault::wipe(e.account.name); vault::wipe(e.account.secret);
    }
    std::vector<OtpEntry>().swap(g_all);
}

bool load()
{
    wipe();
    std::string text;
    if (!AppVault::get(AppVault::Codes).read(text)) return false;
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    vault::wipe(text);
    if (!root || !json_is_object(root.get())) return false;
    size_t i;
    json_t* it;
    json_array_foreach(json_object_get(root.get(), "codes"), i, it) {
        OtpEntry e;
        e.id = (int)json::integer(it, "id");
        otp::Account& a = e.account;
        a.issuer = json::str(it, "issuer");
        a.name = json::str(it, "name");
        a.secret = json::str(it, "secret");
        const int algo = (int)json::integer(it, "algo", 0);
        a.algo = algo == 1 ? otp::Algo::SHA256 : algo == 2 ? otp::Algo::SHA512 : otp::Algo::SHA1;
        a.digits = (int)json::integer(it, "digits", 6);
        if (!otp::validDigits(a.digits)) a.digits = 6;
        a.period = (int)json::integer(it, "period", 30);
        if (!otp::validPeriod(a.period)) a.period = 30;
        a.counterBased = json::boolean(it, "hotp", false);
        a.counter = (uint64_t)json::integer(it, "counter", 0);
        g_all.push_back(std::move(e));
    }
    return true;
}

bool save()
{
    json::Ref root(json_object());
    json_t* arr = json_array();
    for (const OtpEntry& e : g_all) {
        const otp::Account& a = e.account;
        json_t* o = json_object();
        json::set(o, "id", e.id);
        json::set(o, "issuer", a.issuer);
        json::set(o, "name", a.name);
        json::set(o, "secret", a.secret);
        json::set(o, "algo", (int)a.algo);
        json::set(o, "digits", a.digits);
        json::set(o, "period", a.period);
        json::set(o, "hotp", a.counterBased);
        json::set(o, "counter", (long long)a.counter);
        json_array_append_new(arr, o);
    }
    json_object_set_new(root.get(), "codes", arr);
    std::string text = vault::dump(root.get());
    const bool ok = !text.empty() && AppVault::get(AppVault::Codes).write(text);
    vault::wipe(text);
    return ok;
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
