#pragma once
// Voice memos: the list (memos.json, a private store like notes.json) and the
// audio files (memos/<id>.wav, see MemoFormat.hpp for the layout).
//
// Audio is far too big for the background SD writer's copy-everything queue,
// so it is streamed to and from the card block by block (encrypting or
// decrypting each block) on whatever thread calls it: run it with
// App::runBusy. Files are written to "<file>.tmp" and renamed, like every
// other Folio save.

#include <cstdint>
#include <string>
#include <vector>

#include "core/Busy.hpp"

// Samples in malloc'd blocks of memofmt::kChunkSamples: a 10-minute memo
// (13 MB) needs no single huge allocation, and running out of memory is
// reported instead of aborting.
class MemoClip {
public:
    MemoClip() = default;
    ~MemoClip() { clear(); }
    MemoClip(const MemoClip&) = delete;
    MemoClip& operator=(const MemoClip&) = delete;

    void clear();
    void swap(MemoClip& o);
    // Room for the block pointers of `samples` samples (so append never
    // reallocates the pointer list).
    void reserve(uint32_t samples);
    bool append(const int16_t* s, uint32_t n);   // false: out of memory
    void copyOut(uint32_t from, int16_t* dst, uint32_t n) const;

    uint32_t samples() const { return samples_; }
    int peak() const { return peak_; }            // largest |sample|
    void notePeak(int p) { if (p > peak_) peak_ = p; }
    size_t blocks() const { return chunks_.size(); }
    const int16_t* block(size_t i) const { return chunks_[i]; }
    uint32_t blockSamples(size_t i) const;

private:
    std::vector<int16_t*> chunks_;
    uint32_t samples_ = 0;
    int peak_ = 0;
};

struct Memo {
    int id = 0;
    std::string name;
    long long created = 0;          // console-clock ms
    uint32_t samples = 0;
    std::vector<uint8_t> wave;      // memofmt::kOverviewBars waveform bars

    long long durationMs() const;
};

namespace memos {

std::vector<Memo>& all();           // newest first
void save();
bool blocked();                     // memos.json exists but can't be read (locked or damaged)
int newId();
Memo* find(int id);
void remove(int id);                // from the list and the card
std::string defaultName(long long ms);   // "Dec 16, 9:41 PM"

std::string audioFile(int id);      // "memos/<id>.wav"
enum class Load { Ok, Missing, Locked, Corrupt, NoMemory };
// Writes encrypted when data encryption is on (refuses without the key).
bool writeAudio(int id, const MemoClip& clip, const Progress& progress = Progress());
Load readAudio(int id, MemoClip& out, const Progress& progress = Progress());

// A memo's audio a block (memofmt::kChunkSamples) at a time, decrypted as
// it goes: for sending it somewhere (the Wi-Fi Transfer download) without
// holding all of it. Call it from one thread only.
class AudioStream {
public:
    AudioStream();
    ~AudioStream();
    AudioStream(const AudioStream&) = delete;
    AudioStream& operator=(const AudioStream&) = delete;
    Load open(int id);
    bool next(std::string& pcm);   // raw 16-bit samples; false at the end (failed(): damaged)
    bool failed() const;
    uint32_t knownSamples() const; // plain files: from the header; encrypted: 0 (see Memo::samples)

private:
    struct Impl;
    Impl* impl_;
};

// For datastores::rekey: check every audio file can be read with the current
// key, then (after the key or setting changed) rewrite each one under the
// new one, block by block, decrypting with the old key.
bool checkBeforeRekey();
bool convertAfterRekey(const std::vector<uint8_t>& oldKey, const Progress& progress);

} // namespace memos
