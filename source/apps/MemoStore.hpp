#pragma once
// Voice memos: the list (memos.json, a private store like notes.json) and the
// audio files (memos/<id>.wav or memos/<id>.opus, see MemoFormat.hpp).
//
// Audio is far too big for the background SD writer's copy-everything queue,
// so it is streamed to and from the card block by block (encrypting or
// decrypting each block) on whatever thread calls it: run it with
// App::runBusy. Files are written to "<file>.tmp" and renamed, like every
// other Folio save.

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/Busy.hpp"

// Samples in malloc'd blocks of memofmt::kChunkSamples: a 10-minute memo
// (13 MB) needs no single huge allocation, and running out of memory is
// reported instead of aborting.
//
// A compressed memo is decoded while it plays (memos::Loader): allocate()
// makes every block up front, the loader fills them in any order and marks
// each one ready, and the player only plays ready blocks, telling the loader
// where it wants to be next (want()).
class MemoClip {
public:
    MemoClip();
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
    float rate() const { return rate_; }          // samples per second
    void setRate(float hz) { rate_ = hz; }
    int peak() const { return peak_; }            // largest |sample|
    void notePeak(int p) { if (p > peak_) peak_ = p; }
    size_t blocks() const { return chunks_.size(); }
    const int16_t* block(size_t i) const { return chunks_[i]; }
    uint32_t blockSamples(size_t i) const;

    // ---- filled while it plays
    bool allocate(uint32_t samples, float rate);  // every block, none ready (false: out of memory)
    int16_t* blockData(size_t i) { return chunks_[i]; }
    void markReady(size_t i);
    bool ready(size_t i) const;
    bool allReady() const;
    // How many samples from `from` (up to `max`) are ready to play.
    uint32_t readyFrom(uint32_t from, uint32_t max) const;
    void want(uint32_t sample) const { want_.store(sample); }
    uint32_t wanted() const { return want_.load(); }
    // The block to fill next: the first not ready at or after the wanted
    // sample, else the first not ready at all. -1: every block is ready.
    long nextToFill() const;

private:
    std::vector<int16_t*> chunks_;
    uint32_t samples_ = 0;
    float rate_;
    int peak_ = 0;
    std::unique_ptr<std::atomic<uint8_t>[]> ready_;   // null: every block is ready
    mutable std::atomic<uint32_t> want_{0};
};

struct Memo {
    int id = 0;
    std::string name;
    long long created = 0;          // console-clock ms
    uint32_t samples = 0;
    std::vector<uint8_t> wave;      // memofmt::kOverviewBars waveform bars
    bool pack = false;              // compress the audio (new recordings; "Compress old memos")

    long long durationMs() const;   // (samples are always counted at the mic's rate)
    int peakEstimate() const;       // from the waveform, for the playback gain
};

namespace memos {

std::vector<Memo>& all();           // newest first
void save();
bool blocked();                     // memos.json exists but can't be read (locked or damaged)
int newId();
Memo* find(int id);
void remove(int id);                // from the list and the card
std::string defaultName(long long ms);   // "Dec 16, 9:41 PM"

// The audio file in use: "memos/<id>.opus" once compressed, else "memos/<id>.wav".
std::string audioFile(int id);
std::string pcmFile(int id);        // "memos/<id>.wav"
std::string opusFile(int id);       // "memos/<id>.opus"
enum class Format { Missing, Pcm, Opus };
struct AudioInfo {
    Format format = Format::Missing;
    long long bytes = 0;            // on the card (encrypted files a little bigger)
};
AudioInfo audioInfo(int id);
enum class Load { Ok, Missing, Locked, Corrupt, NoMemory };
// Writes the PCM .wav, encrypted when data encryption is on (refuses
// without the key).
bool writeAudio(int id, const MemoClip& clip, const Progress& progress = Progress());
// Reads a PCM memo whole. A compressed one is Load::Corrupt here: use Loader.
Load readAudio(int id, MemoClip& out, const Progress& progress = Progress());

// Decodes a compressed memo into `clip` on a thread below the UI's, the
// part the player wants first (MemoClip::want), then the rest. The clip must
// outlive the Loader.
class Loader {
public:
    Loader();
    ~Loader();                      // stops and waits for the thread
    Loader(const Loader&) = delete;
    Loader& operator=(const Loader&) = delete;
    Load start(int id, MemoClip& clip);
    bool failed() const;            // the file turned out damaged
    float progress() const;         // share of the memo decoded

private:
    struct Impl;
    Impl* impl_;
};

// A memo's audio a block at a time, decrypted (and decoded) as it goes: for
// sending it somewhere (the Wi-Fi Transfer download) without holding all of
// it. Call it from one thread only. While one is open the memo isn't
// swapped for its compressed file (see CompressHold).
class AudioStream {
public:
    AudioStream();
    ~AudioStream();
    AudioStream(const AudioStream&) = delete;
    AudioStream& operator=(const AudioStream&) = delete;
    Load open(int id);
    bool next(std::string& pcm);   // raw 16-bit samples; false at the end (failed(): damaged)
    bool failed() const;
    uint32_t rate() const;         // memofmt::kRate (PCM) or memocodec::kRate (compressed)
    // Plain PCM: from the header; compressed: from the file; encrypted PCM:
    // 0 (see Memo::samples).
    uint32_t knownSamples() const;

private:
    struct Impl;
    Impl* impl_;
};

// A compressed memo's .opus file as it is (decrypted when encrypted), for
// downloading.
class OpusStream {
public:
    OpusStream();
    ~OpusStream();
    OpusStream(const OpusStream&) = delete;
    OpusStream& operator=(const OpusStream&) = delete;
    Load open(int id);             // Missing if the memo isn't compressed
    long long bytes() const;       // the .opus file's size (-1: unknown)
    bool next(std::string& data);  // false at the end (failed(): damaged)
    bool failed() const;

private:
    struct Impl;
    Impl* impl_;
};

// ---- compressing in the background (apps/MemoCompress.cpp)
// A worker thread at the lowest priority turns each memo flagged `pack`
// that is still a .wav into a .opus: it writes "<id>.opus.part", decodes it
// all again to check it, renames it to "<id>.opus" and only then removes the
// .wav. Closing Folio part-way leaves the .wav (the .part is dropped and the
// memo compressed again next time).
void compressPending();             // queue them (main thread; Voice and after recording)
void stopCompressing();             // cancel and wait (re-encrypting, restoring, exit)
struct CompressState {
    int id = -1;                    // the memo being compressed, or -1
    float progress = 0;             // of that memo
    int queued = 0;                 // memos waiting after it
    int done = 0;                   // compressed since Folio started
};
CompressState compressState();
// Memos compressed (and bytes saved, and failures) since the last call.
void takeCompressReport(int& done, long long& saved, int& failed);
// While one exists no memo's .wav is swapped for its .opus (a backup or a
// download in progress lists and reads files).
class CompressHold {
public:
    CompressHold();
    ~CompressHold();
    CompressHold(const CompressHold&) = delete;
    CompressHold& operator=(const CompressHold&) = delete;
};
// For memos::remove: cancels a compression of `id` in progress and waits
// for it to let go of the files.
void forgetCompression(int id);

// For datastores::rekey: check every audio file can be read with the current
// key, then (after the key or setting changed) rewrite each one under the
// new one, block by block, decrypting with the old key.
bool checkBeforeRekey();
bool convertAfterRekey(const std::vector<uint8_t>& oldKey, const Progress& progress);

} // namespace memos
