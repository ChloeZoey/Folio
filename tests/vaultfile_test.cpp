// Host-side tests for the Passwords / 2FA Codes inner encryption layer
// (apps/VaultFile). Run: tools/test.sh (needs OpenSSL's libcrypto; the console
// uses mbedtls for the same PBKDF2-HMAC-SHA256 and AES-256-GCM, and its
// crypto self-test, AUTOOPEN=selftest, runs these checks through it).
#include "apps/VaultFile.hpp"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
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

using vaultfile::Key;

std::vector<uint8_t> rnd(size_t n)
{
    std::vector<uint8_t> v(n);
    RAND_bytes(v.data(), (int)n);
    return v;
}

int kdfCalls = 0;
Key kdf(const std::string& pw, const std::vector<uint8_t>& salt, uint32_t iterations)
{
    kdfCalls++;
    Key k(32);
    PKCS5_PBKDF2_HMAC(pw.data(), (int)pw.size(), salt.data(), (int)salt.size(), (int)iterations, EVP_sha256(), 32,
                      k.data());
    return k;
}

// Same layout as core/Crypto's seal: nonce (12) | tag (16) | ciphertext.
std::vector<uint8_t> seal(const Key& key, const std::string& plain, const uint8_t* aad, size_t aadLen)
{
    if (key.size() != 32) return {};
    std::vector<uint8_t> out(28 + plain.size());
    const std::vector<uint8_t> iv = rnd(12);
    memcpy(out.data(), iv.data(), 12);
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    int len = 0;
    bool ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, key.data(), iv.data()) == 1;
    if (ok && aadLen) ok = EVP_EncryptUpdate(ctx, nullptr, &len, aad, (int)aadLen) == 1;
    if (ok && !plain.empty())
        ok = EVP_EncryptUpdate(ctx, out.data() + 28, &len, (const uint8_t*)plain.data(), (int)plain.size()) == 1;
    ok = ok && EVP_EncryptFinal_ex(ctx, out.data() + 28, &len) == 1;
    ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, out.data() + 12) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) out.clear();
    return out;
}

bool open(const Key& key, const uint8_t* sealed, size_t n, std::string& plain, const uint8_t* aad, size_t aadLen)
{
    plain.clear();
    if (key.size() != 32 || n < 28) return false;
    std::string out(n - 28, '\0');
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    int len = 0;
    bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, key.data(), sealed) == 1;
    if (ok && aadLen) ok = EVP_DecryptUpdate(ctx, nullptr, &len, aad, (int)aadLen) == 1;
    if (ok && n > 28) ok = EVP_DecryptUpdate(ctx, (uint8_t*)&out[0], &len, sealed + 28, (int)(n - 28)) == 1;
    ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, (void*)(sealed + 12)) == 1;
    ok = ok && EVP_DecryptFinal_ex(ctx, (uint8_t*)&out[0] + (n - 28), &len) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (ok) plain.swap(out);
    return ok;
}

int main()
{
    vaultfile::Crypto c{kdf, seal, open};
    const std::string json = "{\"logins\":[{\"title\":\"Library\",\"password\":\"hunter2!\"}]}";

    // Header round trip and the stored iteration count / salt.
    vaultfile::Header h;
    h.salt = rnd(vaultfile::kSaltLen);
    h.iterations = 1234;
    const std::string head = vaultfile::encodeHeader(h);
    vaultfile::Header back;
    size_t len = 0;
    CHECK(vaultfile::parseHeader(head, back, len) && len == head.size() && back.iterations == 1234 &&
              back.salt == h.salt && back.kdf == 1 && back.version == 1, "header round trip");
    CHECK(head.substr(0, 4) == "FVLT" && (uint8_t)head[6] == 0 && (uint8_t)head[8] == 0x04 && (uint8_t)head[9] == 0xD2,
          "header bytes: magic, big-endian iterations");

    // Header errors.
    std::string err;
    std::string bad = head;
    bad[0] = 'X';
    CHECK(!vaultfile::parseHeader(bad, back, len, &err), "bad magic");
    bad = head; bad[4] = 2;
    CHECK(!vaultfile::parseHeader(bad, back, len, &err) && err == "unknown version", "version: %s", err.c_str());
    bad = head; bad[5] = 9;
    CHECK(!vaultfile::parseHeader(bad, back, len, &err) && err == "unknown key derivation", "kdf");
    bad = head; bad[6] = bad[7] = bad[8] = 0; bad[9] = 5;
    CHECK(!vaultfile::parseHeader(bad, back, len, &err) && err == "bad iteration count", "too few iterations");
    bad = head; bad[6] = (char)0xFF;
    CHECK(!vaultfile::parseHeader(bad, back, len, &err) && err == "bad iteration count", "too many iterations");
    bad = head; bad[10] = 4;
    CHECK(!vaultfile::parseHeader(bad, back, len, &err) && err == "bad salt length", "short salt");
    CHECK(!vaultfile::parseHeader(head.substr(0, 20), back, len, &err) && err == "header cut short", "cut short");
    CHECK(!vaultfile::parseHeader("FVLT", back, len, &err), "only magic");

    // Round trip: create with a password, unlock with it.
    h.iterations = vaultfile::kIterations;
    const Key key = kdf("correct horse battery", h.salt, h.iterations);
    const std::string file = vaultfile::seal(c, key, h, json);
    CHECK(!file.empty() && vaultfile::isVault(file), "sealed");
    CHECK(file.find("hunter2") == std::string::npos && file.find("Library") == std::string::npos, "no plaintext in file");
    std::string plain;
    Key got;
    kdfCalls = 0;
    CHECK(vaultfile::unlock(c, "correct horse battery", file, plain, got) == vaultfile::Open::Ok && plain == json &&
              got == key && kdfCalls == 1, "unlock");
    CHECK(vaultfile::open(c, key, file, plain) == vaultfile::Open::Ok && plain == json, "open with the kept key");
    // Fresh nonce per save: the same content seals differently.
    CHECK(vaultfile::seal(c, key, h, json) != file, "fresh nonce");

    // Wrong password: GCM authentication fails, nothing is returned.
    CHECK(vaultfile::unlock(c, "correct horse batterY", file, plain, got) == vaultfile::Open::WrongKey && plain.empty() &&
              got.empty(), "wrong password");
    CHECK(vaultfile::unlock(c, "", file, plain, got) == vaultfile::Open::WrongKey, "empty password");

    // Tampering: any flipped byte after the header, in the header (bound as
    // additional data), or a cut file fails.
    size_t hl = 0;
    vaultfile::parseHeader(file, back, hl);
    int tamperFails = 0;
    for (size_t i = 0; i < file.size(); i++) {
        std::string t = file;
        t[i] ^= 0x01;
        const vaultfile::Open r = vaultfile::open(c, key, t, plain);
        if (r == vaultfile::Open::Ok) tamperFails++;
    }
    CHECK(tamperFails == 0, "%d tampered bytes went unnoticed", tamperFails);
    {   // a valid but changed iteration count (still in range) is caught by the AAD
        std::string t = file;
        t[9] ^= 0x10;
        CHECK(vaultfile::parseHeader(t, back, len) && vaultfile::open(c, key, t, plain) == vaultfile::Open::WrongKey,
              "header bound to the ciphertext");
    }
    CHECK(vaultfile::open(c, key, file.substr(0, file.size() - 1), plain) == vaultfile::Open::WrongKey, "truncated");
    CHECK(vaultfile::open(c, key, file.substr(0, hl + 10), plain) == vaultfile::Open::WrongKey, "truncated to header");
    CHECK(vaultfile::open(c, key, "{\"logins\":[]}", plain) == vaultfile::Open::NotVault, "plain JSON is not a vault");
    CHECK(vaultfile::seal(c, Key(16), h, json).empty(), "short key refused");

    // Empty contents still round trip.
    const std::string empty = vaultfile::seal(c, key, h, "");
    CHECK(vaultfile::open(c, key, empty, plain) == vaultfile::Open::Ok && plain.empty(), "empty");

    // Changing the password: new salt, new key; the old password stops working.
    vaultfile::Header h2;
    h2.salt = rnd(vaultfile::kSaltLen);
    const Key key2 = kdf("a different long password", h2.salt, h2.iterations);
    const std::string file2 = vaultfile::seal(c, key2, h2, json);
    CHECK(vaultfile::unlock(c, "a different long password", file2, plain, got) == vaultfile::Open::Ok && plain == json,
          "new password");
    CHECK(vaultfile::unlock(c, "correct horse battery", file2, plain, got) == vaultfile::Open::WrongKey, "old password");

    // Inner + outer layers. Folio encryption on: the inner bytes are sealed
    // again with the data key ("PKE1"). Off: they are stored as they are.
    // Rekeying replaces only the outer layer; the inner bytes never change.
    const Key dataKey = rnd(32), newDataKey = rnd(32);
    const std::string outer = vaultfile::wrapOuter(c, dataKey, file);
    CHECK(vaultfile::hasOuter(outer) && !vaultfile::isVault(outer), "outer layer added");
    std::string inner;
    CHECK(vaultfile::unwrapOuter(c, dataKey, outer, inner) && inner == file, "outer removed, inner intact");
    CHECK(!vaultfile::unwrapOuter(c, newDataKey, outer, inner), "outer needs the data key");
    // Rekey (new lock): unwrap with the old data key, wrap with the new one.
    vaultfile::unwrapOuter(c, dataKey, outer, inner);
    const std::string rekeyed = vaultfile::wrapOuter(c, newDataKey, inner);
    std::string inner2;
    CHECK(vaultfile::unwrapOuter(c, newDataKey, rekeyed, inner2) && inner2 == file, "rekeyed outer, same inner");
    CHECK(vaultfile::unlock(c, "correct horse battery", inner2, plain, got) == vaultfile::Open::Ok && plain == json,
          "inner still opens with the app password after the rekey");
    // Encryption turned off: the outer layer is removed, the inner stays.
    CHECK(!vaultfile::hasOuter(inner2) && vaultfile::isVault(inner2), "plain on the card is still the inner layer");
    // Both layers needed: the app password alone can't read the outer file.
    CHECK(vaultfile::unlock(c, "correct horse battery", rekeyed, plain, got) == vaultfile::Open::NotVault, "outer first");
    // Tampering with the outer layer is caught too.
    std::string to = rekeyed;
    to[to.size() / 2] ^= 0x40;
    CHECK(!vaultfile::unwrapOuter(c, newDataKey, to, inner), "outer tamper");

    // Journal/Expenses protection, simulated on a map of files the way
    // VaultGate::protect/unprotect and the stores do it (with Folio's outer
    // layer on): the new file is written and read back before the old one goes.
    {
        std::map<std::string, std::string> card;
        const std::string journal = "{\"entries\":[{\"date\":20261217,\"mood\":4,\"text\":\"Quiet day.\"}]}";
        card["journal.json"] = vaultfile::wrapOuter(c, dataKey, journal);
        const std::map<std::string, std::string> before = card;
        // Protect: seal with the new password, write journal.vault, read it back, then remove journal.json.
        vaultfile::Header jh;
        jh.salt = rnd(vaultfile::kSaltLen);
        const Key jk = kdf("journal password 1", jh.salt, jh.iterations);
        std::string dumped;
        CHECK(vaultfile::unwrapOuter(c, dataKey, card["journal.json"], dumped) && dumped == journal, "dump");
        card["journal.vault"] = vaultfile::wrapOuter(c, dataKey, vaultfile::seal(c, jk, jh, dumped));
        std::string check, checkPlain;
        CHECK(vaultfile::unwrapOuter(c, dataKey, card["journal.vault"], check) &&
                  vaultfile::open(c, jk, check, checkPlain) == vaultfile::Open::Ok && checkPlain == journal,
              "protected copy reads back before the plain one is removed");
        card.erase("journal.json");
        CHECK(card.size() == 1 && card["journal.vault"].find("Quiet") == std::string::npos, "only the vault is left");
        // A wrong password changes nothing on the card and returns nothing.
        const std::map<std::string, std::string> locked = card;
        std::string in3, out3;
        Key k3;
        vaultfile::unwrapOuter(c, dataKey, card["journal.vault"], in3);
        CHECK(vaultfile::unlock(c, "journal password 2", in3, out3, k3) == vaultfile::Open::WrongKey && out3.empty(),
              "wrong journal password");
        CHECK(card == locked, "wrong password leaves the files untouched");
        // Unprotect: unlock, write journal.json and read it back, then remove the vault.
        CHECK(vaultfile::unlock(c, "journal password 1", in3, out3, k3) == vaultfile::Open::Ok && out3 == journal, "unlock");
        card["journal.json"] = vaultfile::wrapOuter(c, dataKey, out3);
        std::string back2;
        CHECK(vaultfile::unwrapOuter(c, dataKey, card["journal.json"], back2) && back2 == journal, "plain reads back");
        card.erase("journal.vault");
        std::string fin;
        CHECK(card.size() == before.size() && vaultfile::unwrapOuter(c, dataKey, card["journal.json"], fin) &&
                  fin == journal, "protected and unprotected again: the same journal");
        // Folio encryption off meanwhile: the outer layer goes, the inner stays protected.
        const std::string bare = vaultfile::seal(c, jk, jh, journal);
        CHECK(vaultfile::unlock(c, "journal password 1", bare, out3, k3) == vaultfile::Open::Ok && out3 == journal,
              "protected without Folio encryption");
    }

    // Strength hint.
    CHECK(vaultfile::strength("short") == 0 && vaultfile::strength("1234567") == 0, "too short");
    CHECK(vaultfile::strength("aaaaaaaaaaaaaaaaaaaaaa") == 1, "repeated character");
    CHECK(vaultfile::strength("password") == 1, "8 lowercase is weak");
    CHECK(vaultfile::strength("Tr0ub4dor&3x") == 2, "mixed 12: %d", vaultfile::strength("Tr0ub4dor&3x"));
    CHECK(vaultfile::strength("correct horse battery staple") == 4, "long passphrase: %d",
          vaultfile::strength("correct horse battery staple"));
    CHECK(vaultfile::strength("correcthorsebatterystaple") >= 3, "long lowercase");
    CHECK(vaultfile::strength("lowercaseonly20chars") == 3, "20 lowercase");

    if (fails) {
        printf("vaultfile_test: %d failure(s)\n", fails);
        return 1;
    }
    printf("vaultfile_test: all passed\n");
    return 0;
}
