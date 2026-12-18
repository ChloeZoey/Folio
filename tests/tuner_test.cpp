// Host-side unit tests for the Tuner's maths: pitch detection on synthetic
// strings, note names, smoothing, tap tempo and the metronome's timing.
// Run: tools/test.sh (`tuner_test --bench` times the analysis).
#include "apps/TunerMath.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

using namespace tuner;
int fails = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

constexpr double kPi = 3.14159265358979323846;

// A plucked string: fundamental plus decaying harmonics (the 2nd often as
// strong as the first), a little noise, as int16-range floats.
std::vector<float> signal(double hz, int n, bool harmonics, double noise, unsigned seed, double phase = 0.3)
{
    std::mt19937 rng(seed);
    std::normal_distribution<double> g(0, 1);
    std::vector<float> x(n);
    const double amps[] = {1.0, 0.9, 0.5, 0.35, 0.2, 0.12, 0.08};
    for (int i = 0; i < n; i++) {
        const double t = i / (double)kMicRate;
        double v = 0;
        const int parts = harmonics ? 7 : 1;
        for (int h = 0; h < parts; h++) {
            if (hz * (h + 1) > kMicRate / 2) break;
            v += amps[h] * std::sin(2 * kPi * hz * (h + 1) * t + phase * (h + 1));
        }
        x[i] = (float)(v * 6000 / (harmonics ? 2.5 : 1) + noise * 6000 * g(rng) + 300);   // + a mic offset
    }
    return x;
}

double centsOff(double got, double want) { return 1200 * std::log2(got / want); }

int main(int argc, char** argv)
{
    const int n = samplesNeeded(kMicRate);
    std::vector<float> work;
    double worst = 0;

    // Guitar strings and A4, in tune and detuned, pure and with harmonics.
    const int notes[] = {40, 45, 50, 55, 59, 64, 69, 76, 81};   // E2 A2 D3 G3 B3 E4 A4 E5 A5
    int tried = 0;
    for (int m : notes) {
        for (double detune : {0.0, -23.0, 11.0, 37.0}) {
            for (int kind = 0; kind < 3; kind++) {
                const double hz = hzOf(m) * std::pow(2.0, detune / 1200);
                const bool harm = kind > 0;
                const double noise = kind == 2 ? 0.05 : 0.0;
                const auto x = signal(hz, n, harm, noise, (unsigned)(m * 7 + kind));
                const Pitch p = detect(x.data(), n, kMicRate, work);
                const double c = p.hz > 0 ? centsOff(p.hz, hz) : 999;
                worst = std::max(worst, std::fabs(c));
                tried++;
                if (std::fabs(c) > 2.0) {
                    fails++;
                    printf("FAIL %.2f Hz (midi %d %+0.f c, %s): got %.2f Hz, %+.2f cents\n", hz, m, detune,
                           kind == 0 ? "sine" : kind == 1 ? "harmonics" : "harmonics+noise", p.hz, c);
                }
                const Note note = noteFor(p.hz);
                if (p.hz > 0 && (note.midi != m + (int)std::lround(detune / 100) || std::fabs(note.cents - detune) > 2.5)) {
                    fails++;
                    printf("FAIL note for %.2f Hz: midi %d %+.1f c\n", hz, note.midi, note.cents);
                }
            }
        }
    }
    printf("tuner_test: %d signals, worst error %.2f cents\n", tried, worst);

    // A different A4.
    {
        const auto x = signal(432, n, true, 0, 5);
        const Pitch p = detect(x.data(), n, kMicRate, work);
        const Note note = noteFor(p.hz, 432);
        CHECK(note.midi == 69 && std::fabs(note.cents) < 2);
        CHECK(std::fabs(noteFor(p.hz, 440).cents - centsOff(432, 440)) < 2);
    }
    // Silence and noise: no pitch.
    {
        std::vector<float> quiet(n, 300.0f);
        CHECK(detect(quiet.data(), n, kMicRate, work).hz == 0);
        std::mt19937 rng(3);
        std::normal_distribution<double> g(0, 4000);
        std::vector<float> hiss(n);
        for (float& v : hiss) v = (float)g(rng);
        CHECK(detect(hiss.data(), n, kMicRate, work).hz == 0);
    }

    // Note names.
    {
        Note a = noteFor(440);
        CHECK(a.midi == 69 && std::strcmp(a.name, "A") == 0 && a.octave == 4 && std::fabs(a.cents) < 0.01);
        Note c = noteFor(261.63f);
        CHECK(std::strcmp(c.name, "C") == 0 && c.octave == 4);
        Note e = noteFor(82.41f);
        CHECK(std::strcmp(e.name, "E") == 0 && e.octave == 2);
        Note b = noteFor(hzOf(59) * 1.01f);   // B3 + 17 cents
        CHECK(std::strcmp(b.name, "B") == 0 && b.octave == 3 && std::fabs(b.cents - 17.2f) < 0.3f);
        Note fs = noteFor(hzOf(66));
        CHECK(std::strcmp(fs.name, "F#") == 0 && fs.octave == 4);
        CHECK(nearestString(83) == 0 && nearestString(110) == 1 && nearestString(330) == 5 && nearestString(250) == 4);
    }
    // Smoothing: steady through an outlier, starts over on a new note.
    {
        Smoother s;
        s.add(110); s.add(110.2f); s.add(109.9f);
        CHECK(std::fabs(s.add(112.5f) - 110.1f) < 0.2f);   // one wobble (within 60 cents)
        CHECK(std::fabs(s.add(147) - 147) < 0.01f);        // a new note
        CHECK(s.add(0) == 0);
    }

    // Tap tempo.
    {
        TapTempo t;
        CHECK(t.tap(10.0) == 0);
        CHECK(t.tap(10.5) == 120);
        CHECK(t.tap(11.0) == 120);
        CHECK(t.tap(11.52) == 118);
        CHECK(t.tap(20.0) == 0);          // long pause: starts again
        CHECK(t.tap(20.25) == 240);
        CHECK(t.tap(20.27) == 250);       // clamped
        TapTempo slow;
        slow.tap(0); CHECK(slow.tap(1.9) == 32);
        CHECK(std::strcmp(tempoName(120), "Allegro") == 0 && std::strcmp(tempoName(40), "Largo") == 0);
    }

    // Metronome: sample-exact beats, accents, tempo changes, no drift.
    {
        const float rate = 32728.5f;
        MetronomeSynth m(rate);
        m.setTempo(120);
        m.setBeats(3);
        m.start();
        std::vector<MetronomeSynth::Beat> beats;
        std::vector<int16_t> buf(1000);
        int16_t peakAccent = 0, peakNormal = 0;
        for (int k = 0; k < 33 * 60; k++) {   // ~60 s in odd-sized chunks
            m.render(buf.data(), (int)buf.size(), &beats);
            for (int16_t v : buf) {
                const int bi = beats.empty() ? 0 : beats.back().beat;
                if (bi == 0) peakAccent = std::max(peakAccent, v); else peakNormal = std::max(peakNormal, v);
            }
        }
        CHECK(beats.size() == 121);   // 0 s .. 60 s inclusive at 2 per second
        bool exact = true, order = true;
        for (size_t i = 0; i < beats.size(); i++) {
            const double want = i * rate * 0.5;
            if ((double)beats[i].sample < want || (double)beats[i].sample >= want + 1) exact = false;
            if (beats[i].beat != (int)(i % 3)) order = false;
        }
        CHECK(exact);
        CHECK(order);
        CHECK(peakAccent > peakNormal && peakNormal > 10000);

        // Faster: the next beat is one new beat after the last one.
        beats.clear();
        // (60 s in, the last beat was 16290 samples ago: at 240 the next is due now.)
        const double lastBeat = 120 * rate * 0.5;
        const double due = std::max((double)m.position(), lastBeat + rate * 0.25);
        m.setTempo(240);
        for (int k = 0; k < 20; k++) m.render(buf.data(), (int)buf.size(), &beats);
        CHECK(!beats.empty() && (double)beats[0].sample >= due && (double)beats[0].sample < due + 1);
        // Slower, right after a beat: the next one is a new (longer) beat later.
        std::vector<MetronomeSynth::Beat> b3;
        while (b3.empty()) m.render(buf.data(), 1, &b3);
        const uint64_t at = b3[0].sample;
        m.setTempo(60);
        b3.clear();
        for (int k = 0; k < 40; k++) m.render(buf.data(), (int)buf.size(), &b3);
        CHECK(!b3.empty() && (double)b3[0].sample > at + rate - 1 && (double)b3[0].sample < at + rate + 1);
        CHECK(beats.size() >= 2 && std::llabs((long long)(beats[1].sample - beats[0].sample) - (long long)(rate * 0.25)) <= 1);
        // One beat per bar: never accented.
        MetronomeSynth one(rate);
        one.setTempo(60);
        one.setBeats(1);
        one.start();
        std::vector<int16_t> b2(2000);
        one.render(b2.data(), 2000);
        int16_t pk = 0;
        for (int16_t v : b2) pk = std::max(pk, v);
        CHECK(pk < peakAccent);
    }

    if (argc > 1 && std::strcmp(argv[1], "--bench") == 0) {
        const auto x = signal(82.41, n, true, 0.02, 9);
        const int reps = 2000;
        const auto t0 = std::chrono::steady_clock::now();
        float sum = 0;
        for (int i = 0; i < reps; i++) sum += detect(x.data(), n, kMicRate, work).hz;
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / reps;
        printf("detect: %d samples (window %d), %.1f us per analysis on this PC (%.1f)\n", n, kWindow, us, sum / reps);
    }

    if (fails) { printf("tuner_test: %d failure(s)\n", fails); return 1; }
    printf("tuner_test: all passed\n");
    return 0;
}
