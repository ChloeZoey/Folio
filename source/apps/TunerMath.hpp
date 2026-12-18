#pragma once
// The Tuner's maths, free of 3DS APIs so it is unit-tested on the PC
// (tests/tuner_test.cpp): pitch detection (YIN), note names and cents, and
// the metronome (tap tempo, click sounds, sample-exact beats).

#include <cstdint>
#include <vector>

namespace tuner {

// The microphone's actual rate for MICU_SAMPLE_RATE_16360 (the name is
// rounded: using 16360 would read every note about 4 cents flat).
constexpr float kMicRate = 16364.25f;

// ------------------------------------------------------------ pitch (YIN)

constexpr float kMinHz = 60;      // below a bass guitar's... and a 7-string's low B is 61.7 Hz
constexpr float kMaxHz = 1500;    // above a violin's E string's first harmonics
constexpr int kWindow = 1536;     // samples compared (94 ms at kMicRate)
// Samples needed for one analysis at `rate`: the window plus the longest lag.
int samplesNeeded(float rate);

struct Pitch {
    float hz = 0;        // 0: no clear pitch
    float clarity = 0;   // 0..1 (1 = perfectly periodic)
    float level = 0;     // RMS, as a fraction of full scale
};

// Finds the pitch of x[0..n) (n >= samplesNeeded(rate); extra samples at the
// start are ignored). Quiet input (RMS under minLevel) gives hz = 0.
// `work` is scratch space, reused between calls.
Pitch detect(const float* x, int n, float rate, std::vector<float>& work, float minLevel = 0.004f);

// A frequency as the nearest note in equal temperament against A4 = a4 Hz.
struct Note {
    int midi = 0;        // 69 = A4
    float cents = 0;     // -50..+50: how far off that note
    const char* name = "";   // "C", "C#", ... "B"
    int octave = 0;      // scientific: middle C is C4
};
Note noteFor(float hz, float a4 = 440);
float hzOf(int midi, float a4 = 440);   // the exact frequency of a note

// The guitar's open strings, low to high (E2 A2 D3 G3 B3 E4), as MIDI notes.
constexpr int kStrings[6] = {40, 45, 50, 55, 59, 64};
int nearestString(float hz, float a4 = 440);   // 0..5

// Keeps the reading steady: the median of the last few estimates, reset
// when the note changes for good or the sound stops.
class Smoother {
public:
    float add(float hz);   // returns the steadied frequency (0: none)
    void reset() { n_ = 0; }
private:
    float last_[5] = {};
    int n_ = 0;
};

// -------------------------------------------------------------- metronome

constexpr int kMinBpm = 30, kMaxBpm = 250;
constexpr int kMaxBeats = 12;   // beats per bar: 1 (no accent) to 12
const char* tempoName(int bpm);   // "Andante", "Allegro", ...

// Tap tempo: tap() on every tap (time in seconds); returns the tempo from
// the last few taps, or 0 until there are two. A pause of over 2 s starts again.
class TapTempo {
public:
    int tap(double t);
private:
    double times_[6] = {};
    int n_ = 0;
};

// A short click: a decaying sine (accented: higher and louder).
std::vector<int16_t> makeClick(float rate, bool accent);

// Renders the metronome into a stream of samples: silence with a click at
// every beat, sample-exact, the first beat of each bar accented (unless
// beats per bar is 1). Tempo and beats can change while it runs: the next
// beat moves to one beat at the new tempo after the last.
class MetronomeSynth {
public:
    struct Beat {
        uint64_t sample;   // stream position of the click's start
        int beat;          // 0 = first of the bar
    };
    explicit MetronomeSynth(float rate);
    void setTempo(int bpm);
    void setBeats(int beats);
    int bpm() const { return bpm_; }
    int beats() const { return beats_; }
    // Starts with a beat at the current position.
    void start();
    // Appends n samples to out; each click started is reported in `beats`.
    void render(int16_t* out, int n, std::vector<Beat>* beats = nullptr);
    uint64_t position() const { return pos_; }
    double samplesPerBeat() const { return rate_ * 60.0 / bpm_; }

private:
    float rate_;
    int bpm_ = 100, beats_ = 4;
    std::vector<int16_t> click_, accent_;
    uint64_t pos_ = 0;
    double next_ = 0, last_ = 0;   // the next / last beat's stream position
    int beat_ = 0;                 // beat number of the next click
    const std::vector<int16_t>* playing_ = nullptr;
    size_t clickAt_ = 0;           // samples of the playing click done
};

} // namespace tuner
