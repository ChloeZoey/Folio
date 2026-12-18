#include "apps/JournalStore.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>

#include "core/AppVault.hpp"
#include "core/Json.hpp"
#include "core/Storage.hpp"
#include "core/PrivateStore.hpp"
#include "core/SecureMem.hpp"

namespace journal {

namespace {
const char* const kFile = "journal.json";
std::vector<JournalEntry> g_entries;
bool g_loaded = false;
bool g_blocked = false;   // the file exists but can't be read: never overwrite it
bool g_protected = false; // journal.vault: the Journal app's own password
bool g_locked = false;    // protected and not unlocked: nothing loaded, nothing saved

AppVault& vault() { return AppVault::get(AppVault::Journal); }

SecureString serialize(const std::vector<JournalEntry>& entries)
{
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
    if (!dumped) return "";
    SecureString text(dumped);
    json::freeText(dumped);   // zeroed, then freed
    return text;
}

void sortEntries()
{
    std::stable_sort(g_entries.begin(), g_entries.end(),
                     [](const JournalEntry& a, const JournalEntry& b) { return a.date > b.date; });
}

void load()
{
    g_loaded = true;
    g_blocked = g_locked = g_protected = false;
    SecureString text;
    if (vault().onCard()) {
        // Protected: the plain file is never read (or written).
        g_protected = true;
        if (!vault().isOpen()) { g_locked = true; return; }
        if (vault().demo()) return;
        if (!vault().read(text)) { g_blocked = true; return; }
        // A plain copy left by an interrupted change of protection: the
        // protected file is the current one.
        if (storage::exists(storage::path(kFile))) storage::removeFile(storage::path(kFile));
    } else {
        const secure::Read r = secure::read(kFile, text);
        g_blocked = r == secure::Read::Locked || r == secure::Read::Corrupt;
        if (r != secure::Read::Ok) return;
    }
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    text.wipe();
    secmem::zero(&err, sizeof err);   // an error message can quote the text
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
        json_t* t = json_object_get(v, "text");
        if (json_is_string(t)) e.text.assign(json_string_value(t), json_string_length(t));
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
    all();
    if (g_blocked || g_locked) return;
    if (g_protected) {   // sealed with the Journal password on the storage worker
        const SecureString text = serialize(g_entries);
        if (!text.empty()) vault().write(text);
        return;
    }
    // Copied now, written out on the storage worker (see secure::writeLater).
    secure::writeLater(kFile, [entries = all()](std::string& text) {
        text = serialize(entries);
        return !text.empty();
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

bool isProtected()
{
    all();
    return g_protected;
}

bool locked()
{
    all();
    return g_locked;
}

void unload()
{
    for (JournalEntry& e : g_entries) e.text.wipe();
    std::vector<JournalEntry>().swap(g_entries);   // freed: zeroed by operator delete
    g_loaded = false;
}

SecureString toText() { return serialize(all()); }

bool writePlainFile(const std::string& text)
{
    if (!secure::write(kFile, text)) return false;
    storage::flush();
    SecureString back;
    return secure::read(kFile, back) == secure::Read::Ok && back == text;
}

} // namespace journal
