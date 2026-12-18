#pragma once
// Compressed voice memos: Opus speech in an Ogg file (no 3DS dependencies,
// so the host unit tests can check it; needs libopus only).
//
// The microphone's 10.9 kHz samples are resampled by exactly 11/10 to Opus's
// 12 kHz rate (Upsampler), encoded as 20 ms SILK frames at kBitrate, and
// packed into Ogg pages of up to a second each (Encoder). The file is a
// standard Ogg Opus stream (RFC 7845) that phones and PCs play as .opus,
// with one extra comment, FOLIO_SAMPLES=<n>: the exact length in 12 kHz
// samples, so a player can size its buffer before decoding.
//
// Decoder reads only what Encoder writes (mono, mapping family 0, one
// logical stream, no packets split across pages, 20 ms packets) and checks
// every page's CRC, sequence number and granule position, so a truncated or
// damaged file is refused (a negative read()) instead of played as noise.
// It can seek to any sample: pages before the target are skipped without
// decoding, and decoding restarts 80 ms early so the output has settled.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct OpusEncoder;
struct OpusDecoder;

namespace memocodec {

constexpr uint32_t kRate = 12000;           // Opus's rate for the memo (11/10 of the mic's)
constexpr float kRateHz = 12000.0f;
constexpr int kFrame = 240;                 // 20 ms at 12 kHz
constexpr int kBitrate = 16000;             // VBR target, bits per second
constexpr int kComplexity = 1;              // 0..10: encoder effort (1: ~2x faster than 5, same size)
constexpr int kPacketsPerPage = 50;         // one second per Ogg page
constexpr int kPreroll = 960;               // 80 ms decoded before a seek target (RFC 7845)
constexpr uint32_t kMaxSamples = 600u * 12000u + 12000u;   // a little over 10 minutes
const char kTag[] = "FOLIO_SAMPLES=";

// The number of 12 kHz samples `micSamples` become (ceil(n * 11 / 10)).
uint32_t resampledLength(uint32_t micSamples);

// Streaming 10.9 kHz -> 12 kHz (x11/10) polyphase resampler: a Kaiser-
// windowed sinc cut at 5.2 kHz, 24 taps per phase. Output sample k is the
// input at time k * 10 / 11 (no delay), so n inputs give exactly
// resampledLength(n) outputs once finish() is called.
class Upsampler {
public:
    Upsampler();
    void push(const int16_t* in, size_t n, std::vector<int16_t>& out);
    void finish(std::vector<int16_t>& out);   // pads the end with silence
    static constexpr int kTaps = 24;
    static constexpr int kUp = 11, kDown = 10;

private:
    void emit(std::vector<int16_t>& out, bool final);
    std::vector<float> coef_;   // kUp phases x kTaps
    std::vector<float> buf_;    // input not yet fully used, starting at sample base_
    uint64_t base_ = 0;         // input index of buf_[0]
    uint64_t in_ = 0;           // inputs pushed
    uint64_t out_ = 0;          // outputs made
};

// Writes Ogg pages through `sink` (false from the sink stops everything).
using Sink = std::function<bool(const uint8_t* data, size_t len)>;

class Encoder {
public:
    Encoder() = default;
    ~Encoder();
    Encoder(const Encoder&) = delete;
    Encoder& operator=(const Encoder&) = delete;

    // `micSamples`: how many mic-rate samples will be pushed (it goes in
    // the header comment). False: out of memory or the sink failed.
    bool begin(uint32_t micSamples, uint32_t serial, Sink sink, int complexity = kComplexity);
    bool push(const int16_t* mic, size_t n);
    bool finish();                     // the last page (end of stream)
    uint64_t bytes() const { return bytes_; }
    uint32_t samples() const { return total_; }   // 12 kHz samples in the stream

private:
    bool encodeFrames();
    bool page(bool last);
    bool writePage(const std::vector<uint8_t>& body, const std::vector<uint8_t>& lacing, uint64_t granule,
                   uint8_t flags);

    OpusEncoder* enc_ = nullptr;
    Sink sink_;
    Upsampler up_;
    std::vector<int16_t> pcm_;         // resampled, not yet encoded
    std::vector<uint8_t> body_, lacing_;
    int packets_ = 0;                  // in the page being built
    uint64_t packetsTotal_ = 0;
    uint32_t serial_ = 0, seq_ = 0;
    uint32_t total_ = 0, preskip_ = 0; // 12 kHz samples
    uint64_t encoded_ = 0;             // 12 kHz samples given to the encoder (incl. padding)
    uint64_t bytes_ = 0;
    bool ok_ = false;
};

// Where Decoder gets its bytes: read() returns how many (0 at the end, < 0
// on error); rewind() starts over from the first byte.
class Source {
public:
    virtual ~Source() = default;
    virtual long read(uint8_t* buf, size_t max) = 0;
    virtual bool rewind() = 0;
};

class Decoder {
public:
    Decoder() = default;
    ~Decoder();
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    // Reads the two header pages. False: not a memo this can play.
    bool open(Source* src);
    uint32_t length() const { return length_; }   // 12 kHz samples (FOLIO_SAMPLES)
    uint32_t position() const { return pos_; }    // the next sample read() gives
    // Up to `max` samples: > 0 how many, 0 the clean end, < 0 damaged.
    int read(int16_t* out, int max);
    // The next read() starts exactly at `sample` (<= length()). False: damaged.
    bool seek(uint32_t sample);
    bool failed() const { return failed_; }

private:
    struct Page {
        uint8_t flags = 0;
        uint64_t granule = 0;
        std::vector<uint8_t> body;
        std::vector<uint16_t> sizes;   // packet sizes
    };
    bool fill(size_t need);            // at least `need` bytes in in_ (false: the source ended)
    int nextPage(Page& p);             // 1 a page, 0 the source ended, -1 damaged
    bool readHeaders();
    bool loadPage();                   // the next audio page into page_ (checked, not decoded)
    bool fail() { failed_ = true; return false; }

    Source* src_ = nullptr;
    OpusDecoder* dec_ = nullptr;
    std::vector<uint8_t> in_;          // bytes read but not parsed, from inPos_
    size_t inPos_ = 0;
    bool srcEnd_ = false;
    uint32_t serial_ = 0, seq_ = 0;
    uint32_t preskip_ = 0;             // 12 kHz samples
    uint32_t length_ = 0;
    Page page_;
    size_t packet_ = 0, packetOff_ = 0;// next packet in page_
    uint64_t pageStart_ = 0;           // 12 kHz sample (stream time, incl. pre-skip) where page_ starts
    uint64_t decodedTo_ = 0;           // stream time of the next decoded sample
    bool sawEos_ = false;
    std::vector<int16_t> frame_;       // the decoded frame being handed out
    size_t frameOff_ = 0;
    uint32_t pos_ = 0;                 // output sample of the next read()
    uint64_t discardTo_ = 0;           // stream time before which output is dropped
    bool failed_ = false;
};

// For tests and tools: a whole buffer as a Source.
class MemorySource : public Source {
public:
    explicit MemorySource(const std::string& data) : data_(data) {}
    long read(uint8_t* buf, size_t max) override;
    bool rewind() override { pos_ = 0; return true; }

private:
    const std::string& data_;
    size_t pos_ = 0;
};

// The Ogg page CRC (polynomial 0x04c11db7, not reflected).
uint32_t oggCrc(const uint8_t* p, size_t n, uint32_t crc = 0);

} // namespace memocodec
