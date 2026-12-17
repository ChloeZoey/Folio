#pragma once
// Ringtones for alarms and timers, synthesized in code (no audio assets).
// Pure math with no 3DS dependencies, so it's unit-tested on the PC; core/Sound
// plays the result.

#include <cstdint>
#include <vector>

namespace synth {

constexpr int kRate = 22050;   // samples per second, mono

// Tone 0 ("Classic", four quick beeps) is the default everywhere.
int toneCount();
const char* toneName(int tone);   // out-of-range tones read as Classic
int clampTone(int tone);

// One loop of the ringtone as 16-bit PCM. Every tone is scaled so its loudest
// moment sits just under full scale, with a soft limiter above 70% so the few
// peaks that would stick out are rounded off instead of clipping: it plays as
// loud as the speaker allows without distortion.
std::vector<int16_t> renderTone(int tone);

} // namespace synth
