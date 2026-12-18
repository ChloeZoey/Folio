#include "core/AppVault.hpp"

#include <3ds.h>
#include <algorithm>
#include <mbedtls/platform_util.h>

#include "core/Clock.hpp"
#include "core/Crypto.hpp"
#include "core/PrivateStore.hpp"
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

void zero(std::string& s)
{
    if (!s.empty()) mbedtls_platform_zeroize(&s[0], s.size());
    s.clear();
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

AppVault::Result AppVault::unlock(const std::string& password, const Progress& progress)
{
    close();
    if (secondsBlocked() > 0) return Result::Throttled;
    std::string inner;
    Result why = Result::Ok;
    if (!readInner(inner, why)) return why;
    vaultfile::Header h;
    size_t len = 0;
    if (!vaultfile::parseHeader(inner, h, len)) return Result::Damaged;
    vaultfile::Key key = crypto::pbkdf2(password, h.salt, (int)h.iterations, 32, progress);
    std::string plain;
    if (vaultfile::open(crypto(), key, inner, plain) != vaultfile::Open::Ok) {
        mbedtls_platform_zeroize(key.data(), key.size());
        noteFailure();
        return Result::Wrong;
    }
    zero(plain);
    noteSuccess();
    key_.swap(key);
    header_ = h;
    open_ = true;
    lastInputMs_ = rtc::nowMs();
    awayEpoch_ = g_awayEpoch;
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
    std::string plain;
    const bool ok = vaultfile::open(crypto(), key, inner, plain) == vaultfile::Open::Ok;
    mbedtls_platform_zeroize(key.data(), key.size());
    zero(plain);
    if (ok) noteSuccess();
    else noteFailure();
    return ok;
}

bool AppVault::read(std::string& plain) const
{
    plain.clear();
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
    // Sealed on the storage worker from copies; PrivateStore adds the outer layer.
    return secure::writeLater(file_, [key = key_, header = header_, plain = std::string(plain)](std::string& text) mutable {
        text = vaultfile::seal(crypto(), key, header, plain);
        mbedtls_platform_zeroize(key.data(), key.size());
        zero(plain);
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
        std::string back, check;
        Result why;
        ok = readInner(back, why) && vaultfile::open(crypto(), key, back, check) == vaultfile::Open::Ok && check == plain;
        zero(check);
    }
    zero(inner);
    if (!ok) {
        mbedtls_platform_zeroize(key.data(), key.size());
        return false;
    }
    close();
    key_.swap(key);
    header_ = h;
    open_ = true;
    lastInputMs_ = rtc::nowMs();
    awayEpoch_ = g_awayEpoch;
    noteSuccess();
    return true;
}

bool AppVault::changePassword(const std::string& newPassword, const Progress& progress)
{
    if (demo_) return true;
    std::string plain;
    if (!read(plain)) return false;
    // create() writes the new file over the old one atomically, and only
    // switches to the new key after reading it back.
    const bool ok = create(newPassword, plain, progress);
    zero(plain);
    return ok;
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
    if (!key_.empty()) mbedtls_platform_zeroize(key_.data(), key_.size());
    key_.clear();
    open_ = false;
    demo_ = false;
}

bool AppVault::keepAlive(bool hadInput)
{
    if (!open_) return false;
    const uint64_t now = rtc::nowMs();
    if (demo_) { lastInputMs_ = now; return true; }   // screenshots never time out
    if (awayEpoch_ != g_awayEpoch || now - lastInputMs_ > (uint64_t)kIdleSeconds * 1000ULL) {
        close();
        return false;
    }
    if (hadInput) lastInputMs_ = now;
    return true;
}

void AppVault::openDemo()
{
    close();
    demo_ = true;
    open_ = true;
    lastInputMs_ = rtc::nowMs();
    awayEpoch_ = g_awayEpoch;
}
