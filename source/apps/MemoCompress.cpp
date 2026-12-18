// Voice memos on worker threads: decoding a compressed memo while it plays
// (memos::Loader) and compressing recordings in the background (see
// MemoStore.hpp).
//
// Both are below the UI's priority on the app's core, so they only use time
// the UI leaves over while it waits for the next frame; the compressor is at
// the lowest priority of all, so it never delays the SD writer, Transfer or
// the playback decoder either. Recording is never affected: the microphone
// is serviced by MemoAudio's thread, above the UI, and records into memory.

#include <3ds.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <sys/stat.h>

#include "apps/MemoCodec.hpp"
#include "apps/MemoFiles.hpp"
#include "apps/MemoFormat.hpp"
#include "apps/MemoStore.hpp"
#include "core/Crypto.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

namespace memos {

namespace {
struct Guard {
    explicit Guard(LightLock& l) : l_(l) { LightLock_Lock(&l_); }
    ~Guard() { LightLock_Unlock(&l_); }
    LightLock& l_;
};

int uiPriority()
{
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    return prio;
}

bool exists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}
long long sizeOf(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 ? (long long)st.st_size : 0;
}
} // namespace

// ================================================================== Loader
struct Loader::Impl {
    Reader r;
    ReaderSource src{r};
    memocodec::Decoder dec;
    MemoClip* clip = nullptr;
    Thread thread = nullptr;
    std::atomic<bool> quit{false}, failed{false};
    std::atomic<int> readyBlocks{0};
    size_t blocks = 0;
    std::vector<int16_t> buf;

    // The next block to decode: the first not ready at or after where the
    // player wants to be, else the first not ready at all. -1: all done.
    long pick() const
    {
        const size_t from = std::min(clip->wanted() / memofmt::kChunkSamples, (uint32_t)blocks);
        for (size_t i = from; i < blocks; i++) if (!clip->ready(i)) return (long)i;
        for (size_t i = 0; i < from; i++) if (!clip->ready(i)) return (long)i;
        return -1;
    }

    bool decodeBlock(size_t i)
    {
        const uint32_t start = (uint32_t)i * memofmt::kChunkSamples;
        if (dec.position() != start && !dec.seek(start)) return false;
        const uint32_t n = clip->blockSamples(i);
        int16_t* dst = clip->blockData(i);
        uint32_t got = 0;
        while (got < n) {
            const int k = dec.read(dst + got, (int)std::min<uint32_t>(n - got, 4096));
            if (k <= 0) return false;   // damaged, or shorter than it said
            got += (uint32_t)k;
            if (quit.load()) return true;
        }
        clip->markReady(i);
        readyBlocks.fetch_add(1);
        return true;
    }

    static void main(void* p)
    {
        Impl* self = (Impl*)p;
        while (!self->quit.load()) {
            const long i = self->pick();
            if (i < 0) break;
            if (!self->decodeBlock((size_t)i)) {
                if (!self->quit.load()) self->failed.store(true);
                break;
            }
            svcSleepThread(0);   // a chance for equal-priority threads (the SD writer)
        }
        self->r.close();
    }
};

Loader::Loader() : impl_(new Impl) {}

Loader::~Loader()
{
    impl_->quit.store(true);
    if (impl_->thread) {
        threadJoin(impl_->thread, U64_MAX);
        threadFree(impl_->thread);
    }
    delete impl_;
}

Load Loader::start(int id, MemoClip& clip)
{
    const Load l = impl_->r.open(storage::path(opusFile(id)), currentKey());
    if (l != Load::Ok) return l;
    if (impl_->r.kind() != Kind::Ogg || !impl_->dec.open(&impl_->src)) return Load::Corrupt;
    if (!clip.allocate(impl_->dec.length(), memocodec::kRateHz)) return Load::NoMemory;
    impl_->clip = &clip;
    impl_->blocks = clip.blocks();
    // Below the UI and the SD writer (prio + 1), above the compressor.
    impl_->thread = threadCreate(Impl::main, impl_, 128 * 1024, std::min(0x3E, uiPriority() + 2), -2, false);
    if (!impl_->thread) {
        clip.clear();
        return Load::NoMemory;
    }
    return Load::Ok;
}

bool Loader::failed() const { return impl_->failed.load(); }

float Loader::progress() const
{
    return impl_->blocks ? (float)impl_->readyBlocks.load() / (float)impl_->blocks : 1.0f;
}

// ============================================================== compressor
namespace {
LightLock g_lock;                   // everything below; and the "commit" step
bool g_lockInit = false;
std::deque<int> g_queue;
Thread g_thread = nullptr;
bool g_running = false;             // the thread hasn't finished its loop
std::atomic<bool> g_stop{false};
std::atomic<int> g_cancelId{-1};    // a memo being deleted
std::atomic<int> g_current{-1};
std::atomic<int> g_permille{0};
std::atomic<int> g_holds{0};
int g_doneTotal = 0;
int g_reportDone = 0, g_reportFailed = 0;
long long g_reportSaved = 0;

LightLock& lock()
{
    if (!g_lockInit) {
        LightLock_Init(&g_lock);
        g_lockInit = true;
    }
    return g_lock;
}

bool cancelled(int id) { return g_stop.load() || g_cancelId.load() == id; }

enum class Result { Done, Skipped, Failed, Cancelled };

// Ogg bytes into PKV1 blocks of kOggBlock (or straight to a plain file).
class OggOut {
public:
    explicit OggOut(Writer& w) : w_(w) {}
    bool add(const uint8_t* p, size_t n)
    {
        buf_.append((const char*)p, n);
        while (buf_.size() > kOggBlock) {   // keep the tail: the last block is marked
            if (!w_.put(buf_.data(), kOggBlock, false)) return false;
            buf_.erase(0, kOggBlock);
        }
        return true;
    }
    bool finish() { return w_.put(buf_.data(), buf_.size(), true); }

private:
    Writer& w_;
    std::string buf_;
};

// Decodes the whole new file again: true if it is complete and as long as it should be.
bool verify(const std::string& path, const std::vector<uint8_t>& key, uint32_t samples, int id)
{
    Reader r;
    if (r.open(path, key) != Load::Ok || r.kind() != Kind::Ogg) return false;
    ReaderSource src(r);
    memocodec::Decoder dec;
    if (!dec.open(&src) || dec.length() != samples) return false;
    std::vector<int16_t> buf(4096);
    uint32_t total = 0;
    while (true) {
        const int n = dec.read(buf.data(), 4096);
        if (n < 0) return false;
        if (n == 0) break;
        total += (uint32_t)n;
        g_permille.store(800 + (int)(200.0f * total / std::max<uint32_t>(1, samples)));
        if (cancelled(id)) return false;
    }
    return total == samples;
}

Result compressOne(int id)
{
    const std::string wav = storage::path(pcmFile(id)), opus = storage::path(opusFile(id));
    const std::string part = opus + ".part";
    ::remove(part.c_str());
    recoverFile(opus);
    if (exists(opus)) {   // done before, but the .wav wasn't removed (closed at that moment)
        Guard g(lock());
        if (g_holds.load() == 0 && exists(wav)) ::remove(wav.c_str());
        return Result::Skipped;
    }
    // A copy of the key: rekeying stops this thread before it changes.
    const std::vector<uint8_t> key = currentKey();
    const bool encrypt = settings().encryptData;
    if (encrypt && key.size() != 32) return Result::Skipped;   // locked: next time

    Reader in;
    const Load l = in.open(wav, key);
    if (l == Load::Missing || l == Load::Locked) return Result::Skipped;
    if (l != Load::Ok || in.kind() != Kind::Pcm) return Result::Failed;
    const long long pcmBytes = in.payloadBytes();
    if (pcmBytes < 0) return Result::Failed;
    const uint32_t samples = (uint32_t)(pcmBytes / 2);
    if (samples == 0 || samples > memofmt::kMaxSamples + memofmt::kChunkSamples) return Result::Skipped;

    Writer w;
    if (!w.open(opus, encrypt, Kind::Ogg, key, ".part")) return Result::Failed;
    OggOut out(w);
    memocodec::Encoder enc;
    if (!enc.begin(samples, 0x464F0000u ^ (uint32_t)id,
                   [&](const uint8_t* p, size_t n) { return out.add(p, n); }))
        return Result::Failed;
    std::string pcm;
    uint32_t done = 0;
    g_permille.store(0);
    while (in.next(pcm)) {
        if (cancelled(id)) return Result::Cancelled;   // Writer's destructor drops the .part
        if (!enc.push((const int16_t*)pcm.data(), pcm.size() / 2)) return Result::Failed;
        done += (uint32_t)(pcm.size() / 2);
        g_permille.store((int)(800.0f * done / samples));
    }
    if (in.failed() || done != samples) return Result::Failed;
    in.close();
    if (!enc.finish() || !out.finish() || !w.commit(false)) return Result::Failed;
    if (!verify(part, key, enc.samples(), id)) {
        ::remove(part.c_str());
        return cancelled(id) ? Result::Cancelled : Result::Failed;
    }

    // Swap the files, unless something is reading them (a backup, a download).
    while (true) {
        {
            Guard g(lock());
            if (cancelled(id)) {
                ::remove(part.c_str());
                return Result::Cancelled;
            }
            if (g_holds.load() == 0) {
                const long long before = sizeOf(wav), after = sizeOf(part);
                if (rename(part.c_str(), opus.c_str()) != 0) {
                    ::remove(part.c_str());
                    return Result::Failed;
                }
                ::remove(wav.c_str());   // if this fails the .opus is used anyway, and it goes next time
                g_reportSaved += before - after;
                return Result::Done;
            }
        }
        svcSleepThread(200 * 1000000LL);
    }
}

void threadMain(void*)
{
    while (true) {
        int id;
        {
            Guard g(lock());
            if (g_stop.load() || g_queue.empty()) {
                g_running = false;
                g_current.store(-1);
                return;
            }
            id = g_queue.front();
            g_queue.pop_front();
            g_current.store(id);
            g_permille.store(0);
        }
        const Result r = compressOne(id);
        Guard g(lock());
        if (r == Result::Done) {
            g_doneTotal++;
            g_reportDone++;
        } else if (r == Result::Failed) {
            g_reportFailed++;
        }
        g_current.store(-1);
        if (g_cancelId.load() == id) g_cancelId.store(-1);
    }
}

void joinFinished()
{
    if (g_thread && !g_running) {
        threadJoin(g_thread, U64_MAX);
        threadFree(g_thread);
        g_thread = nullptr;
    }
}
} // namespace

void compressPending()
{
    if (blocked()) return;
    if (settings().encryptData && !crypto::hasDataKey()) return;
    std::vector<int> ids;
    for (const Memo& m : all()) if (m.pack) ids.push_back(m.id);
    Guard g(lock());
    joinFinished();
    if (!g_thread) {
        // Nothing is being written: drop what an interrupted run left.
        for (const std::string& n : storage::listDir(storage::path("memos")))
            if (n.size() > 5 && n.compare(n.size() - 5, 5, ".part") == 0) ::remove(storage::path("memos/" + n).c_str());
    }
    for (int id : ids) {
        if (id == g_current.load() || std::find(g_queue.begin(), g_queue.end(), id) != g_queue.end()) continue;
        if (!exists(storage::path(pcmFile(id)))) continue;   // compressed already (or missing)
        g_queue.push_back(id);
    }
    if (g_queue.empty() || g_thread) return;
    g_stop.store(false);
    g_running = true;
    // The lowest priority there is: only time nothing else wants.
    g_thread = threadCreate(threadMain, nullptr, 256 * 1024, 0x3F, -2, false);
    if (!g_thread) {
        g_running = false;
        g_queue.clear();
    }
}

void stopCompressing()
{
    Thread t = nullptr;
    {
        Guard g(lock());
        g_queue.clear();
        g_stop.store(true);
        t = g_thread;
        g_thread = nullptr;
    }
    if (t) {
        threadJoin(t, U64_MAX);
        threadFree(t);
    }
    Guard g(lock());
    g_stop.store(false);
    g_running = false;
}

CompressState compressState()
{
    CompressState s;
    Guard g(lock());
    s.id = g_current.load();
    s.progress = g_permille.load() / 1000.0f;
    s.queued = (int)g_queue.size();
    s.done = g_doneTotal;
    return s;
}

void takeCompressReport(int& done, long long& saved, int& failed)
{
    Guard g(lock());
    done = g_reportDone;
    saved = g_reportSaved;
    failed = g_reportFailed;
    g_reportDone = g_reportFailed = 0;
    g_reportSaved = 0;
}

CompressHold::CompressHold()
{
    lock();
    g_holds.fetch_add(1);
}

CompressHold::~CompressHold() { g_holds.fetch_sub(1); }

void forgetCompression(int id)
{
    {
        Guard g(lock());
        g_queue.erase(std::remove(g_queue.begin(), g_queue.end(), id), g_queue.end());
        if (g_current.load() != id) return;
        g_cancelId.store(id);
    }
    // It checks between blocks; wait until it has let go (a few seconds at most).
    for (int i = 0; i < 100 && g_current.load() == id; i++) svcSleepThread(50 * 1000000LL);
}

} // namespace memos
