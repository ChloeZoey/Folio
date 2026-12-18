#pragma once
// Tuner & metronome.
//
// Tuner: listens with the microphone (only while this tab is open; stopped
// on HOME and sleep, and started again on return), finds the pitch several
// times a second (apps/TunerMath, YIN) and shows the nearest note, its
// octave and how many cents off it is on a needle, with the nearest guitar
// string. The reference A (A4) is 440 Hz, adjustable from 430 to 450.
// Metronome: 30-250 BPM (- / +, hold to go faster, or Tap / X a few times),
// 1-12 beats per bar with the first accented, a visual beat on top; A starts
// and stops. Clicks are synthesized and timed to the sample (TunerAudio).
// L / R switch tabs. Settings are kept in tuner.json.

#include <memory>

#include "apps/TunerAudio.hpp"
#include "apps/TunerMath.hpp"
#include "core/Scene.hpp"
#include "ui/Widgets.hpp"

class TunerScene : public Scene {
public:
    enum Tab { TunerTab, MetronomeTab };
    explicit TunerScene(int tab = TunerTab);
    ~TunerScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return tab_ == TunerTab ? "Tuner" : "Metronome"; }
    bool usesFocus() const override { return true; }

private:
    void load();
    void save() const;
    void setTab(int tab);
    void updateTuner(App& app, const Input& in, float dt);
    void updateMetronome(App& app, const Input& in, float dt);
    void setBpm(int bpm);
    void toggleMetronome(App& app);
    void drawTunerTop(Gfx& g);
    void drawMetronomeTop(Gfx& g);
    void drawTunerBottom(Gfx& g);
    void drawMetronomeBottom(Gfx& g);
    bool repeatHeld(const Input& in, float x, float y, float w, float h, float dt, int id);

    std::unique_ptr<TunerAudio> audio_;
    int tab_ = TunerTab;
    int a4_ = 440;
    int bpm_ = 100, beats_ = 4;

    // Tuner
    bool micOk_ = true;
    uint32_t serial_ = 0;
    tuner::Smoother smooth_;
    float hz_ = 0;            // steadied reading (0: none)
    float shownCents_ = 0;    // the needle, easing toward the reading
    float sinceSound_ = 10;   // seconds since the last clear pitch
    float level_ = 0;         // input level, 0..1 for the meter

    // Metronome
    tuner::TapTempo taps_;
    double clock_ = 0;
    int beat_ = -1;           // sounding beat, or -1
    float beatAge_ = 0;
    int lastBeat_ = -1;

    int held_ = -1;           // button held (ids below)
    float holdTime_ = 0, repeatTime_ = 0;
    BackButton back_;
};
