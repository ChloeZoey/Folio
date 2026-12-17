#include "core/Backlight.hpp"

#include <3ds.h>

namespace {
bool g_ok = false;
bool g_bottomOn = true;
}

namespace backlight {

void init() { g_ok = R_SUCCEEDED(gspLcdInit()); }

void fini()
{
    setBottom(true);
    if (g_ok) gspLcdExit();
    g_ok = false;
}

void setBottom(bool on)
{
    if (!g_ok || on == g_bottomOn) return;
    if (on) GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTTOM);
    else GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTTOM);
    g_bottomOn = on;
}

bool bottomOn() { return g_bottomOn; }

} // namespace backlight
