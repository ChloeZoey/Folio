#pragma once
// Microphone listening and metronome clicks for the Tuner.
//
// Two threads:
//   - audio (a little above the UI, every 5 ms): copies the mic's samples
//     into a ring and keeps the metronome's wave buffers queued, so neither
//     depends on the scene being drawn on time;
//   - analysis (a little below the UI, so it only runs while the UI waits
//     for the next frame): about 8 times a second, finds the pitch of the
//     newest ~110 ms of sound (tuner::detect, about 0.4 M multiply-adds).
// An APT hook stops the mic and the metronome on HOME, sleep and exit
// (awayStopped() tells the scene to start listening again on return).
//
// Clicks play on ndsp channel kChannel at the DSP's own rate, rendered
// sample-exact by tuner::MetronomeSynth (core/Sound uses 0-9, Voice 20).

#include <3ds.h>
#include <cstdint>
#include <vector>

#include "apps/TunerMath.hpp"

class TunerAudio {
public:
    static constexpr int kChannel = 21;

    TunerAudio();
    ~TunerAudio();
    TunerAudio(const TunerAudio&) = delete;
    TunerAudio& operator=(const TunerAudio&) = delete;

    // ---- tuner
    bool startListening();      // false if the microphone can't be opened
    void stopListening();
    bool listening() const;
    bool takeAwayStop();        // HOME/sleep stopped listening since the last call
    struct Reading {
        tuner::Pitch pitch;
        uint32_t serial = 0;    // goes up with every analysis
        float ms = 0;           // how long the last analysis took
    };
    Reading reading() const;

    // ---- metronome
    bool canClick() const { return dspOk_; }
    void startMetronome(int bpm, int beats);
    void stopMetronome();
    bool metronomeRunning() const;
    void setTempo(int bpm);
    void setBeats(int beats);
    // The beat now sounding (0 = first of the bar), -1 when stopped, and
    // seconds since its click.
    int currentBeat(float* age) const;

private:
    static void audioMain(void* self);
    static void analysisMain(void* self);
    static void aptHookCb(APT_HookType hook, void* self);
    void drainMicLocked();
    void stopMicLocked();
    void refillLocked();
    void clearChannelLocked();
    uint64_t playedLocked() const;

    mutable LightLock lock_;
    Thread audio_ = nullptr, analysis_ = nullptr;
    volatile bool quit_ = false;
    aptHookCookie hook_;

    // Mic
    u8* micBuf_ = nullptr;
    u32 micDataSize_ = 0, micReadPos_ = 0;
    bool listening_ = false, awayStop_ = false;
    std::vector<float> ring_;   // newest samples, a power of two long
    uint32_t ringPos_ = 0;      // total samples written
    Reading reading_;

    // Metronome
    static constexpr int kBufs = 4;
    static constexpr int kBufSamples = 512;   // ~16 ms each at the DSP rate
    bool dspOk_ = false;
    int16_t* pcm_ = nullptr;    // linear memory, kBufs * kBufSamples
    ndspWaveBuf wave_[kBufs];
    uint64_t bufStart_[kBufs] = {};
    int head_ = 0;              // oldest queued buffer
    bool running_ = false;
    tuner::MetronomeSynth synth_;
    std::vector<tuner::MetronomeSynth::Beat> beats_;   // recent clicks (stream positions)
};
