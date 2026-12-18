#pragma once
// The console's volume slider, for warning that an alarm or timer would ring
// silently. Read through hid:USER (0 = slider all the way down, 63 = full).
// There is no vibration or LED to fall back on, so a warning is all we can do.

#include <3ds/types.h>

class App;

namespace volume {

// 0..63, or -1 if it couldn't be read. Asks the system each call (cheap, but
// not something to do every frame: see atZero).
int read();

// The slider is at zero, as last seen by poll (SystemStatus, about once a
// second). For notices drawn every frame.
bool atZero();
void poll();

enum class What { Alarm, Timer, Focus };
// Shows a toast if the slider is at zero right now ("The volume is at zero:
// this alarm will be silent..."). True if it did.
bool warnIfSilent(App& app, What what);

} // namespace volume
