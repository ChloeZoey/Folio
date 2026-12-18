#include "apps/MemoStore.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

#include "apps/MemoFormat.hpp"
#include "core/Clock.hpp"
#include "core/Crypto.hpp"
#include "core/Date.hpp"
#include "core/Json.hpp"
#include "core/PrivateStore.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

using namespace memofmt;

// ================================================================= MemoClip
void MemoClip::clear()
{
    for (int16_t* c : chunks_) free(c);
    chunks_.clear();
    chunks_.shrink_to_fit();
    samples_ = 0;
    peak_ = 0;
}

void MemoClip::swap(MemoClip& o)
{
    chunks_.swap(o.chunks_);
    std::swap(samples_, o.samples_);
    std::swap(peak_, o.peak_);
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

long long Memo::durationMs() const { return (long long)(samples * 1000.0 / kRateHz); }

// ================================================================== files
namespace {

bool fileExists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

// An interrupted save that got as far as removing the old file: the temp
// file is complete, so finish the job (as core/Storage does).
void recover(const std::string& p)
{
    const std::string tmp = p + ".tmp";
    if (!fileExists(p) && fileExists(tmp)) rename(tmp.c_str(), p.c_str());
}

// Streams a memo file block by block, plain or encrypted.
class Reader {
public:
    ~Reader() { if (f_) fclose(f_); }

    memos::Load open(const std::string& path, const std::vector<uint8_t>& key)
    {
        recover(path);
        f_ = fopen(path.c_str(), "rb");
        if (!f_) return memos::Load::Missing;
        fseek(f_, 0, SEEK_END);
        size_ = ftell(f_);
        fseek(f_, 0, SEEK_SET);
        uint8_t head[256];
        const size_t got = fread(head, 1, sizeof head, f_);
        if (got >= 8 && memcmp(head, kEncMagic, 4) == 0) {
            encrypted_ = true;
            if (key.size() != 32) return memos::Load::Locked;
            key_ = &key;
            fseek(f_, 8, SEEK_SET);
            return memos::Load::Ok;
        }
        uint32_t offset = 0, bytes = 0, rate = 0;
        if (!parseWav(head, got, offset, bytes, rate)) return memos::Load::Corrupt;
        if (size_ < (long)offset) return memos::Load::Corrupt;
        left_ = std::min<uint32_t>(bytes, (uint32_t)(size_ - offset)) / 2;
        fseek(f_, offset, SEEK_SET);
        return memos::Load::Ok;
    }

    bool encrypted() const { return encrypted_; }
    long size() const { return size_; }
    long pos() const { return f_ ? ftell(f_) : 0; }
    // Samples in the file if known up front (plain files), else an estimate.
    uint32_t expectedSamples() const { return encrypted_ ? (uint32_t)(size_ / 2) : left_; }

    // Next block of samples into `pcm` (as raw bytes). Returns false at the
    // end (check failed() to tell a clean end from damage).
    bool next(std::string& pcm)
    {
        pcm.clear();
        if (failed_ || !f_) return false;
        if (!encrypted_) {
            const uint32_t n = std::min(left_, kChunkSamples);
            if (n == 0) return false;
            pcm.resize(n * 2);
            if (fread(&pcm[0], 1, n * 2, f_) != n * 2) { failed_ = true; return false; }
            left_ -= n;
            return true;
        }
        uint8_t lenBytes[4];
        if (fread(lenBytes, 1, 4, f_) != 4) {
            failed_ = !sawLast_;   // ended before the block marked last
            return false;
        }
        if (sawLast_) { failed_ = true; return false; }   // data after the last block
        const uint32_t len = getU32(lenBytes);
        if (len < 28 + kBlockHeader || len > 28 + kBlockHeader + kChunkSamples * 2) { failed_ = true; return false; }
        sealed_.resize(len);
        if (fread(sealed_.data(), 1, len, f_) != len) { failed_ = true; return false; }
        std::string plain;
        if (!crypto::open(*key_, sealed_.data(), len, plain) || plain.size() < kBlockHeader ||
            (plain.size() - kBlockHeader) % 2 != 0 || getU32((const uint8_t*)plain.data()) != index_) {
            failed_ = true;
            return false;
        }
        sawLast_ = (getU32((const uint8_t*)plain.data() + 4) & 1) != 0;
        index_++;
        pcm.assign(plain, kBlockHeader, std::string::npos);
        return true;
    }

    bool failed() const { return failed_; }

private:
    FILE* f_ = nullptr;
    long size_ = 0;
    bool encrypted_ = false;
    const std::vector<uint8_t>* key_ = nullptr;
    uint32_t left_ = 0;   // plain: samples still to read
    uint32_t index_ = 0;
    bool sawLast_ = false;
    bool failed_ = false;
    std::vector<uint8_t> sealed_;
};

// Writes a memo file to "<path>.tmp"; commit() puts it in place.
class Writer {
public:
    ~Writer()
    {
        if (f_) {
            fclose(f_);
            ::remove(tmp_.c_str());
        }
    }

    bool open(const std::string& path, bool encrypt)
    {
        storage::makeDir(storage::path("memos"));
        path_ = path;
        tmp_ = path + ".tmp";
        encrypt_ = encrypt;
        if (encrypt && !crypto::hasDataKey()) return false;
        f_ = fopen(tmp_.c_str(), "wb");
        if (!f_) return false;
        if (encrypt) {
            uint8_t head[8];
            memcpy(head, kEncMagic, 4);
            putU32(head + 4, kRate);
            ok_ = fwrite(head, 1, 8, f_) == 8;
        } else {
            const std::string h = wavHeader(0);   // sizes patched in commit()
            ok_ = fwrite(h.data(), 1, h.size(), f_) == h.size();
        }
        return ok_;
    }

    bool put(const void* pcm, size_t bytes, bool last)
    {
        if (!ok_) return false;
        if (!encrypt_) {
            ok_ = bytes == 0 || fwrite(pcm, 1, bytes, f_) == bytes;
            samples_ += (uint32_t)(bytes / 2);
            return ok_;
        }
        std::string plain(kBlockHeader + bytes, '\0');
        putU32((uint8_t*)&plain[0], index_++);
        putU32((uint8_t*)&plain[4], last ? 1 : 0);
        if (bytes) memcpy(&plain[kBlockHeader], pcm, bytes);
        const std::vector<uint8_t> sealed = crypto::seal(crypto::dataKey(), plain);
        if (sealed.empty()) return ok_ = false;
        uint8_t len[4];
        putU32(len, (uint32_t)sealed.size());
        ok_ = fwrite(len, 1, 4, f_) == 4 && fwrite(sealed.data(), 1, sealed.size(), f_) == sealed.size();
        return ok_;
    }

    bool commit()
    {
        if (encrypt_ && index_ == 0) put(nullptr, 0, true);   // an empty memo still ends with a last block
        if (!ok_ || !f_) return false;
        if (!encrypt_) {
            const std::string h = wavHeader(samples_);
            ok_ = fseek(f_, 0, SEEK_SET) == 0 && fwrite(h.data(), 1, h.size(), f_) == h.size();
        }
        ok_ = (fflush(f_) == 0) && ok_;
        ok_ = (fclose(f_) == 0) && ok_;
        f_ = nullptr;
        if (!ok_) { ::remove(tmp_.c_str()); return false; }
        ::remove(path_.c_str());   // the SD driver won't rename over a file
        return rename(tmp_.c_str(), path_.c_str()) == 0;
    }

private:
    FILE* f_ = nullptr;
    std::string path_, tmp_;
    bool encrypt_ = false;
    bool ok_ = false;
    uint32_t index_ = 0;
    uint32_t samples_ = 0;
};

const std::vector<uint8_t>& currentKey()
{
    static const std::vector<uint8_t> kNone;
    return crypto::hasDataKey() ? crypto::dataKey() : kNone;
}

// ------------------------------------------------------------------ index
std::vector<Memo> g_memos;
bool g_loaded = false;
bool g_blocked = false;

void sortMemos()
{
    std::stable_sort(g_memos.begin(), g_memos.end(), [](const Memo& a, const Memo& b) {
        return a.created != b.created ? a.created > b.created : a.id > b.id;
    });
}

void load()
{
    g_loaded = true;
    std::string text;
    const secure::Read r = secure::read("memos.json", text);
    g_blocked = r == secure::Read::Locked || r == secure::Read::Corrupt;
    if (r != secure::Read::Ok) return;
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    if (!root || !json_is_array(root.get())) {
        g_blocked = true;
        return;
    }
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        Memo m;
        m.id = (int)json::integer(v, "id");
        m.name = json::str(v, "name");
        m.created = json::integer(v, "created");
        m.samples = (uint32_t)json::integer(v, "samples");
        m.wave = fromHex(json::str(v, "wave"));
        if (m.id > 0) g_memos.push_back(m);
    }
    sortMemos();
}

} // namespace

namespace memos {

std::vector<Memo>& all()
{
    if (!g_loaded) load();
    return g_memos;
}

bool blocked()
{
    all();
    return g_blocked;
}

void save()
{
    if (blocked()) return;
    sortMemos();
    json::Ref root(json_array());
    for (const Memo& m : g_memos) {
        json_t* o = json_object();
        json::set(o, "id", m.id);
        json::set(o, "name", m.name);
        json::set(o, "created", m.created);
        json::set(o, "samples", (long long)m.samples);
        json::set(o, "wave", toHex(m.wave));
        json_array_append_new(root.get(), o);
    }
    char* text = json_dumps(root.get(), JSON_INDENT(1) | JSON_PRESERVE_ORDER);
    if (!text) return;
    secure::write("memos.json", text);
    free(text);
}

int newId()
{
    int id = 1;
    for (const Memo& m : all()) id = std::max(id, m.id + 1);
    // Never reuse the name of a file still on the card (e.g. left by a list
    // that couldn't be saved).
    while (fileExists(storage::path(audioFile(id)))) id++;
    return id;
}

Memo* find(int id)
{
    for (Memo& m : all()) if (m.id == id) return &m;
    return nullptr;
}

void remove(int id)
{
    auto& v = all();
    v.erase(std::remove_if(v.begin(), v.end(), [id](const Memo& m) { return m.id == id; }), v.end());
    save();
    const std::string p = storage::path(audioFile(id));
    ::remove(p.c_str());
    ::remove((p + ".tmp").c_str());
}

std::string defaultName(long long ms)
{
    const LocalTime t = rtc::fromMs(ms);
    char hm[16], buf[48];
    rtc::formatTime(hm, sizeof hm, t, settings().use24h);
    snprintf(buf, sizeof buf, "%s, %s", date::monthDay(t.month + 1, t.day).c_str(), hm);
    return buf;
}

std::string audioFile(int id) { return "memos/" + std::to_string(id) + ".wav"; }

bool writeAudio(int id, const MemoClip& clip, const Progress& progress)
{
    Writer w;
    if (!w.open(storage::path(audioFile(id)), settings().encryptData)) return false;
    const size_t n = clip.blocks();
    for (size_t i = 0; i < n; i++) {
        if (!w.put(clip.block(i), clip.blockSamples(i) * 2, i + 1 == n)) return false;
        progress.step((int)i + 1, (int)n);
    }
    return w.commit();
}

Load readAudio(int id, MemoClip& out, const Progress& progress)
{
    out.clear();
    Reader r;
    const Load l = r.open(storage::path(audioFile(id)), currentKey());
    if (l != Load::Ok) return l;
    out.reserve(std::min(r.expectedSamples(), kMaxSamples + kChunkSamples));
    std::string pcm;
    while (r.next(pcm)) {
        const int16_t* s = (const int16_t*)pcm.data();
        const uint32_t n = (uint32_t)(pcm.size() / 2);
        int peak = 0;
        for (uint32_t i = 0; i < n; i++) peak = std::max(peak, abs((int)s[i]));
        out.notePeak(peak);
        if (!out.append(s, n)) { out.clear(); return Load::NoMemory; }
        if (r.size() > 0) progress.set((float)r.pos() / (float)r.size());
    }
    if (r.failed()) { out.clear(); return Load::Corrupt; }
    return Load::Ok;
}

struct AudioStream::Impl {
    Reader r;
};

AudioStream::AudioStream() : impl_(new Impl) {}
AudioStream::~AudioStream() { delete impl_; }
Load AudioStream::open(int id) { return impl_->r.open(storage::path(audioFile(id)), currentKey()); }
bool AudioStream::next(std::string& pcm) { return impl_->r.next(pcm); }
bool AudioStream::failed() const { return impl_->r.failed(); }
uint32_t AudioStream::knownSamples() const { return impl_->r.encrypted() ? 0 : impl_->r.expectedSamples(); }

bool checkBeforeRekey()
{
    if (blocked()) return false;
    for (const Memo& m : all()) {
        Reader r;
        const Load l = r.open(storage::path(audioFile(m.id)), currentKey());
        if (l == Load::Missing) continue;
        if (l != Load::Ok) return false;
        std::string pcm;
        // The first block proves the key; a later damaged block is caught
        // (and that file left alone) while converting.
        if (!r.next(pcm) && r.failed()) return false;
    }
    return true;
}

bool convertAfterRekey(const std::vector<uint8_t>& oldKey, const Progress& progress)
{
    bool ok = true;
    const int n = (int)all().size();
    for (int i = 0; i < n; i++) {
        const std::string path = storage::path(audioFile(g_memos[i].id));
        Reader r;
        if (r.open(path, oldKey) != Load::Ok) {
            progress.step(i + 1, n);
            continue;   // missing (or checked before: can't happen)
        }
        Writer w;
        if (!w.open(path, settings().encryptData)) { ok = false; continue; }
        const Progress file = progress.part((float)i / n, (float)(i + 1) / n);
        std::string cur, next;
        bool have = r.next(cur);
        bool good = true;
        while (have && good) {
            const bool more = r.next(next);
            good = w.put(cur.data(), cur.size(), !more);
            cur.swap(next);
            have = more;
            if (r.size() > 0) file.set((float)r.pos() / (float)r.size());
        }
        if (r.failed() || !good) { ok = false; continue; }   // Writer's destructor drops the temp file
        if (!w.commit()) ok = false;
        progress.step(i + 1, n);
    }
    return ok;
}

} // namespace memos
