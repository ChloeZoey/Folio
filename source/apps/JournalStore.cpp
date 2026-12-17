#include "apps/JournalStore.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>

#include "core/Json.hpp"
#include "core/PrivateStore.hpp"

namespace journal {

namespace {
const char* const kFile = "journal.json";
std::vector<JournalEntry> g_entries;
bool g_loaded = false;
bool g_blocked = false;   // the file exists but can't be read: never overwrite it

void sortEntries()
{
    std::stable_sort(g_entries.begin(), g_entries.end(),
                     [](const JournalEntry& a, const JournalEntry& b) { return a.date > b.date; });
}

void load()
{
    g_loaded = true;
    std::string text;
    const secure::Read r = secure::read(kFile, text);
    g_blocked = r == secure::Read::Locked || r == secure::Read::Corrupt;
    if (r != secure::Read::Ok) return;
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    if (!root || !json_is_array(root.get())) {
        g_blocked = true;
        return;
    }
    std::set<int> seen;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        JournalEntry e;
        e.date = (int)json::integer(v, "date");
        e.mood = std::clamp((int)json::integer(v, "mood"), 0, kMoods);
        e.text = json::str(v, "text");
        e.modified = json::integer(v, "modified");
        if (e.date <= 0) continue;
        if (!seen.insert(e.date).second) continue;   // one per day
        g_entries.push_back(std::move(e));
    }
    sortEntries();
}
} // namespace

std::vector<JournalEntry>& all()
{
    if (!g_loaded) load();
    return g_entries;
}

void save()
{
    if (g_blocked) return;
    // Copied now, written out on the storage worker (see secure::writeLater).
    secure::writeLater(kFile, [entries = all()](std::string& text) {
        json::Ref root(json_array());
        for (const JournalEntry& e : entries) {
            json_t* o = json_object();
            json::set(o, "date", e.date);
            json::set(o, "mood", e.mood);
            json::set(o, "text", e.text);
            json::set(o, "modified", e.modified);
            json_array_append_new(root.get(), o);
        }
        char* dumped = json_dumps(root.get(), JSON_INDENT(1) | JSON_PRESERVE_ORDER);
        if (!dumped) return false;
        text = dumped;
        free(dumped);
        return true;
    });
}

JournalEntry* find(int date)
{
    for (JournalEntry& e : all())
        if (e.date == date) return &e;
    return nullptr;
}

JournalEntry& entryFor(int date)
{
    if (JournalEntry* e = find(date)) return *e;
    JournalEntry e;
    e.date = date;
    auto& v = all();
    auto at = std::find_if(v.begin(), v.end(), [date](const JournalEntry& x) { return x.date < date; });
    return *v.insert(at, e);
}

void remove(int date)
{
    auto& v = all();
    v.erase(std::remove_if(v.begin(), v.end(), [date](const JournalEntry& e) { return e.date == date; }), v.end());
}

std::vector<int> dates()
{
    std::vector<int> out;
    for (const JournalEntry& e : all()) out.push_back(e.date);
    return out;
}

bool blocked()
{
    all();
    return g_blocked;
}

} // namespace journal
