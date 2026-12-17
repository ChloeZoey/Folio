#include "hw/HandwritingStore.hpp"

#include <3ds.h>
#include <cstdio>
#include <memory>
#include <string>

#include "core/Busy.hpp"
#include "core/Json.hpp"
#include "core/PrivateStore.hpp"
#include "hw/Handwriting.hpp"

namespace hwstore {

namespace {
const char* const kFile = "handwriting.json";
std::unique_ptr<hw::Recognizer> g_rec;
hw::Recognizer* g_base = nullptr;   // built by the preload thread
Thread g_loader = nullptr;
bool g_dirty = false;
bool g_blocked = false;   // the file exists but couldn't be read: never overwrite it

std::string readFile(const char* path)
{
    std::string data;
    FILE* f = fopen(path, "rb");
    if (!f) return data;
    char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) data.append(buf, n);
    fclose(f);
    return data;
}
hw::Recognizer* build()
{
    auto* r = new hw::Recognizer();
    r->lexicon().setDictionary(readFile("romfs:/words.txt"));
    return r;
}

void loaderMain(void*) { g_base = build(); }

void load()
{
    finishPreload();
    g_rec.reset(g_base ? g_base : build());
    g_base = nullptr;

    std::string text;
    const secure::Read r = secure::read(kFile, text);
    g_blocked = r == secure::Read::Locked || r == secure::Read::Corrupt;
    if (r == secure::Read::Ok) {
        json_error_t err;
        json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
        if (root && json_is_object(root.get())) {
            g_rec->lexicon().load(json::str(root.get(), "words"));
            g_rec->loadSamples(json::str(root.get(), "samples"));
        } else {
            g_blocked = true;
        }
    }
}
} // namespace

void preload()
{
    if (g_loader || g_rec) return;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    g_loader = threadCreate(loaderMain, nullptr, 64 * 1024, prio + 2, -2, false);
}

void finishPreload()
{
    if (!g_loader) return;
    threadJoin(g_loader, U64_MAX);
    threadFree(g_loader);
    g_loader = nullptr;
}

hw::Recognizer& recognizer()
{
    // If the preload hasn't finished (or never ran), the first text box
    // waits for it behind the busy popup.
    if (!g_rec) busy::run("Loading the dictionary", [](const Progress&) { load(); });
    return *g_rec;
}

void markDirty() { g_dirty = true; }

void save()
{
    if (!g_rec || !g_dirty || g_blocked) return;
    json::Ref root(json_object());
    json::set(root.get(), "version", 1);
    json::set(root.get(), "words", g_rec->lexicon().save());
    json::set(root.get(), "samples", g_rec->saveSamples());
    char* text = json_dumps(root.get(), JSON_COMPACT);   // large: no indenting, it's only for us
    if (!text) return;
    if (secure::write(kFile, text)) g_dirty = false;
    free(text);
}

} // namespace hwstore
