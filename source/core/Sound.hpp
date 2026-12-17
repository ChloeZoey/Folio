#pragma once
// Synthesized UI sounds (no audio assets). Uses the DSP via ndsp; on real
// hardware that needs sdmc:/3ds/dspfirm.cdc (dumped with DSP1). If the DSP
// isn't available every call is a silent no-op.

enum class Sfx {
    Tap,       // key / button press
    Open,      // opening an app
    Close,     // going back
    Toggle,
    Success,   // task checked off, saved
    Error,
    Chime,     // gentle notification
    Count
};

namespace sound {
void init();
void fini();
void play(Sfx s);

// Repeating alarm pattern until stopAlarm().
void startAlarm();
void stopAlarm();
bool alarmPlaying();
}
