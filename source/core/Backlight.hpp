#pragma once
// Bottom-screen backlight control (nightstand mode turns it off).

namespace backlight {
void init();
void fini();               // always leaves the backlight on
void setBottom(bool on);
bool bottomOn();
}
