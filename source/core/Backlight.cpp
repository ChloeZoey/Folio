#include "core/Backlight.hpp"

#include <3ds.h>

namespace {
bool g_ok = false;
bool g_bottomOn = true;

// Dimming: what to put back. New 3DS can read the raw brightness of each
// screen; elsewhere GetBrightness is a stub, so we use the level (1-5) the
// user chose in the HOME Menu, which the system saves in config block
// 0x00050001 (byte 1).
bool g_dim = false;
bool g_haveRaw = false;
u32 g_raw[2] = {0, 0};
u32 g_level = 3;

u32 savedLevel()
{
    u8 blk[2] = {0, 0};
    if (R_SUCCEEDED(cfguInit())) {
        const bool ok = R_SUCCEEDED(CFGU_GetConfigInfoBlk2(sizeof blk, 0x00050001, blk));
        cfguExit();
        if (ok && blk[1] >= 1 && blk[1] <= 5) return blk[1];
    }
    return 3;   // the console's default
}
}

namespace backlight {

// The gsp::Lcd session is opened only around each change, never held: the
// HOME Menu uses the same service, and holding a session open while it ran
// froze the console on HOME (fixed in Dec 2026; confirmed on hardware).
namespace {
struct LcdSession {
    bool ok = R_SUCCEEDED(gspLcdInit());
    ~LcdSession() { if (ok) gspLcdExit(); }
};
}

void init()
{
    LcdSession s;
    g_ok = s.ok;
}

void fini()
{
    setDim(false);
    setBottom(true);
    g_ok = false;
}

void setBottom(bool on)
{
    if (!g_ok || on == g_bottomOn) return;
    LcdSession lcd;
    if (!lcd.ok) return;
    if (on) GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTTOM);
    else GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTTOM);
    g_bottomOn = on;
}

bool bottomOn() { return g_bottomOn; }

void setDim(bool dim)
{
    if (!g_ok || dim == g_dim) return;
    LcdSession lcd;
    if (!lcd.ok) return;
    if (dim) {
        g_haveRaw = R_SUCCEEDED(GSPLCD_GetBrightness(GSPLCD_SCREEN_TOP, &g_raw[0])) &&
                    R_SUCCEEDED(GSPLCD_GetBrightness(GSPLCD_SCREEN_BOTTOM, &g_raw[1])) &&
                    g_raw[0] > 0 && g_raw[1] > 0;
        if (!g_haveRaw) g_level = savedLevel();
        GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, 1);   // the lowest HOME Menu level
    } else if (g_haveRaw) {
        GSPLCD_SetBrightnessRaw(GSPLCD_SCREEN_TOP, g_raw[0]);
        GSPLCD_SetBrightnessRaw(GSPLCD_SCREEN_BOTTOM, g_raw[1]);
    } else {
        GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, g_level);
    }
    g_dim = dim;
}

void suspend() { setDim(false); }

} // namespace backlight
