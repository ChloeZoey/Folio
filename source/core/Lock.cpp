#include "core/Lock.hpp"

#include <3ds.h>

#include "apps/DataStores.hpp"
#include "core/Clock.hpp"
#include "core/Crypto.hpp"
#include "core/SecureMem.hpp"
#include "core/Settings.hpp"

namespace lock {

namespace {
int g_failures = 0;
s64 g_blockedUntil = 0;
int g_blockSeconds = 30;
bool g_showing = false;

std::vector<uint8_t> hashOf(const std::string& secret, const std::vector<uint8_t>& salt, const Progress& progress)
{
    return crypto::pbkdf2(secret, salt, settings().lockIterations, 32, progress);
}

std::vector<uint8_t> dataKeyFor(const std::string& secret, const Progress& progress)
{
    return crypto::pbkdf2(secret, crypto::fromHex(settings().encSalt), settings().lockIterations, 32, progress);
}
} // namespace

Type type() { return (Type)settings().lockType; }
bool enabled() { return settings().lockType != None && !settings().lockHash.empty(); }

bool verify(const std::string& secret, const Progress& progress)
{
    if (!enabled()) return true;
    const Settings& s = settings();
    const bool needKey = s.encryptData && !crypto::hasDataKey();
    const Progress check = needKey ? progress.part(0.0f, 0.5f) : progress;
    if (!crypto::equal(hashOf(secret, crypto::fromHex(s.lockSalt), check), crypto::fromHex(s.lockHash))) return false;
    if (needKey) crypto::setDataKey(dataKeyFor(secret, progress.part(0.5f, 1.0f)));
    return true;
}

namespace {
struct SetCtx { Type type; SecureString secret; bool encrypt; };   // the secret wipes itself

void applyLock(void* p, const Progress& progress)
{
    SetCtx& c = *(SetCtx*)p;
    Settings& s = settings();
    std::vector<uint8_t> salt = crypto::randomBytes(16);
    s.lockType = c.type;
    s.lockSalt = crypto::toHex(salt);
    s.lockHash = crypto::toHex(hashOf(c.secret, salt, c.encrypt ? progress.part(0.0f, 0.5f) : progress));
    if (c.encrypt) {
        s.encSalt = crypto::toHex(crypto::randomBytes(16));
        s.encryptData = true;
        crypto::setDataKey(dataKeyFor(c.secret, progress.part(0.5f, 1.0f)));
    }
}

void turnOffEncryption(void*, const Progress&)
{
    settings().encryptData = false;
}
} // namespace

bool set(Type t, const std::string& secret, const Progress& progress)
{
    SetCtx ctx{t, secret, settings().encryptData};
    if (settings().encryptData) {
        // New secret -> new data key: every file is rewritten under it.
        if (!datastores::rekey(applyLock, &ctx, progress)) return false;
    } else {
        applyLock(&ctx, progress);
    }
    return settings().save();
}

bool clear()
{
    if (settings().encryptData) return false;
    Settings& s = settings();
    s.lockType = None;
    s.lockSalt.clear();
    s.lockHash.clear();
    return s.save();
}

bool setEncryption(bool on, const std::string& secret, const Progress& progress)
{
    if (on == settings().encryptData) return true;
    if (on) {
        if (!enabled()) return false;
        SetCtx ctx{type(), secret, true};   // also refreshes the lock salt
        if (!datastores::rekey(applyLock, &ctx, progress)) return false;
    } else {
        if (!datastores::rekey(turnOffEncryption, nullptr, progress)) return false;
        settings().encSalt.clear();
        crypto::clearDataKey();
    }
    return settings().save();
}

void noteFailure()
{
    if (++g_failures % 5 == 0) {
        g_blockedUntil = (s64)rtc::nowMs() + g_blockSeconds * 1000LL;
        g_blockSeconds *= 2;
    }
}

void noteSuccess()
{
    g_failures = 0;
    g_blockSeconds = 30;
    g_blockedUntil = 0;
}

int secondsLocked()
{
    s64 left = g_blockedUntil - (s64)rtc::nowMs();
    return left > 0 ? (int)((left + 999) / 1000) : 0;
}

int failures() { return g_failures; }
bool showing() { return g_showing; }
void setShowing(bool on) { g_showing = on; }

} // namespace lock
