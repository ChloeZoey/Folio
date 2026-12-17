// Host stand-ins for the 3DS-only parts the data stores lean on: SD storage
// (plain synchronous files under BENCH_ROOT), settings, and the voice memo
// store (its audio code needs the console). For tools/bench.sh only.

#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "apps/MemoStore.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

namespace {
std::string root()
{
    const char* r = getenv("BENCH_ROOT");
    return r ? r : "/tmp/folio-bench";
}
} // namespace

Settings& settings()
{
    static Settings s;
    return s;
}
void Settings::load() {}
bool Settings::save() const { return true; }

bool benchDefer = false;
namespace {
std::vector<std::pair<std::string, storage::Producer>> g_pending;
}
void benchRunPending()
{
    for (auto& job : g_pending) {
        std::vector<unsigned char> bytes;
        if (job.second(bytes)) storage::writeBytesAtomic(job.first, bytes.data(), bytes.size());
    }
    g_pending.clear();
}
void benchRunPendingDrop() { g_pending.clear(); }

namespace storage {

std::string path(const std::string& name) { return root() + "/" + name; }
bool init() { makeDir(root()); makeDir(path("notes")); makeDir(path("scribbles")); return true; }
void shutdown() {}
void flush() {}
bool flushFor(int) { return true; }
void trace(const char*) {}
void AsyncRead::wait() const {}

bool readBytes(const std::string& p, std::vector<unsigned char>& out)
{
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize((size_t)size);
    const size_t got = size ? fread(out.data(), 1, (size_t)size, f) : 0;
    fclose(f);
    return got == (size_t)size;
}

bool readText(const std::string& p, std::string& out)
{
    std::vector<unsigned char> b;
    if (!readBytes(p, b)) return false;
    out.assign(b.begin(), b.end());
    return true;
}

std::shared_ptr<AsyncRead> readAsync(const std::string& p)
{
    auto r = std::make_shared<AsyncRead>();
    r->ok_ = readBytes(p, r->data_);
    r->ready_ = true;
    return r;
}

// Like the real worker, the write keeps its own copy of the data.
bool writeBytesAtomic(const std::string& p, const void* data, size_t size)
{
    const std::vector<unsigned char> copy((const unsigned char*)data, (const unsigned char*)data + size);
    const std::string tmp = p + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool ok = fwrite(copy.data(), 1, copy.size(), f) == copy.size();
    fclose(f);
    return ok && rename(tmp.c_str(), p.c_str()) == 0;
}

bool writeTextAtomic(const std::string& p, const std::string& data) { return writeBytesAtomic(p, data.data(), data.size()); }

// The real one runs `make` on the worker thread. Here it runs straight away,
// or (benchDefer) when benchRunPending() is called, so the main thread's
// share of a save and the worker's can be timed apart.
bool writeLater(const std::string& p, Producer make)
{
    if (benchDefer) {
        g_pending.push_back({p, std::move(make)});
        return true;
    }
    std::vector<unsigned char> bytes;
    return make(bytes) && writeBytesAtomic(p, bytes.data(), bytes.size());
}
void setReadOnly(bool) {}

bool exists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

bool removeFile(const std::string& p) { return ::remove(p.c_str()) == 0; }
bool makeDir(const std::string& p) { return exists(p) || mkdir(p.c_str(), 0777) == 0; }

std::vector<std::string> listDir(const std::string& p)
{
    std::vector<std::string> names;
    DIR* d = opendir(p.c_str());
    if (!d) return names;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
    }
    closedir(d);
    return names;
}

} // namespace storage

// Voice memos: only the list matters here (the audio needs the console).
namespace memos {
namespace {
std::vector<Memo> g_memos;
}
std::vector<Memo>& all() { return g_memos; }
void save() {}
bool blocked() { return false; }
bool checkBeforeRekey() { return true; }
bool convertAfterRekey(const std::vector<uint8_t>&, const Progress&) { return true; }
} // namespace memos
