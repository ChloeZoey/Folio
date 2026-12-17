#include "hw/HandwritingStore.hpp"

#include <cstdio>
#include <memory>
#include <string>

#include "core/Json.hpp"
#include "core/PrivateStore.hpp"
#include "hw/Handwriting.hpp"

namespace hwstore {

namespace {
const char* const kFile = "handwriting.json";
std::unique_ptr<hw::Recognizer> g_rec;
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
} // namespace

hw::Recognizer& recognizer()
{
    if (g_rec) return *g_rec;
    g_rec = std::make_unique<hw::Recognizer>();
    g_rec->lexicon().setDictionary(readFile("romfs:/words.txt"));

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
    char* text = json_dumps(root.get(), JSON_INDENT(1) | JSON_PRESERVE_ORDER);
    if (!text) return;
    if (secure::write(kFile, text)) g_dirty = false;
    free(text);
}

} // namespace hwstore
