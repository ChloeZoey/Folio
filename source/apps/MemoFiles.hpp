#pragma once
// Voice memo files block by block (MemoStore and MemoCompress share these;
// see MemoFormat.hpp for the layouts). A file holds either PCM samples
// (memos/<id>.wav) or Ogg Opus bytes (memos/<id>.opus), plain or wrapped in
// encrypted "PKV1" blocks; Reader and Writer hand out and take the payload
// (samples, or Ogg bytes) and do the wrapping.

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "apps/MemoCodec.hpp"
#include "apps/MemoStore.hpp"

namespace memos {

enum class Kind { Pcm, Ogg };

void recoverFile(const std::string& path);   // finish a save cut off between "remove" and "rename"

class Reader {
public:
    ~Reader() { close(); }
    Load open(const std::string& path, const std::vector<uint8_t>& key);
    bool reopen();                    // back to the first block
    void close();

    Kind kind() const { return kind_; }
    bool encrypted() const { return encrypted_; }
    long size() const { return size_; }
    long pos() const { return f_ ? ftell(f_) : 0; }
    // PCM: samples in the file if known up front (plain files), else an estimate.
    uint32_t expectedSamples() const { return encrypted_ ? (uint32_t)(size_ / 2) : left_; }
    // The payload's size in bytes (encrypted: adds up the block lengths, without
    // decrypting). -1 if the file is damaged.
    long long payloadBytes();

    // The next block of payload. False at the end (failed(): damaged).
    bool next(std::string& out);
    bool failed() const { return failed_; }

private:
    FILE* f_ = nullptr;
    std::string path_;
    const std::vector<uint8_t>* key_ = nullptr;
    long size_ = 0;
    long start_ = 0;                  // where the payload (or the first block) starts
    Kind kind_ = Kind::Pcm;
    bool encrypted_ = false;
    uint32_t left_ = 0;               // plain PCM: samples still to read
    uint32_t index_ = 0;
    bool sawLast_ = false;
    bool failed_ = false;
    std::vector<uint8_t> sealed_;
};

// Writes "<path><suffix>"; commit() closes it and (by default) puts it in
// place of `path`.
class Writer {
public:
    ~Writer();
    bool open(const std::string& path, bool encrypt, Kind kind, const std::vector<uint8_t>& key,
              const char* suffix = ".tmp");
    bool put(const void* data, size_t bytes, bool last);
    bool commit(bool rename = true);
    const std::string& tempPath() const { return tmp_; }

private:
    FILE* f_ = nullptr;
    std::string path_, tmp_;
    bool encrypt_ = false;
    Kind kind_ = Kind::Pcm;
    const std::vector<uint8_t>* key_ = nullptr;
    bool ok_ = false;
    uint32_t index_ = 0;
    uint32_t samples_ = 0;
};

// A Reader's Ogg payload as a memocodec::Source.
class ReaderSource : public memocodec::Source {
public:
    explicit ReaderSource(Reader& r) : r_(r) {}
    long read(uint8_t* buf, size_t max) override;
    bool rewind() override;

private:
    Reader& r_;
    std::string block_;
    size_t off_ = 0;
};

constexpr uint32_t kOggBlock = 8192;   // Ogg bytes per encrypted block

const std::vector<uint8_t>& currentKey();   // the data key, or empty

} // namespace memos
