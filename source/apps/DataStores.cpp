#include "apps/DataStores.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

#include "apps/TrackerMath.hpp"
#include "apps/JournalStore.hpp"
#include "apps/MemoStore.hpp"
#include "core/Crypto.hpp"
#include "core/Date.hpp"
#include "core/Json.hpp"
#include "core/PrivateStore.hpp"
#include "core/Storage.hpp"

namespace {

template <typename T>
int nextId(const std::vector<T>& v)
{
    int id = 1;
    for (const T& x : v) id = std::max(id, x.id + 1);
    return id;
}

// Loads a private JSON array. Sets `blocked` when the file exists but can't be
// read (encrypted without a key, or damaged): the store then refuses to save,
// so real data is never replaced by an empty list.
json::Ref loadArray(const char* name, bool& blocked)
{
    std::string text;
    secure::Read r = secure::read(name, text);
    blocked = r == secure::Read::Locked || r == secure::Read::Corrupt;
    if (r != secure::Read::Ok) return json::Ref();
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    if (!root || !json_is_array(root.get())) {
        blocked = true;
        return json::Ref();
    }
    return root;
}

// Saves a store as a JSON array. The items are copied now and turned into
// JSON (and encrypted) on the storage worker thread: with a big store that
// takes far longer than a frame, and the screen shouldn't freeze for it.
template <typename T>
bool saveArray(const char* name, const std::vector<T>& items, bool blocked, json_t* (*toJson)(const T&))
{
    if (blocked) return false;
    return secure::writeLater(name, [items, toJson](std::string& text) {
        json::Ref root(json_array());
        for (const T& x : items) json_array_append_new(root.get(), toJson(x));
        char* dumped = json_dumps(root.get(), JSON_INDENT(1) | JSON_PRESERVE_ORDER);
        if (!dumped) return false;
        text = dumped;
        free(dumped);
        return true;
    });
}

std::string lower(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// ------------------------------------------------------------------ tasks
std::vector<Task> g_tasks;
bool g_tasksLoaded = false;
bool g_tasksBlocked = false;

void loadTasks()
{
    g_tasksLoaded = true;
    json::Ref root = loadArray("todos.json", g_tasksBlocked);
    if (!root) return;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        Task t;
        t.id = (int)json::integer(v, "id");
        t.title = json::str(v, "title");
        t.notes = json::str(v, "notes");
        t.priority = (int)json::integer(v, "priority", 3);
        t.due = (int)json::integer(v, "due");
        t.done = json::boolean(v, "done");
        t.doneOn = (int)json::integer(v, "doneOn");
        g_tasks.push_back(t);
    }
}

// --------------------------------------------------------------- contacts
std::vector<Contact> g_contacts;
bool g_contactsLoaded = false;
bool g_contactsBlocked = false;

void loadContacts()
{
    g_contactsLoaded = true;
    json::Ref root = loadArray("contacts.json", g_contactsBlocked);
    if (!root) return;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        Contact c;
        c.id = (int)json::integer(v, "id");
        c.first = json::str(v, "first");
        c.last = json::str(v, "last");
        c.company = json::str(v, "company");
        c.mobile = json::str(v, "mobile");
        c.home = json::str(v, "home");
        c.work = json::str(v, "work");
        c.email = json::str(v, "email");
        c.address = json::str(v, "address");
        c.birthday = (int)json::integer(v, "birthday");
        c.notes = json::str(v, "notes");
        g_contacts.push_back(c);
    }
    contacts::sort();
}

// ------------------------------------------------------------------ notes
std::vector<Note> g_notes;
bool g_notesLoaded = false;
bool g_notesBlocked = false;

void loadNotes()
{
    g_notesLoaded = true;
    json::Ref root = loadArray("notes.json", g_notesBlocked);
    if (!root) return;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        Note n;
        n.id = (int)json::integer(v, "id");
        n.body = json::str(v, "body");
        n.category = (int)json::integer(v, "category");
        n.pinned = json::boolean(v, "pinned");
        n.modified = json::integer(v, "modified");
        n.scribble = json::boolean(v, "scribble");
        g_notes.push_back(n);
    }
    notes::sort();
}

} // namespace

// ================================================================== todos
namespace todos {

std::vector<Task>& all()
{
    if (!g_tasksLoaded) loadTasks();
    return g_tasks;
}

namespace {
json_t* toJson(const Task& t)
{
    json_t* o = json_object();
    json::set(o, "id", t.id);
    json::set(o, "title", t.title);
    json::set(o, "notes", t.notes);
    json::set(o, "priority", t.priority);
    json::set(o, "due", t.due);
    json::set(o, "done", t.done);
    json::set(o, "doneOn", t.doneOn);
    return o;
}
} // namespace

void save()
{
    saveArray("todos.json", all(), g_tasksBlocked, toJson);
}

int newId() { return nextId(all()); }

Task* find(int id)
{
    for (Task& t : all()) if (t.id == id) return &t;
    return nullptr;
}

Group groupOf(const Task& t)
{
    if (t.done) return Done;
    if (!t.due) return Someday;
    return t.due <= date::today() ? Today : Upcoming;
}

std::vector<int> inGroup(Group g)
{
    std::vector<int> out;
    auto& v = all();
    for (int i = 0; i < (int)v.size(); i++) if (groupOf(v[i]) == g) out.push_back(i);
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
        const Task& x = v[a];
        const Task& y = v[b];
        if (g == Done) return x.doneOn > y.doneOn;
        if (x.due != y.due && g != Someday) return x.due < y.due;
        return x.priority < y.priority;
    });
    return out;
}

} // namespace todos

// =============================================================== contacts
std::string Contact::displayName() const
{
    std::string n = first;
    if (!last.empty()) n += (n.empty() ? "" : " ") + last;
    if (n.empty()) n = company;
    if (n.empty()) n = "No name";
    return n;
}

std::string Contact::sortKey() const
{
    std::string k = last.empty() ? (first.empty() ? company : first) : last + " " + first;
    return lower(k);
}

namespace contacts {

std::vector<Contact>& all()
{
    if (!g_contactsLoaded) loadContacts();
    return g_contacts;
}

void sort()
{
    // Keys made once (not twice per comparison), then the contacts moved
    // into that order: same result as sorting by sortKey() directly.
    std::vector<std::pair<std::string, int>> keys;
    keys.reserve(g_contacts.size());
    for (int i = 0; i < (int)g_contacts.size(); i++) keys.emplace_back(g_contacts[i].sortKey(), i);
    std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    bool inOrder = true;
    for (int i = 0; i < (int)keys.size() && inOrder; i++) inOrder = keys[i].second == i;
    if (inOrder) return;
    std::vector<Contact> sorted;
    sorted.reserve(g_contacts.size());
    for (const auto& k : keys) sorted.push_back(std::move(g_contacts[k.second]));
    g_contacts.swap(sorted);
}

namespace {
json_t* toJson(const Contact& c)
{
    json_t* o = json_object();
    json::set(o, "id", c.id);
    json::set(o, "first", c.first);
    json::set(o, "last", c.last);
    json::set(o, "company", c.company);
    json::set(o, "mobile", c.mobile);
    json::set(o, "home", c.home);
    json::set(o, "work", c.work);
    json::set(o, "email", c.email);
    json::set(o, "address", c.address);
    json::set(o, "birthday", c.birthday);
    json::set(o, "notes", c.notes);
    return o;
}
} // namespace

void save()
{
    sort();
    saveArray("contacts.json", all(), g_contactsBlocked, toJson);
}

int newId() { return nextId(all()); }

Contact* find(int id)
{
    for (Contact& c : all()) if (c.id == id) return &c;
    return nullptr;
}

std::string vcfPath() { return storage::path("contacts.vcf"); }

namespace {
// vCard text escaping: backslash, comma, semicolon, newline.
std::string vEscape(const std::string& s)
{
    std::string o;
    for (char c : s) {
        if (c == '\\' || c == ',' || c == ';') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else o += c;
    }
    return o;
}

std::string vUnescape(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            o += (n == 'n' || n == 'N') ? '\n' : n;
        } else {
            o += s[i];
        }
    }
    return o;
}

// Splits on unescaped ';'.
std::vector<std::string> vSplit(const std::string& s)
{
    std::vector<std::string> parts(1);
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) { parts.back() += s[i]; parts.back() += s[++i]; }
        else if (s[i] == ';') parts.emplace_back();
        else parts.back() += s[i];
    }
    for (auto& p : parts) p = vUnescape(p);
    return parts;
}
} // namespace

std::string vcfText(const Progress& progress)
{
    std::string out;
    int done = 0;
    for (const Contact& c : all()) {
        progress.step(done++, (int)all().size());
        out += "BEGIN:VCARD\r\nVERSION:3.0\r\n";
        out += "N:" + vEscape(c.last) + ";" + vEscape(c.first) + ";;;\r\n";
        out += "FN:" + vEscape(c.displayName()) + "\r\n";
        if (!c.company.empty()) out += "ORG:" + vEscape(c.company) + "\r\n";
        if (!c.mobile.empty()) out += "TEL;TYPE=CELL:" + vEscape(c.mobile) + "\r\n";
        if (!c.home.empty()) out += "TEL;TYPE=HOME:" + vEscape(c.home) + "\r\n";
        if (!c.work.empty()) out += "TEL;TYPE=WORK:" + vEscape(c.work) + "\r\n";
        if (!c.email.empty()) out += "EMAIL:" + vEscape(c.email) + "\r\n";
        if (!c.address.empty()) out += "ADR;TYPE=HOME:;;" + vEscape(c.address) + ";;;;\r\n";
        if (c.birthday) {
            date::Ymd b = date::unpack(c.birthday);
            char buf[24];
            if (b.y) snprintf(buf, sizeof buf, "%04d-%02d-%02d", b.y, b.m, b.d);
            else snprintf(buf, sizeof buf, "--%02d-%02d", b.m, b.d);
            out += std::string("BDAY:") + buf + "\r\n";
        }
        if (!c.notes.empty()) out += "NOTE:" + vEscape(c.notes) + "\r\n";
        out += "END:VCARD\r\n";
    }
    return out;
}

bool exportVcf(int* count, const Progress& progress)
{
    const std::string out = vcfText(progress);
    if (count) *count = (int)all().size();
    return storage::writeTextAtomic(vcfPath(), out);
}

bool importVcf(int* count, const Progress& progress)
{
    std::string text;
    if (!storage::readText(vcfPath(), text)) return false;

    // Unfold continuation lines (a line starting with space/tab continues the previous one).
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && (line[0] == ' ' || line[0] == '\t') && !lines.empty()) lines.back() += line.substr(1);
        else lines.push_back(line);
        start = end + 1;
    }

    int added = 0;
    Contact c;
    bool inCard = false;
    for (size_t li = 0; li < lines.size(); li++) {
        const std::string& line = lines[li];
        if (li % 64 == 0) progress.step((int)li, (int)lines.size());
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = line.substr(0, colon), value = line.substr(colon + 1);
        std::string name = lower(key.substr(0, key.find(';')));
        std::string params = lower(key);
        if (name == "begin") { c = Contact{}; inCard = true; continue; }
        if (!inCard) continue;
        if (name == "end") {
            inCard = false;
            if (c.first.empty() && c.last.empty() && c.company.empty()) continue;
            bool dup = false;
            for (const Contact& e : all())
                if (e.first == c.first && e.last == c.last && e.company == c.company) dup = true;
            if (dup) continue;
            c.id = newId();
            g_contacts.push_back(c);
            added++;
        } else if (name == "n") {
            auto p = vSplit(value);
            c.last = p.size() > 0 ? p[0] : "";
            c.first = p.size() > 1 ? p[1] : "";
        } else if (name == "fn" && c.first.empty() && c.last.empty()) {
            c.first = vUnescape(value);
        } else if (name == "org") {
            c.company = vSplit(value)[0];
        } else if (name == "tel") {
            std::string v = vUnescape(value);
            if (params.find("cell") != std::string::npos || params.find("mobile") != std::string::npos) c.mobile = v;
            else if (params.find("work") != std::string::npos) c.work = v;
            else if (c.home.empty()) c.home = v;
            else if (c.mobile.empty()) c.mobile = v;
        } else if (name == "email" && c.email.empty()) {
            c.email = vUnescape(value);
        } else if (name == "adr" && c.address.empty()) {
            auto p = vSplit(value);
            std::string addr;
            for (size_t i = 2; i < p.size(); i++)
                if (!p[i].empty()) addr += (addr.empty() ? "" : "\n") + p[i];
            c.address = addr;
        } else if (name == "bday") {
            int y = 0, m = 0, d = 0;
            if (sscanf(value.c_str(), "--%2d-%2d", &m, &d) == 2 || sscanf(value.c_str(), "--%2d%2d", &m, &d) == 2) y = 0;
            else if (sscanf(value.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3) sscanf(value.c_str(), "%4d%2d%2d", &y, &m, &d);
            if (m >= 1 && m <= 12 && d >= 1 && d <= 31) c.birthday = date::pack(y, m, d);
        } else if (name == "note") {
            c.notes = vUnescape(value);
        }
    }
    if (added) save();
    if (count) *count = added;
    return true;
}

} // namespace contacts

// ================================================================== notes
namespace {
constexpr size_t kTitleBytes = 160, kPreviewBytes = 200;   // well past what fits on a line

// s[from..] up to `max` bytes, not splitting a UTF-8 character.
std::string cut(const std::string& s, size_t from, size_t to, size_t max)
{
    size_t len = std::min(to, s.size()) - from;
    if (len > max) {
        len = max;
        while (len > 0 && ((unsigned char)s[from + len] & 0xC0) == 0x80) len--;
    }
    return s.substr(from, len);
}
} // namespace

std::string Note::title() const
{
    if (scribble && body.empty()) return "Scribble";
    size_t nl = body.find('\n');
    std::string t = cut(body, 0, nl == std::string::npos ? body.size() : nl, kTitleBytes);
    while (!t.empty() && t.back() == ' ') t.pop_back();
    return t.empty() ? "Untitled" : t;
}

std::string Note::preview() const
{
    size_t nl = body.find('\n');
    if (nl == std::string::npos) return "";
    std::string p = cut(body, nl + 1, body.size(), kPreviewBytes);
    for (char& c : p) if (c == '\n') c = ' ';
    return p;
}

namespace notes {

std::vector<Note>& all()
{
    if (!g_notesLoaded) loadNotes();
    return g_notes;
}

void sort()
{
    std::stable_sort(g_notes.begin(), g_notes.end(), [](const Note& a, const Note& b) {
        if (a.pinned != b.pinned) return a.pinned;
        return a.modified > b.modified;
    });
}

namespace {
json_t* toJson(const Note& n)
{
    json_t* o = json_object();
    json::set(o, "id", n.id);
    json::set(o, "body", n.body);
    json::set(o, "category", n.category);
    json::set(o, "pinned", n.pinned);
    json::set(o, "modified", n.modified);
    json::set(o, "scribble", n.scribble);
    return o;
}
} // namespace

void save()
{
    sort();
    saveArray("notes.json", all(), g_notesBlocked, toJson);
}

int newId() { return nextId(all()); }

Note* find(int id)
{
    for (Note& n : all()) if (n.id == id) return &n;
    return nullptr;
}

const std::vector<std::string>& categories()
{
    static const std::vector<std::string> k = {"Unfiled", "Personal", "Business", "Ideas"};
    return k;
}

} // namespace notes

// ================================================================= events
namespace {
std::vector<Event> g_events;
bool g_eventsLoaded = false;
bool g_eventsBlocked = false;

void loadEvents()
{
    g_eventsLoaded = true;
    json::Ref root = loadArray("events.json", g_eventsBlocked);
    if (!root) return;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        Event e;
        e.id = (int)json::integer(v, "id");
        e.title = json::str(v, "title");
        e.notes = json::str(v, "notes");
        e.date = (int)json::integer(v, "date");
        e.allDay = json::boolean(v, "allDay");
        e.start = (int)json::integer(v, "start", 9 * 60);
        e.end = (int)json::integer(v, "end", 10 * 60);
        e.repeat = (int)json::integer(v, "repeat");
        e.color = (int)json::integer(v, "color", 3);
        g_events.push_back(e);
    }
}
} // namespace

namespace events {

std::vector<Event>& all()
{
    if (!g_eventsLoaded) loadEvents();
    return g_events;
}

namespace {
json_t* toJson(const Event& e)
{
    json_t* o = json_object();
    json::set(o, "id", e.id);
    json::set(o, "title", e.title);
    json::set(o, "notes", e.notes);
    json::set(o, "date", e.date);
    json::set(o, "allDay", e.allDay);
    json::set(o, "start", e.start);
    json::set(o, "end", e.end);
    json::set(o, "repeat", e.repeat);
    json::set(o, "color", e.color);
    return o;
}
} // namespace

void save()
{
    saveArray("events.json", all(), g_eventsBlocked, toJson);
}

int newId() { return nextId(all()); }

Event* find(int id)
{
    for (Event& e : all()) if (e.id == id) return &e;
    return nullptr;
}

bool occursOn(const Event& e, int d)
{
    if (!e.date || d < e.date) return false;
    const date::Ymd a = date::unpack(e.date), b = date::unpack(d);
    switch (e.repeat) {
    case Daily: return true;
    case Weekly: return date::diffDays(e.date, d) % 7 == 0;
    case Monthly: return a.d == b.d;                    // skips months that are too short
    case Yearly: return a.m == b.m && a.d == b.d;       // Feb 29 only in leap years
    default: return d == e.date;
    }
}

const char* repeatName(int r)
{
    static const char* const k[] = {"Never", "Daily", "Weekly", "Monthly", "Yearly"};
    return (r >= 0 && r < kRepeatCount) ? k[r] : k[0];
}

} // namespace events

// ============================================================= countdowns
namespace {
std::vector<Countdown> g_countdowns;
bool g_countdownsLoaded = false;
bool g_countdownsBlocked = false;

void loadCountdowns()
{
    g_countdownsLoaded = true;
    json::Ref root = loadArray("countdowns.json", g_countdownsBlocked);
    if (!root) return;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        Countdown c;
        c.id = (int)json::integer(v, "id");
        c.title = json::str(v, "title");
        c.date = (int)json::integer(v, "date");
        c.hasTime = json::boolean(v, "hasTime");
        c.time = std::clamp((int)json::integer(v, "time", 9 * 60), 0, 24 * 60 - 1);
        c.yearly = json::boolean(v, "yearly");
        c.color = (int)json::integer(v, "color");
        if (c.date) g_countdowns.push_back(c);
    }
}

// ----------------------------------------------------------------- habits
std::vector<Habit> g_habits;
bool g_habitsLoaded = false;
bool g_habitsBlocked = false;

void loadHabits()
{
    g_habitsLoaded = true;
    json::Ref root = loadArray("habits.json", g_habitsBlocked);
    if (!root) return;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        Habit h;
        h.id = (int)json::integer(v, "id");
        h.name = json::str(v, "name");
        h.color = (int)json::integer(v, "color");
        h.perWeek = std::clamp((int)json::integer(v, "perWeek"), 0, 6);
        h.created = (int)json::integer(v, "created");
        h.days = tracker::unpackDays(json::str(v, "days"));
        g_habits.push_back(std::move(h));
    }
}
} // namespace

namespace countdowns {

std::vector<Countdown>& all()
{
    if (!g_countdownsLoaded) loadCountdowns();
    return g_countdowns;
}

namespace {
json_t* toJson(const Countdown& c)
{
    json_t* o = json_object();
    json::set(o, "id", c.id);
    json::set(o, "title", c.title);
    json::set(o, "date", c.date);
    json::set(o, "hasTime", c.hasTime);
    json::set(o, "time", c.time);
    json::set(o, "yearly", c.yearly);
    json::set(o, "color", c.color);
    return o;
}
} // namespace

void save()
{
    saveArray("countdowns.json", all(), g_countdownsBlocked, toJson);
}

int newId() { return nextId(all()); }

Countdown* find(int id)
{
    for (Countdown& c : all()) if (c.id == id) return &c;
    return nullptr;
}

} // namespace countdowns

namespace habits {

std::vector<Habit>& all()
{
    if (!g_habitsLoaded) loadHabits();
    return g_habits;
}

namespace {
json_t* toJson(const Habit& h)
{
    json_t* o = json_object();
    json::set(o, "id", h.id);
    json::set(o, "name", h.name);
    json::set(o, "color", h.color);
    json::set(o, "perWeek", h.perWeek);
    json::set(o, "created", h.created);
    json::set(o, "days", tracker::packDays(h.days));
    return o;
}
} // namespace

void save()
{
    saveArray("habits.json", all(), g_habitsBlocked, toJson);
}

int newId() { return nextId(all()); }

Habit* find(int id)
{
    for (Habit& h : all()) if (h.id == id) return &h;
    return nullptr;
}

} // namespace habits

// ============================================================ datastores
namespace datastores {

std::string scribbleFile(int noteId) { return "scribbles/" + std::to_string(noteId) + ".bin"; }

bool rekey(void (*switchKeys)(void* ctx, const Progress& progress), void* ctx, const Progress& progress)
{
    // Progress: reading 0-30%, switching keys 30-70%, writing 70-100% (the
    // last quarter of it for voice memo audio, if there is any).
    const float memoShare = memos::all().empty() ? 0.0f : 0.25f;
    const Progress reading = progress.part(0.0f, 0.3f), writing = progress.part(0.7f, 1.0f - memoShare);
    int scribbles = 0;
    for (const Note& n : notes::all()) scribbles += n.scribble ? 1 : 0;
    const int files = 6 + scribbles + 1;
    int done = 1;
    reading.step(done, files);
    todos::all();
    reading.step(++done, files);
    contacts::all();
    reading.step(++done, files);
    events::all();
    reading.step(++done, files);
    countdowns::all();
    reading.step(++done, files);
    habits::all();
    reading.step(++done, files);
    if (g_tasksBlocked || g_contactsBlocked || g_notesBlocked || g_eventsBlocked || g_countdownsBlocked ||
        g_habitsBlocked)
        return false;
    if (journal::blocked()) return false;   // apps/JournalStore (loads it)

    // Scribbles: hundreds of pages of ink would take many megabytes held at
    // once, so each is only checked now and converted one at a time below.
    std::vector<std::string> inks;
    for (const Note& n : notes::all()) {
        if (!n.scribble) continue;
        std::string data;
        secure::Read r = secure::read(scribbleFile(n.id), data);
        reading.step(++done, files);
        if (r == secure::Read::Missing) continue;
        if (r != secure::Read::Ok) return false;
        inks.push_back(scribbleFile(n.id));
    }
    std::vector<std::pair<std::string, std::string>> blobs;
    {   // what the handwriting recognizer learned (see hw/HandwritingStore)
        std::string data;
        secure::Read r = secure::read("handwriting.json", data);
        if (r == secure::Read::Ok) blobs.emplace_back("handwriting.json", std::move(data));
        else if (r != secure::Read::Missing) return false;
    }
    {   // the Lists app's checklists (see apps/ListStore)
        std::string data;
        secure::Read r = secure::read("lists.json", data);
        if (r == secure::Read::Ok) blobs.emplace_back("lists.json", std::move(data));
        else if (r != secure::Read::Missing) return false;
    }
    // Apps with their own password (core/AppVault: Passwords, 2FA Codes and a
    // protected Journal or Expenses): that password always encrypts them (the
    // inner layer); only the outer layer, Folio's data key, is added, removed
    // or changed here, so their passwords aren't needed. (A protected Journal
    // isn't loaded above: journal::save does nothing while it is locked.)
    for (const char* name : {"passwords.vault", "codes.vault", "journal.vault", "expenses.vault"}) {
        std::string data;
        secure::Read r = secure::read(name, data);
        if (r == secure::Read::Ok) blobs.emplace_back(name, std::move(data));
        else if (r != secure::Read::Missing) return false;
    }
    {   // the Expenses app's file (see apps/ExpenseStore)
        std::string data;
        secure::Read r = secure::read("expenses.json", data);
        if (r == secure::Read::Ok) blobs.emplace_back("expenses.json", std::move(data));
        else if (r != secure::Read::Missing) return false;
    }
    {   // Transfer's HTTPS key and certificate (see apps/TransferTls): if it
        // can't be read it's simply made again, so it never blocks the change.
        std::string data;
        if (secure::read("transfer-tls.pem", data) == secure::Read::Ok) blobs.emplace_back("transfer-tls.pem", std::move(data));
    }
    // Voice memo audio is too big to hold: check it now, convert it file by
    // file (with the old key) once the new key is in place.
    if (!memos::checkBeforeRekey()) return false;
    reading.set(1.0f);
    std::vector<uint8_t> oldKey;
    if (crypto::hasDataKey()) oldKey = crypto::dataKey();

    switchKeys(ctx, progress.part(0.3f, 0.7f));

    // Each store is copied for the background writer: wait for one before
    // queueing the next, so only one copy is held at a time.
    const int writes = 7 + (int)blobs.size() + (int)inks.size();
    int written = 0;
    for (void (*save)() : {todos::save, contacts::save, notes::save, events::save, countdowns::save, habits::save,
                           journal::save}) {
        save();
        storage::flush();
        writing.step(++written, writes);
    }
    bool ok = true;
    for (size_t i = 0; i < blobs.size(); i++) {
        ok = secure::write(blobs[i].first, blobs[i].second) && ok;
        writing.step(++written, writes);
    }
    std::vector<std::pair<std::string, std::string>>().swap(blobs);
    for (const std::string& name : inks) {
        std::string data;
        if (secure::read(name, data, oldKey) == secure::Read::Ok) ok = secure::write(name, data) && ok;
        else ok = false;
        storage::flush();
        writing.step(++written, writes);
    }
    memos::save();
    ok = memos::convertAfterRekey(oldKey, progress.part(1.0f - memoShare, 1.0f)) && ok;
    std::fill(oldKey.begin(), oldKey.end(), 0);
    return ok;
}

} // namespace datastores
