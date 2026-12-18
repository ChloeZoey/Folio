#include "apps/FindSearch.hpp"

#include <algorithm>

#include "apps/DataStores.hpp"
#include "apps/JournalStore.hpp"
#include "core/Date.hpp"

namespace findsearch {

namespace {
// Lowercase for ASCII letters, as tolower() in the "C" locale.
struct Lower {
    unsigned char t[256];
    Lower() { for (int i = 0; i < 256; i++) t[i] = (unsigned char)(i >= 'A' && i <= 'Z' ? i + 32 : i); }
};
const Lower kLower;

std::string lowerStr(std::string s)
{
    for (char& c : s) c = (char)kLower.t[(unsigned char)c];
    return s;
}

// Case-insensitive find of an already lowercased needle, without making a
// lowercased copy of the text (notes can be many kilobytes each).
size_t ifind(const std::string& hay, const std::string& q)
{
    const size_t n = hay.size(), m = q.size();
    if (m == 0 || m > n) return m == 0 ? 0 : std::string::npos;
    const unsigned char* h = (const unsigned char*)hay.data();
    const unsigned char* p = (const unsigned char*)q.data();
    const unsigned char first = p[0];
    for (size_t i = 0; i + m <= n; i++) {
        if (kLower.t[h[i]] != first) continue;
        size_t k = 1;
        while (k < m && kLower.t[h[i + k]] == p[k]) k++;
        if (k == m) return i;
    }
    return std::string::npos;
}

// The matching line, trimmed to roughly `width` characters around the match.
std::string snippetOf(const std::string& text, size_t at, size_t width = 48)
{
    size_t start = text.rfind('\n', at);
    start = start == std::string::npos ? 0 : start + 1;
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    if (at > start + width / 2) start = at - width / 2;
    while (start > 0 && ((unsigned char)text[start] & 0xC0) == 0x80) start--;   // don't split UTF-8
    size_t len = std::min(end - start, width);
    while (start + len < text.size() && len > 0 && ((unsigned char)text[start + len] & 0xC0) == 0x80) len--;
    std::string s = text.substr(start, len);
    return (start > 0 && text[start - 1] != '\n' ? "..." : "") + s;
}
} // namespace

std::vector<Hit> search(const std::string& query)
{
    std::vector<Hit> hits;
    const std::string q = lowerStr(query);
    if (q.empty()) return hits;

    for (const Task& t : todos::all()) {
        size_t at = ifind(t.title, q);
        const size_t inNotes = at == std::string::npos ? ifind(t.notes, q) : std::string::npos;
        if (at == std::string::npos && inNotes == std::string::npos) continue;
        std::string sub = t.done ? "Done" : (t.due ? "Due " + date::relative(t.due) : "Someday");
        hits.push_back({TaskHit, t.id, t.title, inNotes != std::string::npos ? snippetOf(t.notes, inNotes) : sub});
    }
    for (const Contact& c : contacts::all()) {
        const std::string name = c.displayName();
        const std::string* fields[] = {&name, &c.company, &c.mobile, &c.home, &c.work, &c.email, &c.address, &c.notes};
        for (const std::string* f : fields) {
            size_t at = ifind(*f, q);
            if (at == std::string::npos) continue;
            hits.push_back({ContactHit, c.id, name, f == fields[0] ? (c.mobile.empty() ? c.email : c.mobile) : snippetOf(*f, at)});
            break;
        }
    }
    for (const Note& n : notes::all()) {
        size_t at = ifind(n.body, q);
        if (at == std::string::npos) continue;
        const size_t firstLine = n.body.find('\n');
        hits.push_back({NoteHit, n.id, n.title(), at < firstLine ? n.preview() : snippetOf(n.body, at)});
    }
    for (const Event& e : events::all()) {
        if (ifind(e.title, q) == std::string::npos && ifind(e.notes, q) == std::string::npos) continue;
        std::string sub = date::formatShort(e.date);
        if (e.repeat) sub += std::string(", repeats ") + events::repeatName(e.repeat);
        hits.push_back({EventHit, e.id, e.title.empty() ? "Untitled" : e.title, sub});
    }
    for (const Countdown& c : countdowns::all()) {
        if (ifind(c.title, q) == std::string::npos) continue;
        hits.push_back({CountdownHit, c.id, c.title, date::formatLong(c.date) + (c.yearly ? ", every year" : "")});
    }
    for (const Habit& h : habits::all()) {
        if (ifind(h.name, q) == std::string::npos) continue;
        hits.push_back({HabitHit, h.id, h.name, h.perWeek ? std::to_string(h.perWeek) + " times a week" : "Every day"});
    }
    // A journal with its own password is searched only... never: while it is
    // locked all() is empty, and Find doesn't show it even when it isn't.
    if (!journal::isProtected())
    for (const JournalEntry& e : journal::all()) {
        size_t at = ifind(e.text, q);
        if (at == std::string::npos) continue;
        hits.push_back({JournalHit, e.date, date::formatLong(e.date), snippetOf(e.text, at)});
    }
    return hits;
}

} // namespace findsearch
