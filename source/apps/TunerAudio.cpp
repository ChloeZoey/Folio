#include "apps/TunerAudio.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

namespace {
constexpr u32 kMicBufSize = 0x10000;          // the mic's own ring: 2 s at 16 kHz
constexpr uint32_t kRing = 4096;              // ours: 250 ms (more than one analysis needs)
constexpr float kDspRate = 32728.498f;        // ndsp's output rate: clicks play without resampling
constexpr s64 kAudioTickNs = 5 * 1000000LL;
constexpr s64 kAnalysisTickNs = 120 * 1000000LL;

struct Guard {
    explicit Guard(LightLock& l) : l_(l) { LightLock_Lock(&l_); }
    ~Guard() { LightLock_Unlock(&l_); }
    LightLock& l_;
};
} // namespace

TunerAudio::TunerAudio() : synth_(kDspRate)
{
    LightLock_Init(&lock_);
    memset(wave_, 0, sizeof wave_);
    ring_.assign(kRing, 0.0f);
    beats_.reserve(64);

    dspOk_ = R_SUCCEEDED(ndspInit());   // reference counted: shares Sound's DSP
    if (dspOk_) {
        pcm_ = (int16_t*)linearAlloc(kBufs * kBufSamples * sizeof(int16_t));
        if (!pcm_) {
            ndspExit();
            dspOk_ = false;
        } else {
            ndspChnReset(kChannel);
            ndspChnSetInterp(kChannel, NDSP_INTERP_NONE);
            ndspChnSetRate(kChannel, kDspRate);
            ndspChnSetFormat(kChannel, NDSP_FORMAT_MONO_PCM16);
            float mix[12] = {0};
            mix[0] = mix[1] = 1.0f;
            ndspChnSetMix(kChannel, mix);
        }
    }

    aptHook(&hook_, aptHookCb, this);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    audio_ = threadCreate(audioMain, this, 16 * 1024, std::max(0x18, (int)prio - 1), -2, false);
    analysis_ = threadCreate(analysisMain, this, 32 * 1024, std::min(0x3F, (int)prio + 1), -2, false);
}

TunerAudio::~TunerAudio()
{
    aptUnhook(&hook_);
    {
        Guard g(lock_);
        stopMicLocked();
        clearChannelLocked();
        running_ = false;
        quit_ = true;
    }
    for (Thread t : {audio_, analysis_}) {
        if (!t) continue;
        threadJoin(t, U64_MAX);
        threadFree(t);
    }
    if (dspOk_) {
        ndspChnReset(kChannel);
        ndspExit();
    }
    if (pcm_) linearFree(pcm_);
}

void TunerAudio::aptHookCb(APT_HookType hook, void* p)
{
    if (hook != APTHOOK_ONSUSPEND && hook != APTHOOK_ONSLEEP && hook != APTHOOK_ONEXIT) return;
    TunerAudio* self = (TunerAudio*)p;
    Guard g(self->lock_);
    if (self->listening_) {
        self->stopMicLocked();
        self->awayStop_ = true;
    }
    if (self->running_) {
        self->clearChannelLocked();
        self->running_ = false;
    }
}

void TunerAudio::audioMain(void* p)
{
    TunerAudio* self = (TunerAudio*)p;
    while (true) {
        {
            Guard g(self->lock_);
            if (self->quit_) return;
            if (self->listening_) self->drainMicLocked();
            if (self->running_) self->refillLocked();
        }
        svcSleepThread(kAudioTickNs);
    }
}

void TunerAudio::analysisMain(void* p)
{
    TunerAudio* self = (TunerAudio*)p;
    const int need = tuner::samplesNeeded(tuner::kMicRate);
    std::vector<float> samples(need), work;
    while (true) {
        svcSleepThread(kAnalysisTickNs);
        {
            Guard g(self->lock_);
            if (self->quit_) return;
            if (!self->listening_ || self->ringPos_ < (uint32_t)need) continue;
            // The newest `need` samples, oldest first.
            const uint32_t from = self->ringPos_ - need;
            for (int i = 0; i < need; i++) samples[i] = self->ring_[(from + i) & (kRing - 1)];
        }
        const u64 t0 = svcGetSystemTick();
        const tuner::Pitch pitch = tuner::detect(samples.data(), need, tuner::kMicRate, work);
        const float ms = (float)((svcGetSystemTick() - t0) / (double)SYSCLOCK_ARM11 * 1000.0);
        Guard g(self->lock_);
        self->reading_.pitch = pitch;
        self->reading_.ms = ms;
        self->reading_.serial++;
    }
}

// ================================================================== tuner
bool TunerAudio::startListening()
{
    Guard g(lock_);
    if (listening_) return true;
    micBuf_ = (u8*)memalign(0x1000, kMicBufSize);
    if (!micBuf_) return false;
    if (R_FAILED(micInit(micBuf_, kMicBufSize))) {
        free(micBuf_);
        micBuf_ = nullptr;
        return false;
    }
    micDataSize_ = micGetSampleDataSize() & ~1u;
    if (R_FAILED(MICU_StartSampling(MICU_ENCODING_PCM16_SIGNED, MICU_SAMPLE_RATE_16360, 0, micDataSize_, true))) {
        micExit();
        free(micBuf_);
        micBuf_ = nullptr;
        return false;
    }
    micReadPos_ = 0;
    ringPos_ = 0;
    reading_ = Reading{};
    listening_ = true;
    return true;
}

void TunerAudio::drainMicLocked()
{
    const u32 last = micGetLastSampleOffset() & ~1u;
    if (last >= micDataSize_) return;
    while (micReadPos_ != last) {
        ring_[ringPos_++ & (kRing - 1)] = *(const int16_t*)(micBuf_ + micReadPos_);
        micReadPos_ += 2;
        if (micReadPos_ >= micDataSize_) micReadPos_ = 0;
    }
}

void TunerAudio::stopMicLocked()
{
    if (!listening_) return;
    MICU_StopSampling();
    micExit();
    free(micBuf_);
    micBuf_ = nullptr;
    listening_ = false;
    reading_ = Reading{};
}

void TunerAudio::stopListening()
{
    Guard g(lock_);
    stopMicLocked();
}

bool TunerAudio::listening() const { Guard g(lock_); return listening_; }

bool TunerAudio::takeAwayStop()
{
    Guard g(lock_);
    const bool was = awayStop_;
    awayStop_ = false;
    return was;
}

TunerAudio::Reading TunerAudio::reading() const { Guard g(lock_); return reading_; }

// ============================================================== metronome
void TunerAudio::clearChannelLocked()
{
    if (!dspOk_) return;
    ndspChnWaveBufClear(kChannel);
    for (ndspWaveBuf& w : wave_) w.status = NDSP_WBUF_FREE;
    head_ = 0;
}

void TunerAudio::startMetronome(int bpm, int beats)
{
    Guard g(lock_);
    if (!dspOk_) return;
    clearChannelLocked();
    synth_.setTempo(bpm);
    synth_.setBeats(beats);
    synth_.start();
    beats_.clear();
    ndspChnSetPaused(kChannel, false);
    for (int i = 0; i < kBufs; i++) {
        int16_t* dst = pcm_ + i * kBufSamples;
        bufStart_[i] = synth_.position();
        synth_.render(dst, kBufSamples, &beats_);
        DSP_FlushDataCache(dst, kBufSamples * sizeof(int16_t));
        memset(&wave_[i], 0, sizeof wave_[i]);
        wave_[i].data_vaddr = dst;
        wave_[i].nsamples = kBufSamples;
        ndspChnWaveBufAdd(kChannel, &wave_[i]);
    }
    head_ = 0;
    running_ = true;
}

void TunerAudio::refillLocked()
{
    while (wave_[head_].status == NDSP_WBUF_DONE) {
        const int i = head_;
        head_ = (head_ + 1) % kBufs;
        int16_t* dst = pcm_ + i * kBufSamples;
        bufStart_[i] = synth_.position();
        synth_.render(dst, kBufSamples, &beats_);
        DSP_FlushDataCache(dst, kBufSamples * sizeof(int16_t));
        wave_[i].status = NDSP_WBUF_FREE;
        ndspChnWaveBufAdd(kChannel, &wave_[i]);
    }
    // Keep only the clicks the screen may still need.
    if (beats_.size() > 32) beats_.erase(beats_.begin(), beats_.end() - 8);
}

void TunerAudio::stopMetronome()
{
    Guard g(lock_);
    clearChannelLocked();
    running_ = false;
    beats_.clear();
}

bool TunerAudio::metronomeRunning() const { Guard g(lock_); return running_; }

void TunerAudio::setTempo(int bpm) { Guard g(lock_); synth_.setTempo(bpm); }
void TunerAudio::setBeats(int beats) { Guard g(lock_); synth_.setBeats(beats); }

uint64_t TunerAudio::playedLocked() const
{
    for (int k = 0; k < kBufs; k++) {
        const int i = (head_ + k) % kBufs;
        if (wave_[i].status == NDSP_WBUF_PLAYING)
            return bufStart_[i] + std::min<uint32_t>(ndspChnGetSamplePos(kChannel), kBufSamples);
        if (wave_[i].status == NDSP_WBUF_QUEUED) return bufStart_[i];
    }
    return synth_.position();
}

int TunerAudio::currentBeat(float* age) const
{
    Guard g(lock_);
    if (!running_) return -1;
    const uint64_t now = playedLocked();
    for (size_t k = beats_.size(); k-- > 0;) {
        if (beats_[k].sample <= now) {
            if (age) *age = (float)((now - beats_[k].sample) / kDspRate);
            return beats_[k].beat;
        }
    }
    return -1;
}
