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

// Ringtones (see core/Synth): tone 0 is "Classic". Names for pickers.
int toneCount();
const char* toneName(int tone);

// Repeats ringtone `tone` until stopAlarm(). It starts at about 45% volume and
// swells to full over the first six seconds; call updateAlarm() every frame
// while ringing to drive that. Rings even with UI sounds turned off.
void startAlarm(int tone = 0);
void updateAlarm();
void stopAlarm();
bool alarmPlaying();

// Plays one loop of a ringtone (for pickers), cutting off any earlier preview.
void preview(int tone);
void stopPreview();
}
