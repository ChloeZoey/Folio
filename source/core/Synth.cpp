#include "core/Synth.hpp"

#include <cmath>

namespace synth {
namespace {

constexpr float kPi = 3.14159265f;

// One sine component of an instrument: frequency as a multiple of the note,
// level, and how fast it dies away (e-folds over the note's length, so
// 6 = down to 0.25% by the end; higher partials usually fade faster).
struct Partial { float ratio, amp, folds; };

struct Voice {
    const Partial* partials;
    int count;
    float attack;   // seconds to full volume
};

struct Note {
    float freq;     // Hz
    float start;    // seconds into the loop
    float length;   // seconds
    float volume;   // relative; the whole tone is normalized afterwards
};

// The original alarm timbre: a sine with a quiet octave on top (glassy).
const Partial kGlassP[] = {{1, 1, 6}, {2, 0.25f, 6}};
// Rising: the same with a touch of the 3rd harmonic so it cuts through.
const Partial kBrightP[] = {{1, 1, 6}, {2, 0.3f, 6}, {3, 0.12f, 7}};
// Tubular chime: the inharmonic modes of a free bar (1 : 2.76 : 5.40).
const Partial kChimeP[] = {{1, 1, 5}, {2.76f, 0.5f, 8}, {5.40f, 0.22f, 12}};
// Square-ish wave from odd harmonics: a digital watch beep.
const Partial kSquareP[] = {{1, 1, 1.5f}, {3, 0.33f, 1.5f}, {5, 0.2f, 1.5f}, {7, 0.14f, 1.5f}};
// Marimba: the bar is tuned so its first overtone is two octaves up; it
// fades much faster than the fundamental, giving the woody "tock".
const Partial kMarimbaP[] = {{1, 1, 5}, {4, 0.4f, 16}, {9.2f, 0.08f, 24}};
// Church-style bell: hum an octave below, minor-third "tierce", quint,
// nominal and a couple of upper partials, each with its own decay.
const Partial kBellP[] = {{0.5f, 0.35f, 3}, {1, 1, 4}, {1.19f, 0.45f, 5}, {1.5f, 0.3f, 6},
                          {2, 0.5f, 7}, {2.74f, 0.2f, 9}, {3, 0.15f, 10}};

#define VOICE(p, attack) Voice{p, (int)(sizeof p / sizeof p[0]), attack}
const Voice kGlass = VOICE(kGlassP, 0.004f);
const Voice kBright = VOICE(kBrightP, 0.004f);
const Voice kChime = VOICE(kChimeP, 0.002f);
const Voice kSquare = VOICE(kSquareP, 0.002f);
const Voice kMarimba = VOICE(kMarimbaP, 0.0015f);
const Voice kBell = VOICE(kBellP, 0.002f);
#undef VOICE

struct ToneDef {
    const char* name;
    const Voice* voice;
    float loop;   // seconds; the pattern repeats after this
    std::vector<Note> notes;
};

std::vector<ToneDef> makeTones()
{
    std::vector<ToneDef> t;
    {   // The original ring: four quick beeps, then a pause.
        ToneDef d{"Classic", &kGlass, 1.0f, {}};
        for (int i = 0; i < 4; i++) d.notes.push_back({1568, i * 0.13f, 0.09f, 0.6f});
        t.push_back(d);
    }
    {   // C E G E on chime bars, left to ring.
        ToneDef d{"Chimes", &kChime, 2.0f, {}};
        const float f[] = {1047, 1319, 1568, 1319};
        for (int i = 0; i < 4; i++) d.notes.push_back({f[i], i * 0.25f, 1.0f, 1});
        t.push_back(d);
    }
    {   // Beep-beep ... beep-beep.
        ToneDef d{"Digital", &kSquare, 1.0f, {}};
        const float at[] = {0, 0.12f, 0.5f, 0.62f};
        for (float s : at) d.notes.push_back({2048, s, 0.07f, 1});
        t.push_back(d);
    }
    {   // A rolling pentatonic figure.
        ToneDef d{"Marimba", &kMarimba, 1.6f, {}};
        const float f[] = {1047, 1319, 1568, 1760, 1568, 1319};
        for (int i = 0; i < 6; i++) d.notes.push_back({f[i], i * 0.16f, 0.5f, i == 0 ? 1.0f : 0.8f});
        t.push_back(d);
    }
    {   // Climbs a major arpeggio, louder on every step.
        ToneDef d{"Rising", &kBright, 1.4f, {}};
        const float f[] = {523, 659, 784, 1047, 1319, 1568};
        for (int i = 0; i < 6; i++) d.notes.push_back({f[i], i * 0.12f, 0.22f, 0.55f + 0.09f * i});
        t.push_back(d);
    }
    {   // Ding-dong.
        ToneDef d{"Bell", &kBell, 2.4f, {}};
        d.notes.push_back({1175, 0, 1.6f, 1});
        d.notes.push_back({932, 0.7f, 1.6f, 0.9f});
        t.push_back(d);
    }
    return t;
}

const std::vector<ToneDef>& tones()
{
    static const std::vector<ToneDef> t = makeTones();
    return t;
}

// Adds one note to the mix. Each partial is a sine from a rotating-phasor
// recurrence (no sinf per sample) with a per-sample decay factor.
void addNote(std::vector<float>& mix, const Voice& v, const Note& n)
{
    const size_t s0 = (size_t)(n.start * kRate);
    const size_t len = (size_t)(n.length * kRate);
    const size_t attack = (size_t)(v.attack * kRate) + 1;
    const size_t release = (size_t)(0.005f * kRate);   // fade the cut-off tail: no click
    for (int p = 0; p < v.count; p++) {
        const Partial& pa = v.partials[p];
        const float f = n.freq * pa.ratio;
        if (f >= kRate * 0.45f) continue;   // would alias
        const float w = 2 * kPi * f / kRate;
        const float k = 2 * cosf(w);
        float y1 = -sinf(w), y2 = -sinf(2 * w);   // sin(-w), sin(-2w): starts at phase 0
        const float fall = expf(-pa.folds / (n.length * kRate));
        float env = pa.amp * n.volume;
        for (size_t i = 0; i < len && s0 + i < mix.size(); i++) {
            const float y = k * y1 - y2;
            y2 = y1;
            y1 = y;
            float gain = env;
            if (i < attack) gain *= (float)i / attack;
            if (i + release > len) gain *= (float)(len - i) / release;
            mix[s0 + i] += y * gain;
            env *= fall;
        }
    }
}

} // namespace

int toneCount() { return (int)tones().size(); }

int clampTone(int tone) { return tone >= 0 && tone < toneCount() ? tone : 0; }

const char* toneName(int tone) { return tones()[clampTone(tone)].name; }

std::vector<int16_t> renderTone(int tone)
{
    const ToneDef& d = tones()[clampTone(tone)];
    std::vector<float> mix((size_t)(d.loop * kRate), 0.0f);
    for (const Note& n : d.notes) addNote(mix, *d.voice, n);

    float peak = 0;
    for (float v : mix) peak = fmaxf(peak, fabsf(v));
    // Drive the peak to 1.25, then round off everything above the 0.7 knee:
    // 1.25 comes out at ~0.985, so the loudest sample stays just below full
    // scale while the loud part of each note comes out a little denser.
    constexpr float kDrive = 1.25f, kKnee = 0.7f, kFull = 32000.0f;
    const float gain = peak > 0 ? kDrive / peak : 0;
    std::vector<int16_t> out(mix.size());
    for (size_t i = 0; i < mix.size(); i++) {
        float v = mix[i] * gain;
        const float a = fabsf(v);
        if (a > kKnee) v = copysignf(kKnee + (1 - kKnee) * tanhf((a - kKnee) / (1 - kKnee)), v);
        out[i] = (int16_t)lrintf(v * kFull);
    }
    return out;
}

} // namespace synth
