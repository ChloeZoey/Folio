#include "core/Storage.hpp"

#include "core/DebugOpen.hpp"

#include <3ds.h>
#include <cstdio>
#include <deque>
#include <memory>
#include <dirent.h>
#include <sys/stat.h>

namespace {
const char* const kRoot = "sdmc:/3ds/Folio";
// Debug builds with "/fresh" (screenshots for the README): an empty, never
// created folder, and nothing written, so whatever is on the SD card is left
// alone and the demo data is all there is.
const char* const kFreshRoot = "sdmc:/3ds/Folio-fresh-demo";
const char* g_root = kRoot;
// Where data lived while the app was called PocketOS.
const char* const kOldRoot = "sdmc:/3ds/PocketOS";

// If a save was interrupted after the old file was removed but before the
// temp file was renamed, the temp file is complete: finish the job.
void recover(const std::string& p)
{
    std::string tmp = p + ".tmp";
    struct stat st;
    if (stat(p.c_str(), &st) != 0 && stat(tmp.c_str(), &st) == 0) rename(tmp.c_str(), p.c_str());
}

bool fileExists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

bool writeNow(const std::string& p, const void* data, size_t size)
{
    std::string tmp = p + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = (fflush(f) == 0) && ok;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { ::remove(tmp.c_str()); return false; }

    // The 3DS SD driver won't rename over an existing file, so remove first.
    ::remove(p.c_str());
    return rename(tmp.c_str(), p.c_str()) == 0;
}

// ------------------------------------------------------------ background worker
struct Job {
    bool remove;
    std::string path;
    std::vector<unsigned char> data;
    std::shared_ptr<storage::AsyncRead> read = nullptr;   // set: a background read, not a write
    storage::Producer make = nullptr;                     // set: `data` is made by this first
};

bool g_readOnly = false;

// Runs a job's producer (on the worker, or right away without one).
void writeMade(Job& job)
{
    std::vector<unsigned char> bytes;
    if (job.make(bytes)) writeNow(job.path, bytes.data(), bytes.size());
}

bool readNow(const std::string& p, std::vector<unsigned char>& out);

std::deque<Job> g_jobs;       // front is the one being written while g_busy
bool g_busy = false;
LightLock g_lock;
LightEvent g_wake, g_idle;
Thread g_thread = nullptr;
volatile bool g_quit = false;

void worker(void*)
{
    while (true) {
        LightEvent_Wait(&g_wake);
        while (true) {
            LightLock_Lock(&g_lock);
            if (g_jobs.empty()) {
                g_busy = false;
                LightEvent_Signal(&g_idle);
                LightLock_Unlock(&g_lock);
                break;
            }
            g_busy = true;
            Job& job = g_jobs.front();   // stays valid: others are only appended or edited behind it
            LightLock_Unlock(&g_lock);

            if (job.read) {
                job.read->ok_ = readNow(job.path, job.read->data_);
                __atomic_store_n(&job.read->ready_, true, __ATOMIC_RELEASE);
            } else if (job.remove) ::remove(job.path.c_str());
            else if (job.make) writeMade(job);
            else writeNow(job.path, job.data.data(), job.data.size());

            LightLock_Lock(&g_lock);
            g_jobs.pop_front();
            LightLock_Unlock(&g_lock);
        }
        if (g_quit) return;
    }
}

// The newest pending write/removal for a path, or null. Call with g_lock held.
Job* pendingFor(const std::string& p)
{
    for (auto it = g_jobs.rbegin(); it != g_jobs.rend(); ++it)
        if (it->path == p && !it->read) return &*it;
    return nullptr;
}

void enqueue(Job&& job)
{
    if (g_readOnly) return;
    if (!g_thread) {   // no worker (init failed): do it now
        if (job.remove) ::remove(job.path.c_str());
        else if (job.make) writeMade(job);
        else writeNow(job.path, job.data.data(), job.data.size());
        return;
    }
    LightLock_Lock(&g_lock);
    // Saving the same file again before the last save started: just update it.
    Job* last = pendingFor(job.path);
    const bool inFlight = g_busy && !g_jobs.empty() && last == &g_jobs.front();
    if (last && !last->remove && !job.remove && !inFlight) {
        last->data = std::move(job.data);
        last->make = std::move(job.make);
    }
    else g_jobs.push_back(std::move(job));
    LightEvent_Clear(&g_idle);
    LightLock_Unlock(&g_lock);
    LightEvent_Signal(&g_wake);
}
bool readNow(const std::string& p, std::vector<unsigned char>& out)
{
    recover(p);
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) { fclose(f); return false; }
    out.resize((size_t)size);
    size_t got = size ? fread(out.data(), 1, (size_t)size, f) : 0;
    fclose(f);
    return got == (size_t)size;
}
// The app was renamed from PocketOS to Folio: move everything from the old
// folder into the new one (same card, so each move is a quick rename). The
// old .3dsx stays behind, and anything the new folder already has is left
// alone, so running this again changes nothing.
void migrateOldRoot()
{
    DIR* d = opendir(kOldRoot);
    if (!d) return;
    std::vector<std::string> names;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n == "." || n == ".." || (n.size() > 5 && n.compare(n.size() - 5, 5, ".3dsx") == 0)) continue;
        names.push_back(n);
    }
    closedir(d);
    for (const std::string& n : names) {
        const std::string from = std::string(kOldRoot) + "/" + n, to = std::string(kRoot) + "/" + n;
        struct stat st;
        if (stat(to.c_str(), &st) != 0) rename(from.c_str(), to.c_str());
    }
}
} // namespace

namespace storage {

bool init()
{
    if (debugFlag("/fresh")) {
        g_root = kFreshRoot;
        g_readOnly = true;
    }
    bool ok = true;
    if (!g_readOnly) {
        makeDir("sdmc:/3ds");
        ok = makeDir(kRoot);
        migrateOldRoot();
        makeDir(path("notes"));
        makeDir(path("scribbles"));
    }

    LightLock_Init(&g_lock);
    LightEvent_Init(&g_wake, RESET_ONESHOT);
    LightEvent_Init(&g_idle, RESET_STICKY);
    LightEvent_Signal(&g_idle);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    // Lower priority than the UI, same core: it runs while the UI waits for
    // the next frame, and SD access mostly waits on the card anyway.
    g_thread = threadCreate(worker, nullptr, 32 * 1024, prio + 1, -2, false);
    return ok;
}

void AsyncRead::wait() const
{
    while (!ready()) svcSleepThread(1000000);   // 1 ms; the worker has lower priority
}

void flush()
{
    if (!g_thread) return;
    LightEvent_Wait(&g_idle);
}

bool flushFor(int ms)
{
    if (!g_thread) return true;
    return LightEvent_WaitTimeout(&g_idle, (s64)ms * 1000000LL) == 0;
}

void trace(const char* event)
{
    if (g_readOnly) return;
    const std::string p = path("trace.txt");
    struct stat st;
    // Keep it small: start over past 16 KB.
    FILE* f = fopen(p.c_str(), (stat(p.c_str(), &st) == 0 && st.st_size > 16 * 1024) ? "w" : "a");
    if (!f) return;
    fprintf(f, "%llu %s\n", (unsigned long long)osGetTime(), event);
    fclose(f);
}

void shutdown()
{
    if (!g_thread) return;
    flush();
    g_quit = true;
    LightEvent_Signal(&g_wake);
    threadJoin(g_thread, U64_MAX);
    threadFree(g_thread);
    g_thread = nullptr;
}

std::string path(const std::string& name)
{
    return std::string(g_root) + "/" + name;
}

bool exists(const std::string& p)
{
    if (g_thread) {
        LightLock_Lock(&g_lock);
        const Job* j = pendingFor(p);
        const int state = j ? (j->remove ? 0 : 1) : -1;
        LightLock_Unlock(&g_lock);
        if (state >= 0) return state == 1;
    }
    return fileExists(p);
}

bool removeFile(const std::string& p)
{
    if (!exists(p)) return false;
    enqueue(Job{true, p, {}});
    return true;
}

bool makeDir(const std::string& p)
{
    if (fileExists(p)) return true;
    if (g_readOnly) return false;
    return mkdir(p.c_str(), 0777) == 0;
}

std::vector<std::string> listDir(const std::string& p)
{
    flush();
    std::vector<std::string> names;
    DIR* dir = opendir(p.c_str());
    if (!dir) return names;
    while (struct dirent* e = readdir(dir)) {
        std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
    }
    closedir(dir);
    return names;
}

bool readBytes(const std::string& p, std::vector<unsigned char>& out)
{
    if (g_thread) {   // a pending change is the truth
        LightLock_Lock(&g_lock);
        const Job* j = pendingFor(p);
        const bool found = j != nullptr, removed = j && j->remove, made = j && j->make;
        if (j && !removed && !made) out = j->data;
        LightLock_Unlock(&g_lock);
        if (made) flush();   // not made yet: wait until it is on the card
        else if (found) return !removed;
    }
    return readNow(p, out);
}

std::shared_ptr<AsyncRead> readAsync(const std::string& p)
{
    auto r = std::make_shared<AsyncRead>();
    if (g_thread) {
        LightLock_Lock(&g_lock);
        const Job* j = pendingFor(p);
        if (j && !j->make) {   // the newest data is still in memory: no need to touch the card
            r->ok_ = !j->remove;
            if (!j->remove) r->data_ = j->data;
            r->ready_ = true;
            LightLock_Unlock(&g_lock);
            return r;
        }
        Job job{false, p, {}};
        job.read = r;
        g_jobs.push_back(std::move(job));
        LightEvent_Clear(&g_idle);
        LightLock_Unlock(&g_lock);
        LightEvent_Signal(&g_wake);
        return r;
    }
    r->ok_ = readNow(p, r->data_);   // no worker: read now
    r->ready_ = true;
    return r;
}

bool readText(const std::string& p, std::string& out)
{
    std::vector<unsigned char> bytes;
    if (!readBytes(p, bytes)) return false;
    out.assign(bytes.begin(), bytes.end());
    return true;
}

bool writeBytesAtomic(const std::string& p, const void* data, size_t size)
{
    const unsigned char* b = (const unsigned char*)data;
    enqueue(Job{false, p, std::vector<unsigned char>(b, b + size)});
    return true;
}

bool writeLater(const std::string& p, Producer make)
{
    if (!make) return false;
    Job job{false, p, {}};
    job.make = std::move(make);
    enqueue(std::move(job));
    return true;
}

void setReadOnly(bool on) { g_readOnly = on; }

bool writeTextAtomic(const std::string& p, const std::string& data)
{
    return writeBytesAtomic(p, data.data(), data.size());
}

} // namespace storage
