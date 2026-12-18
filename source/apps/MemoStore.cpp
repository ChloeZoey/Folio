#include "apps/MemoStore.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

#include "apps/MemoCodec.hpp"
#include "apps/MemoFiles.hpp"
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

long long Memo::durationMs() const { return (long long)(samples * 1000.0 / kRateHz); }

int Memo::peakEstimate() const
{
    // peakByte is sqrt(peak / 32768) * 255: undo it (rounding up a little).
    int b = 0;
    for (uint8_t v : wave) b = std::max(b, (int)v);
    if (b == 0) return 0;
    const float f = std::min(1.0f, (b + 0.5f) / 255.0f);
    return (int)(f * f * 32768.0f);
}

// ================================================================== files
namespace memos {

namespace {
bool fileExists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}
long long fileSize(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 ? (long long)st.st_size : -1;
}
constexpr size_t kSealOverhead = 28;   // IV + tag (core/Crypto)
} // namespace

// An interrupted save that got as far as removing the old file: the temp
// file is complete, so finish the job (as core/Storage does).
void recoverFile(const std::string& p)
{
    const std::string tmp = p + ".tmp";
    if (!fileExists(p) && fileExists(tmp)) rename(tmp.c_str(), p.c_str());
}

const std::vector<uint8_t>& currentKey()
{
    static const std::vector<uint8_t> kNone;
    return crypto::hasDataKey() ? crypto::dataKey() : kNone;
}

// ------------------------------------------------------------------ Reader
void Reader::close()
{
    if (f_) fclose(f_);
    f_ = nullptr;
}

Load Reader::open(const std::string& path, const std::vector<uint8_t>& key)
{
    close();
    path_ = path;
    key_ = &key;
    left_ = 0;
    index_ = 0;
    sawLast_ = failed_ = encrypted_ = false;
    kind_ = Kind::Pcm;
    recoverFile(path);
    f_ = fopen(path.c_str(), "rb");
    if (!f_) return Load::Missing;
    fseek(f_, 0, SEEK_END);
    size_ = ftell(f_);
    fseek(f_, 0, SEEK_SET);
    uint8_t head[256];
    const size_t got = fread(head, 1, sizeof head, f_);
    if (got >= 8 && memcmp(head, kEncMagic, 4) == 0) {
        encrypted_ = true;
        kind_ = getU32(head + 4) == kOggKind ? Kind::Ogg : Kind::Pcm;
        if (key.size() != 32) return Load::Locked;
        start_ = 8;
        fseek(f_, start_, SEEK_SET);
        return Load::Ok;
    }
    if (got >= 4 && memcmp(head, "OggS", 4) == 0) {
        kind_ = Kind::Ogg;
        start_ = 0;
        fseek(f_, 0, SEEK_SET);
        return Load::Ok;
    }
    uint32_t offset = 0, bytes = 0, rate = 0;
    if (!parseWav(head, got, offset, bytes, rate)) return Load::Corrupt;
    if (size_ < (long)offset) return Load::Corrupt;
    start_ = offset;
    left_ = std::min<uint32_t>(bytes, (uint32_t)(size_ - offset)) / 2;
    fseek(f_, offset, SEEK_SET);
    return Load::Ok;
}

bool Reader::reopen()
{
    const std::string path = path_;
    return open(path, *key_) == Load::Ok;
}

long long Reader::payloadBytes()
{
    if (!f_) return -1;
    if (!encrypted_) return kind_ == Kind::Ogg ? size_ : (long long)left_ * 2;
    const long here = ftell(f_);
    long long total = 0;
    long at = start_;
    bool ok = true;
    while (at < size_) {
        uint8_t len[4];
        if (fseek(f_, at, SEEK_SET) != 0 || fread(len, 1, 4, f_) != 4) { ok = false; break; }
        const uint32_t n = getU32(len);
        if (n < kSealOverhead + kBlockHeader || n > kSealOverhead + kBlockHeader + kChunkSamples * 2) { ok = false; break; }
        total += n - kSealOverhead - kBlockHeader;
        at += 4 + (long)n;
    }
    fseek(f_, here, SEEK_SET);
    return ok && at == size_ ? total : -1;
}

bool Reader::next(std::string& out)
{
    out.clear();
    if (failed_ || !f_) return false;
    if (!encrypted_) {
        if (kind_ == Kind::Ogg) {
            out.resize(16384);
            const size_t n = fread(&out[0], 1, out.size(), f_);
            out.resize(n);
            if (n == 0 && ferror(f_)) failed_ = true;
            return n > 0;
        }
        const uint32_t n = std::min(left_, kChunkSamples);
        if (n == 0) return false;
        out.resize(n * 2);
        if (fread(&out[0], 1, n * 2, f_) != n * 2) { failed_ = true; return false; }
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
    if (len < kSealOverhead + kBlockHeader || len > kSealOverhead + kBlockHeader + kChunkSamples * 2) {
        failed_ = true;
        return false;
    }
    sealed_.resize(len);
    if (fread(sealed_.data(), 1, len, f_) != len) { failed_ = true; return false; }
    std::string plain;
    if (!crypto::open(*key_, sealed_.data(), len, plain) || plain.size() < kBlockHeader ||
        (kind_ == Kind::Pcm && (plain.size() - kBlockHeader) % 2 != 0) || getU32((const uint8_t*)plain.data()) != index_) {
        failed_ = true;
        return false;
    }
    sawLast_ = (getU32((const uint8_t*)plain.data() + 4) & 1) != 0;
    index_++;
    out.assign(plain, kBlockHeader, std::string::npos);
    // An empty block is only allowed as the (last) block of an empty memo.
    if (out.empty() && !(sawLast_ && index_ == 1)) { failed_ = true; return false; }
    return !out.empty();
}

long ReaderSource::read(uint8_t* buf, size_t max)
{
    if (off_ >= block_.size()) {
        off_ = 0;
        if (!r_.next(block_)) return r_.failed() ? -1 : 0;
    }
    const size_t n = std::min(max, block_.size() - off_);
    memcpy(buf, block_.data() + off_, n);
    off_ += n;
    return (long)n;
}

bool ReaderSource::rewind()
{
    block_.clear();
    off_ = 0;
    return r_.reopen() && r_.kind() == Kind::Ogg;
}

// ------------------------------------------------------------------ Writer
Writer::~Writer()
{
    if (f_) {
        fclose(f_);
        ::remove(tmp_.c_str());
    }
}

bool Writer::open(const std::string& path, bool encrypt, Kind kind, const std::vector<uint8_t>& key, const char* suffix)
{
    storage::makeDir(storage::path("memos"));
    path_ = path;
    tmp_ = path + suffix;
    encrypt_ = encrypt;
    kind_ = kind;
    key_ = &key;
    if (encrypt && key.size() != 32) return false;
    f_ = fopen(tmp_.c_str(), "wb");
    if (!f_) return false;
    if (encrypt) {
        uint8_t head[8];
        memcpy(head, kEncMagic, 4);
        putU32(head + 4, kind == Kind::Ogg ? kOggKind : kRate);
        ok_ = fwrite(head, 1, 8, f_) == 8;
    } else if (kind == Kind::Pcm) {
        const std::string h = wavHeader(0);   // sizes patched in commit()
        ok_ = fwrite(h.data(), 1, h.size(), f_) == h.size();
    } else {
        ok_ = true;
    }
    return ok_;
}

bool Writer::put(const void* data, size_t bytes, bool last)
{
    if (!ok_) return false;
    if (!encrypt_) {
        ok_ = bytes == 0 || fwrite(data, 1, bytes, f_) == bytes;
        samples_ += (uint32_t)(bytes / 2);
        return ok_;
    }
    std::string plain(kBlockHeader + bytes, '\0');
    putU32((uint8_t*)&plain[0], index_++);
    putU32((uint8_t*)&plain[4], last ? 1 : 0);
    if (bytes) memcpy(&plain[kBlockHeader], data, bytes);
    const std::vector<uint8_t> sealed = crypto::seal(*key_, plain);
    if (sealed.empty()) return ok_ = false;
    uint8_t len[4];
    putU32(len, (uint32_t)sealed.size());
    ok_ = fwrite(len, 1, 4, f_) == 4 && fwrite(sealed.data(), 1, sealed.size(), f_) == sealed.size();
    return ok_;
}

bool Writer::commit(bool renameIt)
{
    if (encrypt_ && index_ == 0) put(nullptr, 0, true);   // an empty memo still ends with a last block
    if (!ok_ || !f_) return false;
    if (!encrypt_ && kind_ == Kind::Pcm) {
        const std::string h = wavHeader(samples_);
        ok_ = fseek(f_, 0, SEEK_SET) == 0 && fwrite(h.data(), 1, h.size(), f_) == h.size();
    }
    ok_ = (fflush(f_) == 0) && ok_;
    ok_ = (fclose(f_) == 0) && ok_;
    f_ = nullptr;
    if (!ok_) { ::remove(tmp_.c_str()); return false; }
    if (!renameIt) return true;
    ::remove(path_.c_str());   // the SD driver won't rename over a file
    return rename(tmp_.c_str(), path_.c_str()) == 0;
}

// ------------------------------------------------------------------ index
namespace {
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
        m.pack = json::boolean(v, "pack");
        if (m.id > 0) g_memos.push_back(m);
    }
    sortMemos();
}
} // namespace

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
        if (m.pack) json::set(o, "pack", true);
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
    while (fileExists(storage::path(pcmFile(id))) || fileExists(storage::path(opusFile(id)))) id++;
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
    forgetCompression(id);   // lets go of the files first
    for (const std::string& f : {pcmFile(id), opusFile(id)}) {
        const std::string p = storage::path(f);
        ::remove(p.c_str());
        ::remove((p + ".tmp").c_str());
        ::remove((p + ".part").c_str());
    }
}

std::string defaultName(long long ms)
{
    const LocalTime t = rtc::fromMs(ms);
    char hm[16], buf[48];
    rtc::formatTime(hm, sizeof hm, t, settings().use24h);
    snprintf(buf, sizeof buf, "%s, %s", date::monthDay(t.month + 1, t.day).c_str(), hm);
    return buf;
}

std::string pcmFile(int id) { return "memos/" + std::to_string(id) + ".wav"; }
std::string opusFile(int id) { return "memos/" + std::to_string(id) + ".opus"; }

std::string audioFile(int id)
{
    const std::string opus = opusFile(id);
    const std::string p = storage::path(opus);
    recoverFile(p);
    return fileExists(p) ? opus : pcmFile(id);
}

AudioInfo audioInfo(int id)
{
    AudioInfo info;
    const std::string p = storage::path(audioFile(id));
    info.bytes = fileSize(p);
    if (info.bytes < 0) { info.bytes = 0; return info; }
    info.format = p.size() > 5 && p.compare(p.size() - 5, 5, ".opus") == 0 ? Format::Opus : Format::Pcm;
    return info;
}

bool writeAudio(int id, const MemoClip& clip, const Progress& progress)
{
    Writer w;
    if (!w.open(storage::path(pcmFile(id)), settings().encryptData, Kind::Pcm, currentKey())) return false;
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
    if (r.kind() != Kind::Pcm) return Load::Corrupt;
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

// ------------------------------------------------------------- streams
struct AudioStream::Impl {
    CompressHold hold;   // the .wav stays while it's being read
    Reader r;
    ReaderSource src{r};
    memocodec::Decoder dec;
    bool ogg = false;
    bool failed = false;
};

AudioStream::AudioStream() : impl_(new Impl) {}
AudioStream::~AudioStream() { delete impl_; }

Load AudioStream::open(int id)
{
    const Load l = impl_->r.open(storage::path(audioFile(id)), currentKey());
    if (l != Load::Ok) return l;
    impl_->ogg = impl_->r.kind() == Kind::Ogg;
    if (impl_->ogg && !impl_->dec.open(&impl_->src)) return Load::Corrupt;
    return Load::Ok;
}

bool AudioStream::next(std::string& pcm)
{
    if (!impl_->ogg) return impl_->r.next(pcm);
    pcm.resize(8192);
    const int n = impl_->dec.read((int16_t*)&pcm[0], 4096);
    if (n < 0) impl_->failed = true;
    pcm.resize(n > 0 ? (size_t)n * 2 : 0);
    return n > 0;
}

bool AudioStream::failed() const { return impl_->ogg ? impl_->failed : impl_->r.failed(); }
uint32_t AudioStream::rate() const { return impl_->ogg ? memocodec::kRate : kRate; }

uint32_t AudioStream::knownSamples() const
{
    if (impl_->ogg) return impl_->dec.length();
    return impl_->r.encrypted() ? 0 : impl_->r.expectedSamples();
}

struct OpusStream::Impl {
    Reader r;
    long long bytes = -1;
};

OpusStream::OpusStream() : impl_(new Impl) {}
OpusStream::~OpusStream() { delete impl_; }

Load OpusStream::open(int id)
{
    const std::string p = storage::path(opusFile(id));
    recoverFile(p);
    if (!fileExists(p)) return Load::Missing;
    const Load l = impl_->r.open(p, currentKey());
    if (l != Load::Ok) return l;
    if (impl_->r.kind() != Kind::Ogg) return Load::Corrupt;
    impl_->bytes = impl_->r.payloadBytes();
    if (impl_->bytes < 0) return Load::Corrupt;
    return Load::Ok;
}

long long OpusStream::bytes() const { return impl_->bytes; }
bool OpusStream::next(std::string& data) { return impl_->r.next(data); }
bool OpusStream::failed() const { return impl_->r.failed(); }

// --------------------------------------------------------------- re-keying
bool checkBeforeRekey()
{
    if (blocked()) return false;
    stopCompressing();   // it would write with the old key
    for (const Memo& m : all()) {
        Reader r;
        const Load l = r.open(storage::path(audioFile(m.id)), currentKey());
        if (l == Load::Missing) continue;
        if (l != Load::Ok) return false;
        std::string block;
        // The first block proves the key; a later damaged block is caught
        // (and that file left alone) while converting.
        if (!r.next(block) && r.failed()) return false;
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
        if (!w.open(path, settings().encryptData, r.kind(), currentKey())) { ok = false; continue; }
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
    compressPending();
    return ok;
}

} // namespace memos
