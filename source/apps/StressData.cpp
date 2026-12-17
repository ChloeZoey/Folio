#include "apps/StressData.hpp"

#if defined(FOLIO_AUTOOPEN) || defined(FOLIO_BENCH)
#include <cctype>
#include <cstdint>
#include <string>

#include "apps/DataStores.hpp"
#include "apps/ExpenseStore.hpp"
#include "apps/JournalStore.hpp"
#include "apps/ListStore.hpp"
#include "apps/MemoStore.hpp"
#include "apps/TrackerMath.hpp"
#include "core/Date.hpp"
#include "core/PrivateStore.hpp"

namespace stress {

namespace {
uint32_t g_rng = 12345;
uint32_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }
int rnd(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }
bool chance(int pct) { return rnd(1, 100) <= pct; }

const char* const kWords[] = {
    "the", "and", "to", "of", "a", "in", "that", "it", "is", "was", "for", "on", "with", "as", "I", "we", "they",
    "meeting", "call", "garden", "coffee", "plan", "project", "weekend", "travel", "budget", "school", "kids",
    "dinner", "recipe", "book", "notes", "idea", "remember", "tomorrow", "Monday", "Friday", "morning", "evening",
    "doctor", "appointment", "groceries", "milk", "bread", "eggs", "train", "station", "office", "email", "phone",
    "write", "read", "think", "feel", "walk", "run", "yoga", "sleep", "tired", "happy", "busy", "quiet", "rain",
    "sun", "snow", "winter", "summer", "café", "naïve", "résumé", "über", "piñata", "jalapeño", "Zoë", "François",
    "birthday", "present", "party", "music", "concert", "movie", "series", "episode", "chapter", "lesson", "piano",
    "guitar", "practice", "work", "deadline", "review", "draft", "final", "version", "design", "code", "bug",
    "fix", "release", "launch", "team", "Sam", "Alex", "Jordan", "Taylor", "Mom", "Dad", "grandma", "neighbour",
};
constexpr int kWordCount = sizeof kWords / sizeof kWords[0];

std::string words(int n)
{
    std::string s;
    for (int i = 0; i < n; i++) {
        if (i) s += chance(8) ? ", " : " ";
        s += kWords[rnd() % kWordCount];
    }
    return s;
}

std::string paragraphs(size_t bytes)
{
    std::string s;
    while (s.size() < bytes) {
        std::string sentence = words(rnd(5, 18));
        sentence[0] = (char)toupper((unsigned char)sentence[0]);
        s += sentence + (chance(10) ? "!" : ".");
        s += chance(25) ? "\n" : " ";
        if (chance(5)) s += "\n";
    }
    return s;
}

int dayOffset(int today, int days) { return date::addDays(today, days); }

void generateAll(bool save)
{
    const int today = date::today();
    const long long nowMs = 1797000000000LL;
    notes::all().clear(); journal::all().clear(); lists::all().clear(); expenses::all().clear();
    contacts::all().clear(); events::all().clear(); todos::all().clear(); habits::all().clear();
    countdowns::all().clear(); memos::all().clear();
    // Notes: 500 text notes (a few long ones), 300 scribble pages.
    for (int i = 0; i < 500; i++) {
        Note n;
        n.id = i + 1;
        size_t size = i < 25 ? (size_t)rnd(12000, 20000) : i < 100 ? (size_t)rnd(5000, 9000) : (size_t)rnd(60, 1500);
        n.body = words(rnd(2, 6)) + "\n" + paragraphs(size);
        if (i % 97 == 5) n.body = paragraphs(6000);   // no title line: one huge first line
        n.category = rnd(0, 3);
        n.pinned = i < 3 || (i >= 25 && chance(3));
        // The long ones are the latest edited (the worst case for the list).
        n.modified = nowMs - (long long)(i < 25 ? rnd(0, 3) * 3600 : rnd(1, 730) * 86400) * 1000LL;
        notes::all().push_back(std::move(n));
    }
    for (int i = 0; i < 300; i++) {
        Note n;
        n.id = 1000 + i;
        n.scribble = true;
        n.body = chance(50) ? words(3) : "";
        n.category = rnd(0, 3);
        n.modified = nowMs - (long long)rnd(0, 730) * 86400000LL;
        notes::all().push_back(n);
        // SCB2 ink: background, strokes of points (see ScribbleScene::encode).
        std::string s = "SCB2";
        s += (char)rnd(0, 3);
        const int strokes = rnd(20, 400);
        s += (char)(strokes & 255); s += (char)(strokes >> 8);
        for (int k = 0; k < strokes; k++) {
            const uint32_t color = rnd();
            for (int b = 0; b < 4; b++) s += (char)(color >> (8 * b));
            s += (char)rnd(1, 8);
            const int pts = rnd(4, 60);
            s += (char)(pts & 255); s += (char)(pts >> 8);
            for (int p = 0; p < pts; p++) for (int b = 0; b < 4; b++) s += (char)rnd(0, 255);
        }
        if (save) secure::write(datastores::scribbleFile(n.id), s);
    }
    notes::sort();
    if (save) notes::save();

    // Journal: 730 entries over ~2 years.
    for (int i = 0; i < 760 && journal::all().size() < 730; i++) {
        if (i > 20 && chance(4)) continue;
        JournalEntry& e = journal::entryFor(dayOffset(today, -i));
        e.mood = rnd(0, 5);
        e.text = paragraphs((size_t)rnd(100, 2500));
        e.modified = nowMs - (long long)i * 86400000LL;
    }
    if (save) journal::save();

    // Lists: 50, a few with 200 items.
    for (int i = 0; i < 50; i++) {
        CheckList l;
        l.id = i + 1;
        l.name = words(2);
        l.color = rnd(0, 7);
        l.icon = rnd(0, listmath::kIcons - 1);
        l.used = rnd(0, 100);
        const int items = i < 5 ? 200 : rnd(5, 60);
        for (int k = 0; k < items; k++) {
            listmath::Item it;
            it.id = k + 1;
            it.text = words(rnd(1, 5));
            it.qty = chance(20) ? rnd(2, 12) : 0;
            it.done = chance(40);
            l.items.push_back(std::move(it));
        }
        lists::all().push_back(std::move(l));
    }
    if (save) lists::save();

    // Expenses: 3,000 over two years.
    expenses::budget() = 150000;
    for (int i = 0; i < 3000; i++) {
        Expense e;
        e.id = i + 1;
        e.date = dayOffset(today, -rnd(0, 729));
        e.income = chance(4);
        e.cents = e.income ? rnd(100000, 400000) : rnd(150, 25000);
        e.category = rnd(0, kExpenseCategories - 1);
        e.note = chance(70) ? words(rnd(1, 4)) : "";
        expenses::all().push_back(std::move(e));
    }
    if (save) expenses::save();

    // Contacts: 1,000.
    for (int i = 0; i < 1000; i++) {
        Contact c;
        c.id = i + 1;
        c.first = kWords[rnd() % kWordCount];
        c.last = kWords[rnd() % kWordCount];
        if (chance(30)) c.company = words(2) + " Inc";
        c.mobile = "555-" + std::to_string(rnd(1000, 9999));
        if (chance(30)) c.home = "555-" + std::to_string(rnd(1000, 9999));
        if (chance(20)) c.work = "555-" + std::to_string(rnd(1000, 9999));
        if (chance(70)) c.email = c.first + "." + c.last + "@example.com";
        if (chance(40)) c.address = std::to_string(rnd(1, 999)) + " " + words(2) + " Street\nSpringfield";
        if (chance(40)) c.birthday = date::pack(chance(80) ? rnd(1940, 2015) : 0, rnd(1, 12), rnd(1, 28));
        if (chance(15)) c.notes = paragraphs((size_t)rnd(20, 400));
        contacts::all().push_back(std::move(c));
    }
    if (save) contacts::save();

    // Calendar: 1,500 events, 150 of them repeating.
    for (int i = 0; i < 1500; i++) {
        Event e;
        e.id = i + 1;
        e.title = words(rnd(1, 4));
        if (chance(20)) e.notes = paragraphs((size_t)rnd(20, 300));
        e.date = dayOffset(today, rnd(-600, 180));
        e.allDay = chance(15);
        e.start = rnd(7, 20) * 60 + (chance(50) ? 30 : 0);
        e.end = e.start + 60;
        e.repeat = i < 10 ? events::Daily : i < 90 ? events::Weekly : i < 120 ? events::Monthly : i < 150 ? events::Yearly : 0;
        e.color = rnd(0, 5);
        events::all().push_back(std::move(e));
    }
    if (save) events::save();

    // To-dos: 500, most done.
    for (int i = 0; i < 500; i++) {
        Task t;
        t.id = i + 1;
        t.title = words(rnd(2, 7));
        if (chance(25)) t.notes = paragraphs((size_t)rnd(20, 300));
        t.priority = rnd(1, 5);
        t.due = chance(75) ? dayOffset(today, rnd(-400, 60)) : 0;
        t.done = chance(65);
        if (t.done) t.doneOn = t.due ? t.due : dayOffset(today, -rnd(0, 400));
        todos::all().push_back(std::move(t));
    }
    if (save) todos::save();

    // Habits: 50 with two years of history.
    const long t0 = tracker::dayNumber(today);
    for (int i = 0; i < 50; i++) {
        Habit h;
        h.id = i + 1;
        h.name = words(rnd(1, 3));
        h.perWeek = i % 4 == 0 ? rnd(1, 6) : 0;
        h.color = rnd(0, 7);
        h.created = dayOffset(today, -730);
        for (long d = t0 - 730; d <= t0; d++) if (chance(i % 5 == 0 ? 95 : 70)) h.days.push_back(d);
        habits::all().push_back(std::move(h));
    }
    if (save) habits::save();

    // Countdowns: 100.
    for (int i = 0; i < 100; i++) {
        Countdown c;
        c.id = i + 1;
        c.title = words(rnd(1, 4));
        c.date = dayOffset(today, rnd(-700, 700));
        c.yearly = chance(30);
        c.hasTime = chance(30);
        c.color = rnd(0, 7);
        countdowns::all().push_back(c);
    }
    if (save) countdowns::save();

    // Voice memos: the list only (the audio would be megabytes each).
    for (int i = 0; i < 100; i++) {
        Memo m;
        m.id = i + 1;
        m.name = words(rnd(1, 4));
        m.created = nowMs - (long long)rnd(0, 730) * 86400000LL;
        m.samples = (uint32_t)rnd(5000, 6000000);
        for (int b = 0; b < 180; b++) m.wave.push_back((uint8_t)rnd(0, 255));
        memos::all().push_back(std::move(m));
    }
}
} // namespace

void generate(bool save) { generateAll(save); }

} // namespace stress
#endif
