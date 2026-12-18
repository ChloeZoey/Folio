#include "core/Backlight.hpp"

#include <3ds.h>

namespace {
bool g_ok = false;
bool g_bottomOn = true;

// Dimming: what to put back. New 3DS can read the raw brightness of each
// screen; elsewhere GetBrightness is a stub, so we use the level (1-5) the
// user chose in the HOME Menu, which the system saves in config block
// 0x00050001 (byte 1).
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
namespace { void setMode(int mode); }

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
    setMode(0);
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

namespace {
// 0 the user's brightness, 1 dimmed (nightstand), 2 brightest (a QR code on
// screen for a phone to scan).
int g_mode = 0;

void setMode(int mode)
{
    if (!g_ok || mode == g_mode) return;
    LcdSession lcd;
    if (!lcd.ok) return;
    if (g_mode == 0) {   // leaving the user's level: remember it
        g_haveRaw = R_SUCCEEDED(GSPLCD_GetBrightness(GSPLCD_SCREEN_TOP, &g_raw[0])) &&
                    R_SUCCEEDED(GSPLCD_GetBrightness(GSPLCD_SCREEN_BOTTOM, &g_raw[1])) &&
                    g_raw[0] > 0 && g_raw[1] > 0;
        if (!g_haveRaw) g_level = savedLevel();
    }
    if (mode == 1) {
        GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, 1);   // the lowest HOME Menu level
    } else if (mode == 2) {
        GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, 5);   // the highest
    } else if (g_haveRaw) {
        GSPLCD_SetBrightnessRaw(GSPLCD_SCREEN_TOP, g_raw[0]);
        GSPLCD_SetBrightnessRaw(GSPLCD_SCREEN_BOTTOM, g_raw[1]);
    } else {
        GSPLCD_SetBrightness(GSPLCD_SCREEN_BOTH, g_level);
    }
    g_mode = mode;
}
} // namespace

void setDim(bool dim)
{
    if (dim) setMode(1);
    else if (g_mode == 1) setMode(0);
}

void setBright(bool bright)
{
    if (bright) setMode(2);
    else if (g_mode == 2) setMode(0);
}

void suspend() { setMode(0); }

} // namespace backlight
