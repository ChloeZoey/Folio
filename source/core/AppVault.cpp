#include "core/AppVault.hpp"

#include <3ds.h>
#include <algorithm>

#include "core/Clock.hpp"
#include "core/Crypto.hpp"
#include "core/PrivateStore.hpp"
#include "core/SecureMem.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

namespace {
// Bumped from the APT hook when the console sleeps or goes to HOME; every
// open vault closes at its next keepAlive.
volatile unsigned g_awayEpoch = 0;
aptHookCookie g_hook;
bool g_hooked = false;

void aptCallback(APT_HookType hook, void*)
{
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONEXIT) g_awayEpoch = g_awayEpoch + 1;
}

void hookOnce()
{
    if (g_hooked) return;
    aptHook(&g_hook, aptCallback, nullptr);
    g_hooked = true;
}
} // namespace

AppVault& AppVault::get(Id id)
{
    static AppVault vaults[] = {
        AppVault(Passwords, "passwords.vault", "Passwords"),
        AppVault(Codes, "codes.vault", "2FA Codes"),
        AppVault(Journal, "journal.vault", "Journal"),
        AppVault(Expenses, "expenses.vault", "Expenses"),
    };
    hookOnce();
    return vaults[id];
}

vaultfile::Crypto AppVault::crypto()
{
    vaultfile::Crypto c;
    c.kdf = [](const std::string& pw, const std::vector<uint8_t>& salt, uint32_t iterations) {
        return crypto::pbkdf2(pw, salt, (int)iterations, 32);
    };
    c.seal = [](const vaultfile::Key& key, const std::string& plain, const uint8_t* aad, size_t aadLen) {
        return crypto::seal(key, plain, aad, aadLen);
    };
    c.open = [](const vaultfile::Key& key, const uint8_t* sealed, size_t len, std::string& plain, const uint8_t* aad,
                size_t aadLen) { return crypto::open(key, sealed, len, plain, aad, aadLen); };
    return c;
}

bool AppVault::onCard() const { return storage::exists(storage::path(file_)); }

bool AppVault::readInner(std::string& inner, Result& why) const
{
    const secure::Read r = secure::read(file_, inner);   // removes the outer layer, if any
    if (r == secure::Read::Ok) {
        if (!vaultfile::isVault(inner)) { why = Result::Damaged; return false; }
        return true;
    }
    why = r == secure::Read::Missing ? Result::Missing : r == secure::Read::Locked ? Result::Unreadable : Result::Damaged;
    return false;
}

int AppVault::failures() const { return settings().vaultFails[id_]; }

int AppVault::secondsBlocked() const
{
    const long long left = settings().vaultBlockedUntil[id_] - (long long)rtc::nowMs();
    if (left > 10LL * 24 * 3600 * 1000) return 1;   // a far-future block (clock moved back): wait it out briefly
    return left > 0 ? (int)((left + 999) / 1000) : 0;
}

void AppVault::noteFailure()
{
    // As for the screen lock: every 5th miss blocks for 30 s, doubling each time.
    Settings& s = settings();
    const int n = ++s.vaultFails[id_];
    if (n % 5 == 0) {
        long long wait = 30;
        for (int k = 5; k < n && wait < 3600; k += 5) wait *= 2;
        s.vaultBlockedUntil[id_] = (long long)rtc::nowMs() + wait * 1000;
    }
    if (!demo_) s.save();
}

void AppVault::noteSuccess()
{
    Settings& s = settings();
    if (s.vaultFails[id_] == 0 && s.vaultBlockedUntil[id_] == 0) return;
    s.vaultFails[id_] = 0;
    s.vaultBlockedUntil[id_] = 0;
    if (!demo_) s.save();
}

void AppVault::wipeKey() { secmem::wipe(key_); }

void AppVault::opened(vaultfile::Key& key, const vaultfile::Header& h)
{
    wipeKey();
    key_.swap(key);
    header_ = h;
    open_ = true;
    lockedItself_ = false;
    lastInputMs_ = rtc::nowMs();
    awayEpoch_ = g_awayEpoch;
}

AppVault::Result AppVault::unlock(const std::string& password, const Progress& progress)
{
    close();
    if (secondsBlocked() > 0) return Result::Throttled;
    std::string inner;   // still sealed with the app's key
    Result why = Result::Ok;
    if (!readInner(inner, why)) return why;
    vaultfile::Header h;
    size_t len = 0;
    if (!vaultfile::parseHeader(inner, h, len)) return Result::Damaged;
    vaultfile::Key key = crypto::pbkdf2(password, h.salt, (int)h.iterations, 32, progress);
    SecureString plain;
    if (vaultfile::open(crypto(), key, inner, plain) != vaultfile::Open::Ok) {
        secmem::wipe(key);
        noteFailure();
        return Result::Wrong;
    }
    plain.wipe();
    noteSuccess();
    opened(key, h);
    return Result::Ok;
}

bool AppVault::verify(const std::string& password, const Progress& progress)
{
    if (demo_) return true;
    if (secondsBlocked() > 0) return false;
    std::string inner;
    Result why;
    if (!readInner(inner, why)) return false;
    vaultfile::Header h;
    size_t len = 0;
    if (!vaultfile::parseHeader(inner, h, len)) return false;
    vaultfile::Key key = crypto::pbkdf2(password, h.salt, (int)h.iterations, 32, progress);
    SecureString plain;
    const bool ok = vaultfile::open(crypto(), key, inner, plain) == vaultfile::Open::Ok;
    secmem::wipe(key);
    plain.wipe();
    if (ok) noteSuccess();
    else noteFailure();
    return ok;
}

bool AppVault::read(std::string& plain) const
{
    secmem::wipe(plain);
    if (!open_ || demo_) return false;
    std::string inner;
    Result why;
    if (!readInner(inner, why)) return false;
    return vaultfile::open(crypto(), key_, inner, plain) == vaultfile::Open::Ok;
}

bool AppVault::write(const std::string& plain)
{
    if (demo_) return true;   // screenshots: nothing reaches the card
    if (!open_ || key_.size() != 32) return false;
    // Sealed on the storage worker from copies, wiped there as soon as the
    // ciphertext is made; PrivateStore adds the outer layer. (A save replaced
    // by a later one before it ran is dropped: its copies are wiped as they
    // are freed, the text by SecureString, the key by operator delete.)
    return secure::writeLater(file_, [key = key_, header = header_, plain = SecureString(plain)](std::string& text) mutable {
        text = vaultfile::seal(crypto(), key, header, plain);
        secmem::wipe(key);
        plain.wipe();
        return !text.empty();
    });
}

bool AppVault::create(const std::string& password, const std::string& plain, const Progress& progress)
{
    if (demo_) { open_ = true; return true; }
    if (password.size() < (size_t)kMinPassword) return false;
    vaultfile::Header h;
    h.salt = crypto::randomBytes(vaultfile::kSaltLen);
    vaultfile::Key key = crypto::pbkdf2(password, h.salt, (int)h.iterations, 32, progress);
    if (key.size() != 32) return false;
    std::string inner = vaultfile::seal(crypto(), key, h, plain);
    bool ok = !inner.empty() && secure::write(file_, inner);
    storage::flush();
    // Read it back before anyone relies on it (and before an old copy is removed).
    if (ok) {
        std::string back;
        SecureString check;
        Result why;
        ok = readInner(back, why) && vaultfile::open(crypto(), key, back, check) == vaultfile::Open::Ok && check == plain;
    }
    if (!ok) {
        secmem::wipe(key);
        return false;
    }
    // Not close(): the app stays open (a changed password), its data loaded.
    opened(key, h);
    noteSuccess();
    return true;
}

bool AppVault::changePassword(const std::string& newPassword, const Progress& progress)
{
    if (demo_) return true;
    SecureString plain;
    if (!read(plain)) return false;
    // create() writes the new file over the old one atomically, and only
    // switches to the new key after reading it back.
    return create(newPassword, plain, progress);
}

bool AppVault::removeFile()
{
    const bool demo = demo_;
    close();
    if (demo) return true;
    const bool ok = storage::removeFile(storage::path(file_));
    storage::flush();
    return ok;
}

void AppVault::close()
{
    const bool was = open_;
    wipeKey();
    open_ = false;
    demo_ = false;
    if (!was) return;
    secmem::requestScrub();      // its text may still be in the frame's glyph buffers
    if (onLock_) onLock_();      // the decrypted data, now (not when the app is next on top)
}

bool AppVault::keepAlive(bool hadInput)
{
    if (!open_) return false;
    const uint64_t now = rtc::nowMs();
    if (demo_) { lastInputMs_ = now; return true; }   // screenshots never time out
    if (awayEpoch_ != g_awayEpoch || now - lastInputMs_ > (uint64_t)kIdleSeconds * 1000ULL) {
        lockedItself_ = true;
        close();
        return false;
    }
    if (hadInput) lastInputMs_ = now;
    return true;
}

bool AppVault::tickAll(bool hadInput)
{
    bool closed = false;
    for (int id = Passwords; id <= Expenses; id++) {
        AppVault& v = get((Id)id);
        if (v.open_ && !v.keepAlive(hadInput)) closed = true;
    }
    return closed;
}

void AppVault::openDemo()
{
    close();
    lockedItself_ = false;
    demo_ = true;
    open_ = true;
    lastInputMs_ = rtc::nowMs();
    awayEpoch_ = g_awayEpoch;
}
