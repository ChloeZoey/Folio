// MemoClip (see MemoStore.hpp): no 3DS dependencies, so the host tests can
// check it.
#include "apps/MemoStore.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>

#include "apps/MemoFormat.hpp"

using namespace memofmt;

// ================================================================= MemoClip
MemoClip::MemoClip() : rate_(kRateHz) {}

void MemoClip::clear()
{
    for (int16_t* c : chunks_) free(c);
    chunks_.clear();
    chunks_.shrink_to_fit();
    samples_ = 0;
    peak_ = 0;
    rate_ = kRateHz;
    ready_.reset();
    want_.store(0);
}

void MemoClip::swap(MemoClip& o)
{
    chunks_.swap(o.chunks_);
    std::swap(samples_, o.samples_);
    std::swap(peak_, o.peak_);
    std::swap(rate_, o.rate_);
    ready_.swap(o.ready_);
    const uint32_t w = want_.load();
    want_.store(o.want_.load());
    o.want_.store(w);
}

void MemoClip::reserve(uint32_t samples)
{
    chunks_.reserve((samples + kChunkSamples - 1) / kChunkSamples);
}

bool MemoClip::append(const int16_t* s, uint32_t n)
{
    while (n > 0) {
        const uint32_t used = samples_ % kChunkSamples;
        if (used == 0 && samples_ / kChunkSamples == chunks_.size()) {
            if (chunks_.size() == chunks_.capacity()) return false;   // past what was reserved
            int16_t* c = (int16_t*)malloc(kChunkSamples * sizeof(int16_t));
            if (!c) return false;
            chunks_.push_back(c);
        }
        const uint32_t take = std::min(n, kChunkSamples - used);
        memcpy(chunks_[samples_ / kChunkSamples] + used, s, take * sizeof(int16_t));
        s += take;
        n -= take;
        samples_ += take;
    }
    return true;
}

void MemoClip::copyOut(uint32_t from, int16_t* dst, uint32_t n) const
{
    while (n > 0 && from < samples_) {
        const uint32_t off = from % kChunkSamples;
        const uint32_t take = std::min({n, kChunkSamples - off, samples_ - from});
        memcpy(dst, chunks_[from / kChunkSamples] + off, take * sizeof(int16_t));
        dst += take;
        from += take;
        n -= take;
    }
    if (n) memset(dst, 0, n * sizeof(int16_t));
}

uint32_t MemoClip::blockSamples(size_t i) const
{
    const uint32_t start = (uint32_t)i * kChunkSamples;
    return start >= samples_ ? 0 : std::min(kChunkSamples, samples_ - start);
}

bool MemoClip::allocate(uint32_t samples, float rate)
{
    clear();
    const size_t n = (samples + kChunkSamples - 1) / kChunkSamples;
    chunks_.reserve(n);
    for (size_t i = 0; i < n; i++) {
        int16_t* c = (int16_t*)malloc(kChunkSamples * sizeof(int16_t));
        if (!c) { clear(); return false; }
        chunks_.push_back(c);
    }
    ready_.reset(new (std::nothrow) std::atomic<uint8_t>[n ? n : 1]);
    if (!ready_) { clear(); return false; }
    for (size_t i = 0; i < n; i++) ready_[i].store(0);
    samples_ = samples;
    rate_ = rate;
    return true;
}

void MemoClip::markReady(size_t i)
{
    if (ready_ && i < chunks_.size()) ready_[i].store(1, std::memory_order_release);
}

bool MemoClip::ready(size_t i) const
{
    return !ready_ || (i < chunks_.size() && ready_[i].load(std::memory_order_acquire) != 0);
}

bool MemoClip::allReady() const
{
    for (size_t i = 0; i < chunks_.size(); i++) if (!ready(i)) return false;
    return true;
}

uint32_t MemoClip::readyFrom(uint32_t from, uint32_t max) const
{
    if (from >= samples_) return 0;
    max = std::min(max, samples_ - from);
    if (!ready_) return max;
    uint32_t n = 0;
    while (n < max) {
        const uint32_t at = from + n;
        if (!ready(at / kChunkSamples)) break;
        n += std::min(max - n, kChunkSamples - at % kChunkSamples);
    }
    return n;
}

long MemoClip::nextToFill() const
{
    const size_t n = chunks_.size();
    const size_t from = std::min<size_t>(wanted() / kChunkSamples, n);
    for (size_t i = from; i < n; i++) if (!ready(i)) return (long)i;
    for (size_t i = 0; i < from; i++) if (!ready(i)) return (long)i;
    return -1;
}
