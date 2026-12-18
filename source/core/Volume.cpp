#include "core/Volume.hpp"

#include <3ds.h>

#include "core/App.hpp"
#include "core/DebugOpen.hpp"

namespace volume {
namespace {
bool g_zero = false;
}

int read()
{
    if (debugFlag("/mute")) return 0;   // screenshots of the warnings
    u8 v = 0;
    if (R_FAILED(HIDUSER_GetSoundVolume(&v))) return -1;
    return v > 63 ? 63 : v;
}

void poll() { g_zero = read() == 0; }

bool atZero() { return g_zero; }

bool warnIfSilent(App& app, What what)
{
    if (read() != 0) return false;
    g_zero = true;
    const char* msg = what == What::Alarm ? "The volume is at zero: this alarm will be silent. Turn up the slider on the side."
                    : what == What::Timer ? "The volume is at zero: this timer will be silent. Turn up the slider on the side."
                                          : "The volume is at zero: the focus timer will be silent. Turn up the slider on the side.";
    app.toast(msg);
    return true;
}

} // namespace volume
