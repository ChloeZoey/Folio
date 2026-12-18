#include "apps/TransferImport.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <unordered_map>

#include "beam/Item.hpp"
#include "beam/PalmFormats.hpp"

namespace importer {

namespace {
std::string upper(std::string s)
{
    for (char& c : s) c = (char)toupper((unsigned char)c);
    return s;
}

std::string lowerTrim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    std::string o = s.substr(a, b - a);
    for (char& c : o) c = (char)tolower((unsigned char)c);
    return o;
}

// A property line's name: before ';' or ':', without a group ("item1."), upper case.
std::string propName(const std::string& line)
{
    size_t e = 0;
    while (e < line.size() && line[e] != ';' && line[e] != ':') e++;
    std::string n = line.substr(0, e);
    const size_t dot = n.rfind('.');
    if (dot != std::string::npos) n = n.substr(dot + 1);
    return upper(n);
}

bool isBinaryProp(const std::string& name)
{
    return name == "PHOTO" || name == "LOGO" || name == "SOUND" || name == "KEY";
}

// "BEGIN:VCARD" -> "VCARD" (upper case), "" if the line isn't a BEGIN/END of `what`.
std::string marker(const std::string& line, const char* what)
{
    const size_t n = strlen(what);
    if (line.size() < n + 1 || strncasecmp(line.c_str(), what, n) != 0 || line[n] != ':') return "";
    std::string v = line.substr(n + 1);
    while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
    return upper(v);
}

std::string nameKey(const Contact& c)
{
    std::string n = c.first;
    if (!c.last.empty()) n += (n.empty() ? "" : " ") + c.last;
    if (n.empty()) n = c.company;
    return lowerTrim(n);
}

std::string digits(const std::string& s)
{
    std::string d;
    for (char c : s)
        if (c >= '0' && c <= '9') d += c;
    return d;
}

// The same number, give or take a country or area code in front.
bool samePhone(const std::string& a, const std::string& b)
{
    const std::string x = digits(a), y = digits(b);
    if (x.empty() || y.empty()) return false;
    if (x == y) return true;
    const std::string& s = x.size() < y.size() ? x : y;
    const std::string& l = x.size() < y.size() ? y : x;
    return s.size() >= 7 && l.compare(l.size() - s.size(), s.size(), s) == 0;
}

void take(const std::vector<beam::Item>& items, Result& r)
{
    bool any = false;
    for (const beam::Item& it : items) {
        if (r.entries.size() >= kMaxEntries) {
            r.truncated = true;
            return;
        }
        Entry e;
        if (it.kind == beam::Kind::Contact) { e.kind = Kind::Contact; e.contact = it.contact; }
        else if (it.kind == beam::Kind::Event) { e.kind = Kind::Event; e.event = it.event; }
        else if (it.kind == beam::Kind::Task) { e.kind = Kind::Task; e.task = it.task; }
        else continue;
        r.entries.push_back(std::move(e));
        any = true;
    }
    if (!any) r.skipped++;
}
} // namespace

Result parse(const std::string& data, size_t offset, size_t length, int utcOffsetMinutes)
{
    Result r;
    if (offset > data.size()) return r;
    const size_t end = std::min(data.size(), offset + length);
    if (data.compare(offset, 3, "\xEF\xBB\xBF") == 0) offset += 3;   // a UTF-8 byte order mark
    std::string chunk;     // the component being collected
    std::string what;      // "VCARD", "VEVENT", "VTODO" while collecting
    bool skipping = false; // in a binary value's continuation lines
    bool inAlarm = false;  // VALARM inside an event: left out
    size_t at = offset;
    while (at < end) {
        size_t e = data.find('\n', at);
        if (e == std::string::npos || e > end) e = end;
        size_t le = e;
        if (le > at && data[le - 1] == '\r') le--;
        const std::string line = data.substr(at, le - at);
        at = e + 1;

        if (what.empty()) {
            const std::string b = marker(line, "BEGIN");
            if (b == "VCARD" || b == "VEVENT" || b == "VTODO") {
                what = b;
                chunk = line + "\r\n";
                skipping = inAlarm = false;
                r.recognized = true;
            }
            continue;
        }
        if (skipping) {
            // A binary value goes on in lines that start with a blank, or (vCard
            // 2.1 base64) in lines without a colon up to an empty one.
            if (!line.empty() && (line[0] == ' ' || line[0] == '\t')) continue;
            if (line.empty()) { skipping = false; continue; }
            if (line.find(':') == std::string::npos) continue;
            skipping = false;
        }
        if (inAlarm) {
            if (marker(line, "END") == "VALARM") inAlarm = false;
            continue;
        }
        if (marker(line, "BEGIN") == "VALARM") { inAlarm = true; continue; }
        const bool continuation = !line.empty() && (line[0] == ' ' || line[0] == '\t');
        if (!continuation && isBinaryProp(propName(line))) {
            skipping = true;
            r.binaryDropped++;
            continue;
        }
        chunk += line;
        chunk += "\r\n";
        if (marker(line, "END") == what) {
            if (chunk.size() > beam::kMaxItemBytes) r.skipped++;   // fromText takes up to this
            else take(beam::palm::fromText(chunk, utcOffsetMinutes), r);
            what.clear();
            std::string().swap(chunk);
            if (r.truncated) break;
        } else if (chunk.size() > beam::kMaxItemBytes + 4096) {
            // Never ends (or is huge): give up on this one, look for the next.
            r.skipped++;
            what.clear();
            std::string().swap(chunk);
        }
    }
    if (!what.empty()) r.skipped++;   // cut off at the end of the file
    return r;
}

bool sameContact(const Contact& a, const Contact& b)
{
    if (nameKey(a) != nameKey(b)) return false;
    const std::string* pa[] = {&a.mobile, &a.home, &a.work};
    const std::string* pb[] = {&b.mobile, &b.home, &b.work};
    bool aHas = !a.email.empty(), bHas = !b.email.empty();
    for (const std::string* x : pa) aHas |= !x->empty();
    for (const std::string* y : pb) bHas |= !y->empty();
    if (!aHas && !bHas) return true;   // a name alone, both times
    if (!a.email.empty() && lowerTrim(a.email) == lowerTrim(b.email)) return true;
    for (const std::string* x : pa)
        for (const std::string* y : pb)
            if (samePhone(*x, *y)) return true;
    return false;
}

bool sameEvent(const Event& a, const Event& b)
{
    if (a.date != b.date || a.allDay != b.allDay || lowerTrim(a.title) != lowerTrim(b.title)) return false;
    return a.allDay || a.start == b.start;
}

bool sameTask(const Task& a, const Task& b)
{
    return a.due == b.due && lowerTrim(a.title) == lowerTrim(b.title);
}

namespace {
// What two entries must share to be compared at all (so a big file against a
// big address book isn't every pair).
std::string bucket(const Entry& e)
{
    switch (e.kind) {
    case Kind::Contact: return "c" + nameKey(e.contact);
    case Kind::Event: return "e" + std::to_string(e.event.date) + lowerTrim(e.event.title);
    case Kind::Task: return "t" + std::to_string(e.task.due) + lowerTrim(e.task.title);
    }
    return "";
}

bool same(const Entry& a, const Entry& b)
{
    if (a.kind != b.kind) return false;
    switch (a.kind) {
    case Kind::Contact: return sameContact(a.contact, b.contact);
    case Kind::Event: return sameEvent(a.event, b.event);
    case Kind::Task: return sameTask(a.task, b.task);
    }
    return false;
}
} // namespace

void markDuplicates(std::vector<Entry>& entries, const std::vector<Contact>& contacts, const std::vector<Event>& events,
                    const std::vector<Task>& tasks)
{
    // Folio's own, as entries, by bucket; then each new one joins its bucket.
    std::vector<Entry> mine;
    mine.reserve(contacts.size() + events.size() + tasks.size());
    for (const Contact& c : contacts) { Entry e; e.kind = Kind::Contact; e.contact = c; mine.push_back(std::move(e)); }
    for (const Event& x : events) { Entry e; e.kind = Kind::Event; e.event = x; mine.push_back(std::move(e)); }
    for (const Task& t : tasks) { Entry e; e.kind = Kind::Task; e.task = t; mine.push_back(std::move(e)); }
    std::unordered_map<std::string, std::vector<int>> seen;   // >= 0: mine[i]; < 0: entries[-1 - i]
    for (size_t i = 0; i < mine.size(); i++) seen[bucket(mine[i])].push_back((int)i);
    for (size_t i = 0; i < entries.size(); i++) {
        Entry& e = entries[i];
        e.dup = Dup::None;
        std::vector<int>& b = seen[bucket(e)];
        for (int k : b) {
            if (k >= 0 && same(e, mine[k])) { e.dup = Dup::InFolio; break; }
            if (k < 0 && same(e, entries[-1 - k])) { e.dup = Dup::InFile; break; }
        }
        b.push_back(-1 - (int)i);
    }
}

std::string title(const Entry& e)
{
    switch (e.kind) {
    case Kind::Contact: {
        const Contact& c = e.contact;
        std::string n = c.first;
        if (!c.last.empty()) n += (n.empty() ? "" : " ") + c.last;
        if (n.empty()) n = c.company;
        return n.empty() ? "No name" : n;
    }
    case Kind::Event: return e.event.title.empty() ? "Event" : e.event.title;
    case Kind::Task: return e.task.title.empty() ? "To-do" : e.task.title;
    }
    return "";
}

} // namespace importer
