#include "core/Clipboard.hpp"

#include <3ds.h>

namespace clipboard {

namespace {
SecureString g_text;
bool g_secret = false;
u64 g_expiresMs = 0;   // osGetTime(): keeps counting through sleep and HOME
} // namespace

void set(const std::string& text, bool secret)
{
    g_text = text;   // the old contents are wiped first
    g_secret = secret;
    g_expiresMs = secret ? osGetTime() + kSecretSeconds * 1000ULL : 0;
}

bool empty() { return g_text.empty(); }
bool isSecret() { return g_secret && !g_text.empty(); }
const SecureString& text() { return g_text; }

void clear()
{
    g_text.wipe();
    g_secret = false;
    g_expiresMs = 0;
}

void tick()
{
    if (g_secret && osGetTime() >= g_expiresMs) clear();
}

} // namespace clipboard
