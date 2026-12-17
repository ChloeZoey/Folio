#include "core/Lock.hpp"

#include <3ds.h>

#include "apps/DataStores.hpp"
#include "core/Clock.hpp"
#include "core/Crypto.hpp"
#include "core/Settings.hpp"

namespace lock {

namespace {
int g_failures = 0;
s64 g_blockedUntil = 0;
int g_blockSeconds = 30;
bool g_showing = false;

std::vector<uint8_t> hashOf(const std::string& secret, const std::vector<uint8_t>& salt)
{
    return crypto::pbkdf2(secret, salt, settings().lockIterations, 32);
}

std::vector<uint8_t> dataKeyFor(const std::string& secret)
{
    return crypto::pbkdf2(secret, crypto::fromHex(settings().encSalt), settings().lockIterations, 32);
}
} // namespace

Type type() { return (Type)settings().lockType; }
bool enabled() { return settings().lockType != None && !settings().lockHash.empty(); }

bool verify(const std::string& secret)
{
    if (!enabled()) return true;
    const Settings& s = settings();
    if (!crypto::equal(hashOf(secret, crypto::fromHex(s.lockSalt)), crypto::fromHex(s.lockHash))) return false;
    if (s.encryptData && !crypto::hasDataKey()) crypto::setDataKey(dataKeyFor(secret));
    return true;
}

namespace {
struct SetCtx { Type type; std::string secret; bool encrypt; };

void applyLock(void* p)
{
    SetCtx& c = *(SetCtx*)p;
    Settings& s = settings();
    std::vector<uint8_t> salt = crypto::randomBytes(16);
    s.lockType = c.type;
    s.lockSalt = crypto::toHex(salt);
    s.lockHash = crypto::toHex(hashOf(c.secret, salt));
    if (c.encrypt) {
        s.encSalt = crypto::toHex(crypto::randomBytes(16));
        s.encryptData = true;
        crypto::setDataKey(dataKeyFor(c.secret));
    }
}

void turnOffEncryption(void*)
{
    settings().encryptData = false;
}
} // namespace

bool set(Type t, const std::string& secret)
{
    SetCtx ctx{t, secret, settings().encryptData};
    if (settings().encryptData) {
        // New secret -> new data key: every file is rewritten under it.
        if (!datastores::rekey(applyLock, &ctx)) return false;
    } else {
        applyLock(&ctx);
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

bool setEncryption(bool on, const std::string& secret)
{
    if (on == settings().encryptData) return true;
    if (on) {
        if (!enabled()) return false;
        SetCtx ctx{type(), secret, true};   // also refreshes the lock salt
        if (!datastores::rekey(applyLock, &ctx)) return false;
    } else {
        if (!datastores::rekey(turnOffEncryption, nullptr)) return false;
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
