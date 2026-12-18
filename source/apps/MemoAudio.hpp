#pragma once
// Microphone recording and ndsp playback for Voice Memos.
//
// A worker thread (a little above the UI's priority, waking every 10 ms)
// copies samples out of the mic service's ring buffer into a MemoClip and
// keeps a few small wave buffers queued on the playback channel, so neither
// depends on the scene being updated every frame (an alarm or the lock screen
// on top doesn't drop audio). It also hooks APT: going to the HOME menu,
// sleeping or exiting stops a recording (see stopReason()) and pauses
// playback.
//
// Playback plays a MemoClip at its own rate (the mic's 10.9 kHz, or 12 kHz
// for a compressed memo, decoded by memos::Loader while it plays).
//
// Playback uses ndsp channel kChannel; core/Sound uses channels 0-8 for its
// effects and the alarm. ndspInit/ndspExit are reference counted, so this
// shares the DSP that Sound set up.

#include <3ds.h>
#include <cstdint>
#include <vector>

#include "apps/MemoStore.hpp"

class MemoAudio {
public:
    static constexpr int kChannel = 20;

    MemoAudio();
    ~MemoAudio();
    MemoAudio(const MemoAudio&) = delete;
    MemoAudio& operator=(const MemoAudio&) = delete;

    // ---- recording (stops playback first)
    enum class Stop { None, User, Limit, Memory, Away };
    // Records into `clip` (cleared; must outlive the recording). False if the
    // microphone can't be opened.
    bool startRecording(MemoClip* clip);
    void stopRecording();                // drains what's left, frees the mic
    bool recording() const;
    Stop stopReason() const;             // why the last recording ended
    uint32_t recordedSamples() const;
    float level() const;                 // 0..1, recent loudness (decays)
    // Waveform bars recorded so far (memofmt::kPeakBucket samples each);
    // `last` > 0 copies only the newest ones.
    void peaks(std::vector<uint8_t>& out, size_t last = 0) const;

    // ---- playback
    bool canPlay() const { return dspOk_; }
    enum class State { Stopped, Playing, Paused };
    void play(const MemoClip* clip, uint32_t from);   // clip must outlive playback
    void cue(const MemoClip* clip, uint32_t at);       // paused at `at`; resume() plays
    void pause();
    void resume();
    void stop();
    void seek(uint32_t sample);          // keeps playing or paused (no-op when stopped)
    State state() const;
    uint32_t position() const;
    // Playing, but the part of a compressed memo it's at isn't decoded yet.
    bool waiting() const;

private:
    static void threadMain(void* self);
    static void aptHookCb(APT_HookType hook, void* self);
    void drainMicLocked();
    void stopMicLocked(Stop reason);
    void startLocked(uint32_t from, bool paused);
    void refillLocked();
    void queueLocked();
    void clearChannelLocked();
    uint32_t positionLocked() const;

    mutable LightLock lock_;
    Thread thread_ = nullptr;
    volatile bool quit_ = false;
    aptHookCookie hook_;

    // Recording
    u8* micBuf_ = nullptr;
    u32 micDataSize_ = 0;
    u32 micReadPos_ = 0;
    MemoClip* rec_ = nullptr;
    Stop stop_ = Stop::None;
    std::vector<uint8_t> peaks_;
    int bucketPeak_ = 0;
    uint32_t bucketCount_ = 0;
    float level_ = 0;
    float dcIn_ = 0, dcOut_ = 0;   // DC-blocking filter state

    // Playback
    static constexpr int kBufs = 4;
    static constexpr uint32_t kBufSamples = 4096;
    bool dspOk_ = false;
    int16_t* pcm_ = nullptr;       // linear memory, kBufs * kBufSamples
    ndspWaveBuf wave_[kBufs];
    uint32_t bufStart_[kBufs] = {};
    int head_ = 0;                 // oldest queued buffer
    int queued_ = 0;
    const MemoClip* clip_ = nullptr;
    uint32_t readPos_ = 0;         // next sample to queue
    uint32_t cue_ = 0;             // position while paused
    float gain_ = 1.0f;
    float rate_ = 0;               // the channel's sample rate (the clip's)
    State state_ = State::Stopped;
};
