#include "apps/MemoAudio.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

#include "apps/MemoFormat.hpp"

using namespace memofmt;

namespace {
constexpr u32 kMicBufSize = 0x10000;   // ~3 s of mic ring buffer at 10.9 kHz
constexpr s64 kTickNs = 10 * 1000000LL;

struct Guard {
    explicit Guard(LightLock& l) : l_(l) { LightLock_Lock(&l_); }
    ~Guard() { LightLock_Unlock(&l_); }
    LightLock& l_;
};
} // namespace

MemoAudio::MemoAudio()
{
    LightLock_Init(&lock_);
    memset(wave_, 0, sizeof wave_);
    peaks_.reserve(kMaxSamples / kPeakBucket + 2);

    dspOk_ = R_SUCCEEDED(ndspInit());   // reference counted: shares Sound's DSP
    if (dspOk_) {
        pcm_ = (int16_t*)linearAlloc(kBufs * kBufSamples * sizeof(int16_t));
        if (!pcm_) {
            ndspExit();
            dspOk_ = false;
        } else {
            ndspChnReset(kChannel);
            ndspChnSetInterp(kChannel, NDSP_INTERP_POLYPHASE);
            rate_ = kRateHz;
            ndspChnSetRate(kChannel, rate_);
            ndspChnSetFormat(kChannel, NDSP_FORMAT_MONO_PCM16);
            float mix[12] = {0};
            mix[0] = mix[1] = 1.0f;
            ndspChnSetMix(kChannel, mix);
        }
    }

    aptHook(&hook_, aptHookCb, this);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    // Just above the UI so the mic ring buffer and the wave buffers are
    // serviced on time; each wake-up is a few microseconds of copying.
    thread_ = threadCreate(threadMain, this, 16 * 1024, std::max(0x18, (int)prio - 1), -2, false);
}

MemoAudio::~MemoAudio()
{
    aptUnhook(&hook_);
    {
        Guard g(lock_);
        if (rec_) stopMicLocked(Stop::User);
        clearChannelLocked();
        state_ = State::Stopped;
        quit_ = true;
    }
    if (thread_) {
        threadJoin(thread_, U64_MAX);
        threadFree(thread_);
    }
    if (dspOk_) {
        ndspChnReset(kChannel);
        ndspExit();
    }
    if (pcm_) linearFree(pcm_);
}

void MemoAudio::threadMain(void* p)
{
    MemoAudio* self = (MemoAudio*)p;
    while (true) {
        {
            Guard g(self->lock_);
            if (self->quit_) return;
            if (self->rec_) self->drainMicLocked();
            if (self->state_ == State::Playing) self->refillLocked();
        }
        svcSleepThread(kTickNs);
    }
}

void MemoAudio::aptHookCb(APT_HookType hook, void* p)
{
    if (hook != APTHOOK_ONSUSPEND && hook != APTHOOK_ONSLEEP && hook != APTHOOK_ONEXIT) return;
    MemoAudio* self = (MemoAudio*)p;
    Guard g(self->lock_);
    if (self->rec_) self->stopMicLocked(Stop::Away);
    if (self->state_ == State::Playing) {
        self->cue_ = self->positionLocked();
        self->clearChannelLocked();
        self->state_ = State::Paused;
    }
}

// ================================================================ recording
bool MemoAudio::startRecording(MemoClip* clip)
{
    stop();
    Guard g(lock_);
    if (rec_) return true;
    micBuf_ = (u8*)memalign(0x1000, kMicBufSize);
    if (!micBuf_) return false;
    if (R_FAILED(micInit(micBuf_, kMicBufSize))) {
        free(micBuf_);
        micBuf_ = nullptr;
        return false;
    }
    micDataSize_ = micGetSampleDataSize() & ~1u;
    if (R_FAILED(MICU_StartSampling(MICU_ENCODING_PCM16_SIGNED, MICU_SAMPLE_RATE_10910, 0, micDataSize_, true))) {
        micExit();
        free(micBuf_);
        micBuf_ = nullptr;
        return false;
    }
    micReadPos_ = 0;
    clip->clear();
    clip->reserve(kMaxSamples);
    rec_ = clip;
    stop_ = Stop::None;
    peaks_.clear();
    bucketPeak_ = 0;
    bucketCount_ = 0;
    level_ = 0;
    dcIn_ = dcOut_ = 0;
    return true;
}

void MemoAudio::drainMicLocked()
{
    const u32 last = micGetLastSampleOffset() & ~1u;
    if (last >= micDataSize_) return;
    int16_t block[512];
    while (micReadPos_ != last && rec_) {
        u32 n = 0;
        while (micReadPos_ != last && n < 512) {
            const int16_t raw = *(const int16_t*)(micBuf_ + micReadPos_);
            micReadPos_ += 2;
            if (micReadPos_ >= micDataSize_) micReadPos_ = 0;
            // One-pole DC blocker: the mic's offset would skew the meter and
            // the playback gain.
            const float x = raw;
            dcOut_ = x - dcIn_ + 0.995f * dcOut_;
            dcIn_ = x;
            const int v = std::max(-32768, std::min(32767, (int)dcOut_));
            block[n++] = (int16_t)v;
            const int a = abs(v);
            bucketPeak_ = std::max(bucketPeak_, a);
            if (++bucketCount_ == kPeakBucket) {
                peaks_.push_back(peakByte(bucketPeak_));
                rec_->notePeak(bucketPeak_);
                level_ = std::max(level_ * 0.6f, peakByte(bucketPeak_) / 255.0f);
                bucketPeak_ = 0;
                bucketCount_ = 0;
            }
        }
        const uint32_t room = kMaxSamples - rec_->samples();
        const uint32_t take = std::min(n, room);
        if (!rec_->append(block, take)) { stopMicLocked(Stop::Memory); return; }
        if (rec_->samples() >= kMaxSamples) { stopMicLocked(Stop::Limit); return; }
    }
}

void MemoAudio::stopMicLocked(Stop reason)
{
    if (!rec_) return;
    MICU_StopSampling();
    if (reason != Stop::Memory && reason != Stop::Limit) drainMicLocked();   // what came in since the last tick
    if (!rec_) return;   // the drain hit the limit and stopped it already
    if (bucketCount_ > 0) {
        peaks_.push_back(peakByte(bucketPeak_));
        rec_->notePeak(bucketPeak_);
        bucketCount_ = 0;
    }
    micExit();
    free(micBuf_);
    micBuf_ = nullptr;
    rec_ = nullptr;
    stop_ = reason;
    level_ = 0;
}

void MemoAudio::stopRecording()
{
    Guard g(lock_);
    stopMicLocked(Stop::User);
}

bool MemoAudio::recording() const { Guard g(lock_); return rec_ != nullptr; }
MemoAudio::Stop MemoAudio::stopReason() const { Guard g(lock_); return stop_; }
uint32_t MemoAudio::recordedSamples() const { Guard g(lock_); return rec_ ? rec_->samples() : 0; }

float MemoAudio::level() const
{
    Guard g(lock_);
    return level_;
}

void MemoAudio::peaks(std::vector<uint8_t>& out, size_t last) const
{
    Guard g(lock_);
    const size_t from = last && peaks_.size() > last ? peaks_.size() - last : 0;
    out.assign(peaks_.begin() + from, peaks_.end());
}

// ================================================================= playback
void MemoAudio::clearChannelLocked()
{
    if (!dspOk_) return;
    ndspChnWaveBufClear(kChannel);
    for (ndspWaveBuf& w : wave_) w.status = NDSP_WBUF_FREE;
    head_ = 0;
    queued_ = 0;
}

void MemoAudio::startLocked(uint32_t from, bool paused)
{
    clearChannelLocked();
    if (!dspOk_ || !clip_) return;
    if (from >= clip_->samples()) from = 0;
    readPos_ = from;
    cue_ = from;
    clip_->want(from);   // a compressed memo decodes from here first
    if (paused) {
        state_ = State::Paused;
        return;
    }
    if (clip_->rate() != rate_) {
        rate_ = clip_->rate();
        ndspChnSetRate(kChannel, rate_);
    }
    ndspChnSetPaused(kChannel, false);
    state_ = State::Playing;
    head_ = 0;
    queueLocked();
}

// Fills free buffers with what's ready to play. A compressed memo may not be
// decoded this far yet: then it waits (the channel runs dry) and carries on
// once the loader catches up.
void MemoAudio::queueLocked()
{
    while (queued_ < kBufs && readPos_ < clip_->samples()) {
        const uint32_t n = clip_->readyFrom(readPos_, std::min(kBufSamples, clip_->samples() - readPos_));
        if (n == 0) return;
        const int i = (head_ + queued_) % kBufs;
        int16_t* dst = pcm_ + i * kBufSamples;
        clip_->copyOut(readPos_, dst, n);
        if (gain_ != 1.0f)
            for (uint32_t k = 0; k < n; k++) dst[k] = (int16_t)std::max(-32768.0f, std::min(32767.0f, dst[k] * gain_));
        DSP_FlushDataCache(dst, n * sizeof(int16_t));
        memset(&wave_[i], 0, sizeof wave_[i]);
        wave_[i].data_vaddr = dst;
        wave_[i].nsamples = n;
        bufStart_[i] = readPos_;
        readPos_ += n;
        ndspChnWaveBufAdd(kChannel, &wave_[i]);
        queued_++;
    }
}

void MemoAudio::refillLocked()
{
    if (!clip_) return;
    while (queued_ > 0 && wave_[head_].status == NDSP_WBUF_DONE) {
        head_ = (head_ + 1) % kBufs;
        queued_--;
    }
    queueLocked();
    if (queued_ == 0 && readPos_ >= clip_->samples()) {   // played to the end
        clearChannelLocked();
        state_ = State::Stopped;
        cue_ = 0;
    }
}

bool MemoAudio::waiting() const
{
    Guard g(lock_);
    return state_ == State::Playing && clip_ && queued_ == 0 && readPos_ < clip_->samples();
}

uint32_t MemoAudio::positionLocked() const
{
    if (state_ != State::Playing || !clip_) return state_ == State::Paused ? cue_ : 0;
    for (int k = 0; k < queued_; k++) {
        const int i = (head_ + k) % kBufs;
        if (wave_[i].status == NDSP_WBUF_PLAYING)
            return std::min(clip_->samples(), bufStart_[i] + std::min<uint32_t>(ndspChnGetSamplePos(kChannel), wave_[i].nsamples));
        if (wave_[i].status == NDSP_WBUF_QUEUED) return bufStart_[i];
    }
    return std::min(readPos_, clip_->samples());
}

void MemoAudio::play(const MemoClip* clip, uint32_t from)
{
    Guard g(lock_);
    if (rec_) return;
    clip_ = clip;
    gain_ = normalizeGain(clip ? clip->peak() : 0);
    startLocked(from, false);
}

void MemoAudio::cue(const MemoClip* clip, uint32_t at)
{
    Guard g(lock_);
    if (rec_) return;
    clip_ = clip;
    gain_ = normalizeGain(clip ? clip->peak() : 0);
    startLocked(at, true);
}

void MemoAudio::pause()
{
    Guard g(lock_);
    if (state_ != State::Playing) return;
    cue_ = positionLocked();
    clearChannelLocked();
    state_ = State::Paused;
}

void MemoAudio::resume()
{
    Guard g(lock_);
    if (state_ == State::Paused) startLocked(cue_, false);
}

void MemoAudio::stop()
{
    Guard g(lock_);
    clearChannelLocked();
    state_ = State::Stopped;
    cue_ = 0;
}

void MemoAudio::seek(uint32_t sample)
{
    Guard g(lock_);
    if (!clip_ || state_ == State::Stopped || clip_->samples() == 0) return;
    startLocked(std::min(sample, clip_->samples() - 1), state_ == State::Paused);
}

MemoAudio::State MemoAudio::state() const { Guard g(lock_); return state_; }
uint32_t MemoAudio::position() const { Guard g(lock_); return positionLocked(); }
