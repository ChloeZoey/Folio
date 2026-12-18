#include "core/BatteryWatch.hpp"

#include <3ds.h>
#include <memory>

#include "apps/SettingsScene.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "core/SystemStatus.hpp"
#include "scenes/DialogScene.hpp"

namespace battery {
namespace {
constexpr int kLowPercent = 15;          // with mcu::HWC's percentage
constexpr int kLowLevel = 1;             // otherwise PTMU's 0-5 level (1: the red LED)
constexpr u64 kPercentEveryMs = 60000;   // how often to ask mcu::HWC

bool g_offered = false;   // asked this discharge
int g_percent = -1;       // last mcu::HWC reading; -1 none
u64 g_percentAt = 0;

// The battery percentage from mcu::HWC, when Folio may use it (not on every
// setup). The session is opened only for the read, like gsp::Lcd in
// core/Backlight.cpp: nothing system-wide is held open.
int readPercent()
{
    if (R_FAILED(mcuHwcInit())) return -1;
    u8 pct = 0;
    const bool ok = R_SUCCEEDED(MCUHWC_GetBatteryLevel(&pct));
    mcuHwcExit();
    return ok && pct <= 100 ? pct : -1;
}

bool isLow(const SystemStatus& st, u64 now)
{
    if (st.batteryLevel() > kLowLevel + 1) { g_percent = -1; return false; }   // not close yet: don't ask mcu::HWC
    if (!g_percentAt || now - g_percentAt >= kPercentEveryMs) {
        g_percent = readPercent();
        g_percentAt = now ? now : 1;
    }
    return g_percent >= 0 ? g_percent <= kLowPercent : st.batteryLevel() <= kLowLevel;
}
} // namespace

void tick(App& app, const SystemStatus& st, bool canAsk)
{
    const bool demo = debugFlag("/lowbattery");   // screenshots
    if (!demo && (st.charging() || st.pluggedIn())) {
        g_offered = false;   // a new discharge starts once it's unplugged
        g_percentAt = 0;
        return;
    }
    if (g_offered || !settings().batteryReminder || !canAsk) return;
    if (!demo && !isLow(st, rtc::nowMs())) return;
    g_offered = true;
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>("Battery low",
        "Back up your data now? A copy goes to the backups folder on the SD card, in case the battery runs out "
        "while you're busy.",
        "Back up", "Not now", [](App& a, bool ok) {
            if (ok) backUpNow(a);
        }));
}

} // namespace battery
