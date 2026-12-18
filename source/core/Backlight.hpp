#pragma once
// Backlight control: nightstand mode turns the bottom screen off and dims
// both screens to the lowest brightness while it's showing.

namespace backlight {
void init();
void fini();               // always leaves the backlight on
void setBottom(bool on);
bool bottomOn();

// Lowest brightness on (remembering the user's) or back to what it was.
// Cheap to call every frame; fini() and suspend() always restore.
void setDim(bool dim);
// Highest brightness (a QR code on screen for a phone's camera) or back to
// the user's. Cheap to call every frame; restored like setDim.
void setBright(bool bright);
void suspend();            // before HOME/sleep/exit: give the system its brightness back
}
