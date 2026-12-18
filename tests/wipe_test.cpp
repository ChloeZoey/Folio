// Host-side tests for wiping secrets from memory (core/SecureMem, the
// zeroing jansson allocator, and the vault code: apps/VaultFile,
// apps/VaultJson, apps/VaultMath). Run: tools/test.sh (needs jansson's
// headers and OpenSSL's libcrypto as a stand-in for mbedtls).
//
// Linked with -Wl,--wrap=malloc,--wrap=free, so every block Folio's code
// allocates (operator new, jansson through its allocator) is tracked here.
// A block freed while it still holds one of the test's secrets is a
// failure, and after a vault is unlocked, edited, saved and locked again,
// no live block may hold one either.
#include "apps/VaultFile.hpp"
#include "apps/VaultJson.hpp"
#include "apps/VaultMath.hpp"
#include "apps/VaultStore.hpp"
#include "core/Json.hpp"
#include "core/SecureMem.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <malloc.h>
#include <new>
#include <openssl/evp.h>
#include <openssl/rand.h>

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

// ------------------------------------------------------------ the secrets
// Distinct enough not to turn up anywhere by chance. Short ones fit in a
// std::string's own small-string buffer (15 bytes in libstdc++).
const char* const kSecrets[] = {
    "correct horse battery staple 42",   // the app's password
    "Tr0ub4dor&3-horse-battery",         // a login's password
    "pw#9Qz",                            // a short password (small-string buffer)
    "alice.wonder@example.org",          // username
    "Qx7Shed",                           // a short title
    "PIN for the shed is 7391",          // notes
    "JBSWY3DPEHPK3PXPKRSXG5CTMVRXEZLU",  // a TOTP secret
    "Zk9Co",                             // a short issuer
    "n3w-Pa55-after-edit!",              // typed while the vault was open
};
constexpr int kSecretCount = sizeof kSecrets / sizeof kSecrets[0];

// ---------------------------------------------------- the malloc tracker
extern "C" void* __real_malloc(size_t);
extern "C" void __real_free(void*);

namespace {
constexpr size_t kSlots = 1 << 18;
struct Slot { void* p; size_t n; };
Slot g_slots[kSlots];
bool g_tracking = true;
int g_dirtyFrees = 0;      // blocks freed while holding a secret
char g_lastDirty[64] = "";

size_t slotOf(void* p) { return ((uintptr_t)p >> 4) * 2654435761u % kSlots; }

void track(void* p, size_t n)
{
    for (size_t i = slotOf(p);; i = (i + 1) % kSlots)
        if (!g_slots[i].p || g_slots[i].p == p) { g_slots[i] = {p, n}; return; }
}

void untrack(void* p)
{
    size_t i = slotOf(p);
    for (; g_slots[i].p != p; i = (i + 1) % kSlots)
        if (!g_slots[i].p) return;   // not ours (allocated before tracking, or elsewhere)
    // Remove, keeping the probe chains intact (backward-shift deletion).
    for (size_t j = i;;) {
        g_slots[i].p = nullptr;
        for (;;) {
            j = (j + 1) % kSlots;
            if (!g_slots[j].p) return;
            const size_t k = slotOf(g_slots[j].p);
            if ((i <= j) ? (i < k && k <= j) : (i < k || k <= j)) continue;
            break;
        }
        g_slots[i] = g_slots[j];
        i = j;
    }
}

char g_extra[128] = "";   // one more secret, set by a test (not on the heap)

// Searched without their first character: std::string::clear() only puts a
// '\0' there, and that must not count as wiped.
const char* secretIn(const void* p, size_t n)
{
    for (const char* s : kSecrets)
        if (memmem(p, n, s + 1, strlen(s) - 1)) return s;
    if (g_extra[0] && memmem(p, n, g_extra + 1, strlen(g_extra) - 1)) return g_extra;
    return nullptr;
}
} // namespace

extern "C" void* __wrap_malloc(size_t n)
{
    void* p = __real_malloc(n);
    if (p && g_tracking) track(p, n);
    return p;
}

extern "C" void __wrap_free(void* p)
{
    if (!p) return;
    if (g_tracking) {
        if (const char* s = secretIn(p, malloc_usable_size(p))) {
            g_dirtyFrees++;
            snprintf(g_lastDirty, sizeof g_lastDirty, "%s", s);
        }
        untrack(p);
    }
    __real_free(p);
}

// Live blocks holding a secret right now.
int liveSecrets(const char** which = nullptr)
{
    int n = 0;
    for (const Slot& s : g_slots)
        if (s.p)
            if (const char* f = secretIn(s.p, s.n)) { n++; if (which) *which = f; }
    return n;
}

int takeDirtyFrees()
{
    const int n = g_dirtyFrees;
    g_dirtyFrees = 0;
    return n;
}

// ------------------------------------------- OpenSSL stand-ins for mbedtls
using vaultfile::Key;

Key kdf(const std::string& pw, const std::vector<uint8_t>& salt, uint32_t iterations)
{
    Key k(32);
    PKCS5_PBKDF2_HMAC(pw.data(), (int)pw.size(), salt.data(), (int)salt.size(), (int)iterations, EVP_sha256(), 32,
                      k.data());
    return k;
}

std::vector<uint8_t> seal(const Key& key, const std::string& plain, const uint8_t* aad, size_t aadLen)
{
    std::vector<uint8_t> out(28 + plain.size());
    RAND_bytes(out.data(), 12);
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    int len = 0;
    bool ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, key.data(), out.data()) == 1;
    if (ok && aadLen) ok = EVP_EncryptUpdate(ctx, nullptr, &len, aad, (int)aadLen) == 1;
    if (ok && !plain.empty())
        ok = EVP_EncryptUpdate(ctx, out.data() + 28, &len, (const uint8_t*)plain.data(), (int)plain.size()) == 1;
    ok = ok && EVP_EncryptFinal_ex(ctx, out.data() + 28, &len) == 1;
    ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, out.data() + 12) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) out.clear();
    return out;
}

// Decrypts straight into `plain`, as core/Crypto's open does with mbedtls.
bool open(const Key& key, const uint8_t* sealed, size_t n, std::string& plain, const uint8_t* aad, size_t aadLen)
{
    if (n < 28) return false;
    plain.assign(n - 28, '\0');
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    int len = 0;
    bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, key.data(), sealed) == 1;
    if (ok && aadLen) ok = EVP_DecryptUpdate(ctx, nullptr, &len, aad, (int)aadLen) == 1;
    if (ok && n > 28) ok = EVP_DecryptUpdate(ctx, (uint8_t*)&plain[0], &len, sealed + 28, (int)(n - 28)) == 1;
    ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, (void*)(sealed + 12)) == 1;
    ok = ok && EVP_DecryptFinal_ex(ctx, (uint8_t*)&plain[0] + (n - 28), &len) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) secmem::wipe(plain);
    return ok;
}

vaultfile::Crypto openssl() { return {kdf, seal, open}; }

// ------------------------------------------------------------------ tests

// The object's own bytes after it is destroyed in place.
template <class F> bool objectClean(F&& use)
{
    alignas(SecureString) unsigned char buf[sizeof(SecureString)];
    SecureString* s = new (buf) SecureString();
    use(*s);
    s->~SecureString();
    return !secretIn(buf, sizeof buf);
}

void testDetector()
{
    // A block freed with a secret in it is caught (the tracker works).
    void* (*volatile allocate)(size_t) = malloc;   // (so the pair isn't optimized away)
    void (*volatile release)(void*) = free;
    char* p = (char*)allocate(64);
    memcpy(p, kSecrets[1], strlen(kSecrets[1]) + 1);
    release(p);
    CHECK(takeDirtyFrees() == 1, "the detector should catch a plain free");
    // operator delete zeroes it first.
    char* q = new char[64];
    memcpy(q, kSecrets[1], strlen(kSecrets[1]) + 1);
    delete[] q;
    std::string* h = new std::string(kSecrets[0]);
    delete h;
    CHECK(takeDirtyFrees() == 0, "operator delete should zero the block (%s)", g_lastDirty);
}

void testSecureString()
{
    // Short (in the object) and long (on the heap), destroyed.
    CHECK(objectClean([](SecureString& s) { s = kSecrets[2]; }), "short string left in the object");
    CHECK(objectClean([](SecureString& s) { s = kSecrets[0]; }), "long string left in the object");
    // Short, then grown onto the heap: the old small-string bytes are wiped too.
    CHECK(objectClean([](SecureString& s) { s = "SSO-secret-pw#9Qz"; s.resize(5); s += kSecrets[2]; s += "-and-more-to-grow"; }),
          "small-string bytes left after growing");
    CHECK(objectClean([](SecureString& s) { s = kSecrets[2]; s += std::string(40, 'x'); }),
          "small-string bytes left after growing (2)");
    // Shorter values assigned over longer ones leave no tail.
    {
        SecureString s = kSecrets[1];
        s = "x";
        CHECK(!secretIn(s.data(), s.capacity() + 1), "tail left after a shorter assignment");
        SecureString t = kSecrets[2];
        t = "y";
        CHECK(!secretIn(t.data(), t.capacity() + 1), "short tail left after a shorter assignment");
    }
    // Moved from: the source still wipes what was left in it.
    CHECK(objectClean([](SecureString& s) { s = kSecrets[2]; SecureString t(std::move(s)); }), "moved-from (short)");
    CHECK(objectClean([](SecureString& s) {
              SecureString t = kSecrets[7];
              s = std::move(t);   // libstdc++ copies short strings, and hands back the old buffer
          }), "move-assigned (short)");
    // wipe() on a plain std::string: heap and small-string buffer.
    {
        alignas(std::string) unsigned char buf[sizeof(std::string)];
        std::string* s = new (buf) std::string(kSecrets[2]);
        secmem::wipe(*s);
        CHECK(s->empty() && !secretIn(buf, sizeof buf), "secmem::wipe left a short string");
        *s = kSecrets[1];
        secmem::wipe(*s);
        CHECK(s->empty() && !secretIn(buf, sizeof buf), "secmem::wipe left a long string");
        s->~basic_string();
    }
    // Vectors of keys.
    {
        std::vector<uint8_t> k(kSecrets[0], kSecrets[0] + strlen(kSecrets[0]));
        secmem::wipe(k);
        CHECK(k.empty() && k.capacity() == 0, "key vector not freed");
    }
    CHECK(takeDirtyFrees() == 0, "a SecureString freed a block with a secret (%s)", g_lastDirty);
    CHECK(liveSecrets() == 0, "a SecureString left a secret on the heap");
}

void testJanssonNeedsTheAllocator()
{
    // Control: with plain free, jansson's freed blocks keep what it parsed.
    json_set_alloc_funcs(malloc, free);
    {
        const std::string doc = std::string("{\"password\":\"") + kSecrets[1] + "\"}";
        json_error_t err;
        json_t* j = json_loadb(doc.data(), doc.size(), 0, &err);
        json_decref(j);
    }
    CHECK(takeDirtyFrees() > 0, "jansson's frees should be seen without the zeroing allocator");
    json::useZeroingAllocator();
    {
        const SecureString doc = std::string("{\"password\":\"") + kSecrets[1] + "\"}";
        json_error_t err;
        json_t* j = json_loadb(doc.data(), doc.size(), 0, &err);
        char* out = json_dumps(j, JSON_COMPACT);
        json::freeText(out);
        json_decref(j);
    }
    CHECK(takeDirtyFrees() == 0, "jansson freed a block with a secret (%s)", g_lastDirty);
}

void sortLogins(std::vector<Login>& v)   // as logins::sort does
{
    auto lower = [](const std::string& s) {
        SecureString o = s;
        for (char& c : o) c = (char)tolower((unsigned char)c);
        return o;
    };
    std::stable_sort(v.begin(), v.end(), [&](const Login& a, const Login& b) { return lower(a.title) < lower(b.title); });
}

void testVaultCycle()
{
    const vaultfile::Crypto c = openssl();
    vaultfile::Header h;
    h.salt.resize(vaultfile::kSaltLen);
    RAND_bytes(h.salt.data(), (int)h.salt.size());
    h.iterations = vaultfile::kMinIterations;

    // The files as an earlier session saved them.
    std::string loginsFile, codesFile;
    {
        std::vector<Login> ls(3);
        ls[0].id = 1; ls[0].title = "Library"; ls[0].username = kSecrets[3]; ls[0].password = kSecrets[1];
        ls[1].id = 2; ls[1].title = kSecrets[4]; ls[1].password = kSecrets[2]; ls[1].notes = kSecrets[5];
        ls[2].id = 3; ls[2].title = "Forum"; ls[2].password = "another-one-1";
        std::vector<OtpEntry> cs(2);
        cs[0].id = 1; cs[0].account.issuer = kSecrets[7]; cs[0].account.secret = kSecrets[6];
        cs[1].id = 2; cs[1].account.issuer = "Mail"; cs[1].account.name = kSecrets[3];
        cs[1].account.secret = "MFRGGZDFMZTWQ2LKNNWG23TPOBYXE43U";
        const SecureString pw = kSecrets[0];
        Key key = c.kdf(pw, h.salt, h.iterations);
        loginsFile = vaultfile::seal(c, key, h, vaultjson::dumpLogins(ls));
        codesFile = vaultfile::seal(c, key, h, vaultjson::dumpCodes(cs));
        secmem::wipe(key);
        vaultjson::wipe(ls);
        vaultjson::wipe(cs);
    }
    CHECK(takeDirtyFrees() == 0, "saving the files freed a secret (%s)", g_lastDirty);
    CHECK(liveSecrets() == 0, "a secret is live before unlocking");

    // --- unlock: the password typed, the key derived, both files read.
    Key key;
    std::vector<Login> logins;
    std::vector<OtpEntry> codes;
    {
        SecureString typed;
        typed.reserve(128);   // as the password screen does
        for (const char* p = kSecrets[0]; *p; p++) typed += *p;
        SecureString plain;
        CHECK(vaultfile::unlock(c, typed, loginsFile, plain, key) == vaultfile::Open::Ok, "unlock");
        CHECK(vaultjson::parseLogins(plain, logins) && logins.size() == 3, "parse logins");
        sortLogins(logins);
        CHECK(vaultfile::open(c, key, codesFile, plain) == vaultfile::Open::Ok, "open codes");
        CHECK(vaultjson::parseCodes(plain, codes) && codes.size() == 2, "parse codes");
    }
    CHECK(logins[2].title == kSecrets[4] && logins[2].password == kSecrets[2] && logins[2].notes == kSecrets[5],
          "logins read back (sorted by title)");
    CHECK(codes[0].account.secret == kSecrets[6], "codes read back");

    // --- while open: codes worked out, a password changed, a login added
    // (the vector grows), one deleted, an account added from a link.
    {
        std::vector<uint8_t> k;
        CHECK(otp::base32Decode(codes[0].account.secret, k), "decode");
        secmem::wipe(k);
        for (Login& l : logins) if (l.id == 1) l.password = kSecrets[8];
        for (int i = 0; i < 20; i++) {
            Login l;
            l.id = 10 + i;
            l.title = "Extra";
            l.password = kSecrets[i % 2 ? 2 : 8];
            logins.push_back(l);
        }
        sortLogins(logins);
        logins.erase(std::remove_if(logins.begin(), logins.end(), [](const Login& l) { return l.id == 2; }),
                     logins.end());
        otp::Account a;
        std::string why;
        const SecureString uri = std::string("otpauth://totp/") + kSecrets[7] + ":bob?secret=" + kSecrets[6] +
                                 "&issuer=" + kSecrets[7];
        CHECK(otp::parseUri(uri, a, why), "parseUri: %s", why.c_str());
        OtpEntry e;
        e.id = 3;
        e.account = a;
        codes.push_back(e);
        a.secret = otp::normalizeSecret("jbsw y3dp ehpk 3pxp krsx g5ct mvrx ezlu");
        CHECK(a.secret == kSecrets[6], "normalizeSecret");
    }

    // --- saving: the text made, sealed on "the storage worker" from copies.
    {
        const SecureString text = vaultjson::dumpLogins(logins);
        std::function<bool(std::string&)> job = [key = key, header = h, plain = SecureString(text), c](
                                                    std::string& out) mutable {
            out = vaultfile::seal(c, key, header, plain);
            secmem::wipe(key);
            plain.wipe();
            return !out.empty();
        };
        // A save replaced by a later one before it ran is dropped unrun.
        std::function<bool(std::string&)> dropped = job;
        dropped = nullptr;
        std::string sealed;
        CHECK(job(sealed), "sealing");
        loginsFile = sealed;
        job = nullptr;
        const SecureString codesText = vaultjson::dumpCodes(codes);
        codesFile = vaultfile::seal(c, key, h, codesText);
    }

    // --- a wrong password (as from the password screen), then lock.
    {
        SecureString plain;
        Key wrong;
        CHECK(vaultfile::unlock(c, "not the password", loginsFile, plain, wrong) == vaultfile::Open::WrongKey,
              "wrong password refused");
    }
    vaultjson::wipe(logins);
    vaultjson::wipe(codes);
    secmem::wipe(key);

    const char* which = "";
    CHECK(takeDirtyFrees() == 0, "a block was freed with a secret in it (%s)", g_lastDirty);
    CHECK(liveSecrets(&which) == 0, "a secret is still on the heap after locking (%s)", which);

    // The files still open with the new contents.
    {
        SecureString plain;
        CHECK(vaultfile::unlock(c, kSecrets[0], loginsFile, plain, key) == vaultfile::Open::Ok, "unlock again");
        std::vector<Login> back;
        CHECK(vaultjson::parseLogins(plain, back) && back.size() == 22, "saved logins: %zu", back.size());
        bool changed = false;
        for (const Login& l : back) changed |= l.id == 1 && l.password == kSecrets[8];
        CHECK(changed, "the changed password was saved");
        vaultjson::wipe(back);
        secmem::wipe(key);
    }
    CHECK(takeDirtyFrees() == 0, "the second unlock freed a secret (%s)", g_lastDirty);
    CHECK(liveSecrets(&which) == 0, "a secret is live after the second lock (%s)", which);
}

void testGenerator()
{
    // A password is made, then replaced by new ones (as "Generate again"
    // does) and wiped: it must not be left anywhere.
    const pwgen::ByteSource rnd = [](uint8_t* b, size_t n) { return RAND_bytes(b, (int)n) == 1; };
    SecureString pw;
    pwgen::Options o;
    o.length = 40;
    CHECK(pwgen::generate(o, rnd, pw) && pw.size() == 40, "generate");
    snprintf(g_extra, sizeof g_extra, "%s", pw.c_str());
    for (int i = 0; i < 20; i++) CHECK(pwgen::generate(o, rnd, pw), "generate again");
    pw.wipe();
    CHECK(takeDirtyFrees() == 0, "the generator freed a password");
    CHECK(liveSecrets() == 0, "a generated password is still on the heap");

    const std::vector<std::string> words = {"otter", "lantern", "quiet", "river", "maple", "cobalt", "ember", "fjord"};
    pwgen::PhraseOptions po;
    po.words = 10;
    po.capitalize = true;
    po.addExtra = true;
    CHECK(pwgen::passphrase(po, words, rnd, pw), "passphrase");
    snprintf(g_extra, sizeof g_extra, "%s", pw.c_str());
    for (int i = 0; i < 20; i++) CHECK(pwgen::passphrase(po, words, rnd, pw), "passphrase again");
    pw.wipe();
    CHECK(takeDirtyFrees() == 0, "the generator freed a passphrase");
    CHECK(liveSecrets() == 0, "a passphrase is still on the heap");
    g_extra[0] = 0;
}

int main()
{
    json::useZeroingAllocator();
    testDetector();
    testSecureString();
    testJanssonNeedsTheAllocator();
    testVaultCycle();
    testGenerator();
    g_tracking = false;
    if (fails) {
        printf("wipe_test: %d FAILED\n", fails);
        return 1;
    }
    printf("wipe_test: all passed\n");
    return 0;
}
