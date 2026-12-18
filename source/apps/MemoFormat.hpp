#pragma once
// Voice memo file layout and waveform helpers (no 3DS dependencies, so the
// host unit tests can check them).
//
// A memo is recorded as mono 16-bit PCM at the microphone's 10.9 kHz rate
// and saved as sdmc:/3ds/Folio/memos/<id>.wav; in the background it is then
// compressed to <id>.opus (see MemoCodec.hpp and MemoStore.hpp), and the
// .wav removed once the .opus is written and checked:
//  - Plain .wav: a standard 44-byte-header WAV file (plays on a PC as is).
//  - Plain .opus: a standard Ogg Opus file (12 kHz speech, ~16 kbps).
//  - Encrypted (data encryption on): "PKV1", a u32 LE (the sample rate for
//    PCM, kOggKind for Ogg Opus), then blocks of [u32 LE length][AES-256-GCM
//    sealed bytes]. Each sealed block holds an 8-byte header (u32 block
//    index, u32 flags: bit 0 = last block) followed by up to kChunkSamples
//    samples (or up to 8 KB of the Ogg file), so blocks can't be reordered,
//    dropped or cut off unnoticed. Compressing happens before encrypting.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace memofmt {

constexpr uint32_t kRate = 10910;                // nominal rate, written to WAV headers
constexpr float kRateHz = 10909.499f;            // the mic's actual rate (MICU_SAMPLE_RATE_10910)
constexpr uint32_t kChunkSamples = 16384;        // RAM chunk and encrypted block size
constexpr uint32_t kMaxSeconds = 600;            // recording limit
constexpr uint32_t kMaxSamples = (uint32_t)(kMaxSeconds * kRateHz);
constexpr uint32_t kPeakBucket = 512;            // samples per live waveform bar (~47 ms)
constexpr size_t kOverviewBars = 180;            // bars kept in the index per memo
constexpr size_t kWavHeader = 44;
constexpr size_t kBlockHeader = 8;
const char kEncMagic[4] = {'P', 'K', 'V', '1'};
constexpr uint32_t kOggKind = 0x5367674F;        // "OggS" (LE) after the magic: an encrypted .opus

// 44-byte RIFF/WAVE header for `samples` mono 16-bit samples.
std::string wavHeader(uint32_t samples, uint32_t rate = kRate);
// Finds the PCM data in a WAV header (reads the chunk list, so headers with
// extra chunks work too). `head` should hold the first few hundred bytes.
bool parseWav(const uint8_t* head, size_t len, uint32_t& dataOffset, uint32_t& dataBytes, uint32_t& rate);

void putU32(uint8_t* p, uint32_t v);
uint32_t getU32(const uint8_t* p);

// One waveform bar from a bucket's absolute peak (0..32768), on a square-root
// scale so quiet speech still shows.
uint8_t peakByte(int absPeak);
// Max-pools `src` down (or stretches it) to exactly n bars.
std::vector<uint8_t> resample(const std::vector<uint8_t>& src, size_t n);
std::string toHex(const std::vector<uint8_t>& v);
std::vector<uint8_t> fromHex(const std::string& s);

// Playback gain that brings a recording's peak up to ~90% (at most 6x).
float normalizeGain(int absPeak);

} // namespace memofmt
