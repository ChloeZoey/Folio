// Stress benchmark: a heavy user's data (a year or two of use) through the
// real stores, encryption and the per-screen computations, timed on the PC.
// Run with tools/bench.sh. The 3DS is roughly 25-50x slower than a desktop
// core, so the "3DS" column multiplies by 50 (Old 3DS, pessimistic).
//
// Each phase runs in a forked child so the stores start unloaded (they load
// once, on first use) and the next phase sees the files the last one wrote.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <jansson.h>
#include <malloc.h>
#include <new>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "apps/DataStores.hpp"
#include "apps/ExpenseMath.hpp"
#include "apps/ExpenseStore.hpp"
#include "apps/FindSearch.hpp"
#include "apps/JournalMath.hpp"
#include "apps/JournalStore.hpp"
#include "apps/ListStore.hpp"
#include "apps/StressData.hpp"
#include "apps/TrackerMath.hpp"
#include "core/Backup.hpp"
#include "core/PrivateStore.hpp"
#include "core/Crypto.hpp"
#include "core/Date.hpp"
#include "core/Json.hpp"
#include "core/SecureMem.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

// ------------------------------------------------------------ heap tracking
// These replace core/SecureMem.cpp's operator new/delete (which the bench
// doesn't link), and zero freed blocks the same way, so the times include it.
namespace secmem {
void freeZeroed(void* p)
{
    if (!p) return;
    zero(p, malloc_usable_size(p));
    free(p);
}
void requestScrub() {}
bool takeScrubRequest() { return false; }
} // namespace secmem

namespace {
size_t g_live = 0, g_peak = 0;
void* track(size_t n)
{
    size_t* p = (size_t*)malloc(n + 16);
    if (!p) return nullptr;
    p[0] = n;
    g_live += n;
    g_peak = std::max(g_peak, g_live);
    return (char*)p + 16;
}
void untrack(void* q)
{
    if (!q) return;
    size_t* p = (size_t*)((char*)q - 16);
    g_live -= p[0];
    secmem::freeZeroed(p);
}
} // namespace
void* operator new(size_t n) { if (void* p = track(n)) return p; throw std::bad_alloc(); }
void* operator new[](size_t n) { if (void* p = track(n)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { untrack(p); }
void operator delete[](void* p) noexcept { untrack(p); }
void operator delete(void* p, size_t) noexcept { untrack(p); }
void operator delete[](void* p, size_t) noexcept { untrack(p); }

extern bool benchDefer;
void benchRunPending();
void benchRunPendingDrop();

namespace {
constexpr double kDeviceFactor = 50.0;

// ------------------------------------------------------------ reporting
double nowMs()
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Times fn (best of `reps`), with the peak heap it adds over what was live.
void measure(const char* name, int reps, const std::function<void()>& fn, const char* note = "")
{
    double best = 1e9;
    size_t extra = 0;
    for (int i = 0; i < reps; i++) {
        const size_t base = g_live;
        g_peak = g_live;
        const double t0 = nowMs();
        fn();
        best = std::min(best, nowMs() - t0);
        extra = std::max(extra, g_peak - base);
    }
    printf("%-44s %9.3f %9.1f %8.2f  %s\n", name, best, best * kDeviceFactor, extra / 1048576.0, note);
    fflush(stdout);
}

void section(const char* s)
{
    printf("\n== %s\n%-44s %9s %9s %8s\n", s, "", "host ms", "3DS ms", "+heap MB");
}

void phase(const std::function<void()>& fn)
{
    fflush(stdout);
    const pid_t pid = fork();
    if (pid == 0) { fn(); fflush(stdout); _exit(0); }
    int st = 0;
    waitpid(pid, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) { printf("phase failed\n"); exit(1); }
}

long fileSize(const std::string& name)
{
    struct stat st;
    return stat(storage::path(name).c_str(), &st) == 0 ? (long)st.st_size : -1;
}

const char* const kStoreFiles[] = {"notes.json", "journal.json", "lists.json", "expenses.json", "contacts.json",
                                   "events.json", "todos.json", "habits.json", "countdowns.json"};

void timeLoads()
{
    measure("load notes.json (800 notes)", 1, [] { notes::all(); });
    measure("load journal.json (730)", 1, [] { journal::all(); });
    measure("load lists.json (50 lists)", 1, [] { lists::all(); });
    measure("load expenses.json (3000)", 1, [] { expenses::all(); });
    measure("load contacts.json (1000)", 1, [] { contacts::all(); });
    measure("load events.json (1500)", 1, [] { events::all(); });
    measure("load todos.json (500)", 1, [] { todos::all(); });
    measure("load habits.json (50 x 2 years)", 1, [] { habits::all(); });
    measure("load countdowns.json (100)", 1, [] { countdowns::all(); });
}

struct SaveCase { const char* name; void (*save)(); const char* note; };
const SaveCase kSaves[] = {
    {"notes.json", [] { notes::save(); }, "every note edit/pin/move"},
    {"journal.json", [] { journal::save(); }, "every journal edit"},
    {"lists.json", [] { lists::save(); }, "every check/uncheck"},
    {"expenses.json", [] { expenses::save(); }, "every expense add/edit"},
    {"contacts.json", [] { contacts::save(); }, "sorts first"},
    {"events.json", [] { events::save(); }, ""},
    {"todos.json", [] { todos::save(); }, "every check-off"},
    {"habits.json", [] { habits::save(); }, "every habit tap"},
    {"countdowns.json", [] { countdowns::save(); }, ""},
};

// A save's main-thread share (copying the data) and the storage worker's
// (JSON, encryption, the write) timed apart.
void timeSaves()
{
    for (const SaveCase& c : kSaves) {
        benchDefer = true;
        measure((std::string("save ") + c.name + ": UI thread").c_str(), 3, [&] { c.save(); benchRunPendingDrop(); }, c.note);
        c.save();
        measure((std::string("save ") + c.name + ": worker").c_str(), 1, [] { benchRunPending(); });
        benchDefer = false;
    }
}

void timeScreens()
{
    const int today = date::today();
    const date::Ymd ty = date::unpack(today);

    section("Find (whole search, on a query)");
    for (const char* q : {"e", "the", "garden", "zzzz", "Café"})
        measure((std::string("find \"") + q + "\"").c_str(), 3, [q] {
            std::vector<findsearch::Hit> hits = findsearch::search(q);
            (void)hits;
        });

    section("Calendar (on open / month change; then cached)");
    measure("month grid: items on 42 days", 3, [&] {
        int n = 0;
        for (int i = 0; i < 42; i++) {
            const int d = date::addDays(today, i - 20);
            const date::Ymd ymd = date::unpack(d);
            for (const Event& e : events::all()) if (events::occursOn(e, d)) n++;
            for (const Contact& c : contacts::all()) {
                if (!c.birthday) continue;
                const date::Ymd b = date::unpack(c.birthday);
                if (b.m == ymd.m && b.d == ymd.d && !(b.y && b.y > ymd.y)) n++;
            }
            for (const Task& t : todos::all()) if (t.due == d) n++;
        }
        (void)n;
    });

    section("Notes");
    measure("rows for a category", 20, [] {
        std::vector<int> rows;
        auto& all = notes::all();
        for (int i = 0; i < (int)all.size(); i++) if (all[i].category == 1) rows.push_back(i);
    });
    measure("notes::sort", 20, [] { notes::sort(); });
    measure("preview() of 4 visible rows (long notes)", 20, [] {
        size_t n = 0;
        for (int i = 0; i < 4; i++) n += notes::all()[i].preview().size();
        (void)n;
    });

    section("Journal (per frame unless noted)");
    measure("dates + current + best streak", 20, [&] {
        const std::vector<int> d = journal::dates();
        int s = journalmath::currentStreak(d, today) + journalmath::bestStreak(d);
        (void)s;
    }, "drawn 3x a frame (2 eyes + bottom)");
    measure("onThisDay", 20, [&] { auto v = journalmath::onThisDay(journal::dates(), today); (void)v; });
    measure("7 visible rows: find + firstLine + words", 20, [&] {
        int n = 0;
        for (int i = 0; i < 7; i++) {
            const JournalEntry* e = journal::find(date::addDays(today, -300 - i));
            if (e) n += (int)journalmath::firstLine(e->text).size() + journalmath::wordCount(e->text);
        }
        (void)n;
    });

    section("Expenses (per frame unless noted)");
    measure("totalsFor month", 20, [&] { auto t = money::totalsFor(expenses::all(), ty.y, ty.m); (void)t; });
    measure("spentByMonth(6)", 20, [&] { auto v = money::spentByMonth(expenses::all(), ty.y, ty.m, 6); (void)v; });
    measure("groupByDay (month change)", 20, [&] { auto v = money::groupByDay(expenses::all(), ty.y, ty.m); (void)v; });
    measure("CSV export of a month", 5, [&] {
        std::string s = money::toCsv(expenses::all(), ty.y, ty.m, expenses::categoryNames());
        (void)s;
    });

    section("Lists / To-do / Habits / Contacts");
    measure("listmath::rows (200 items)", 20, [] { auto r = listmath::rows(lists::all()[0].items, false, false); (void)r; });
    measure("todos::inGroup x4 (tab switch)", 20, [] {
        for (int g = 0; g < 4; g++) { auto v = todos::inGroup((todos::Group)g); (void)v; }
    });
    measure("habits: streaks+% for all 50", 20, [&] {
        const long t = tracker::dayNumber(today);
        int n = 0;
        for (const Habit& h : habits::all())
            n += tracker::currentStreak(h.days, h.perWeek, t) + tracker::bestStreak(h.days, h.perWeek) +
                 tracker::completionPercent(h.days, h.perWeek, tracker::dayNumber(h.created), t);
        (void)n;
    });
    measure("contacts::sort", 10, [] { contacts::sort(); });
}

void phaseRekey(bool turnOn)
{
    static bool on;
    on = turnOn;
    // datastores::rekey: read everything, switch, write everything back.
    char label[64];
    snprintf(label, sizeof label, "rekey: encryption %s", on ? "on" : "off");
    measure(label, 1, [] {
        datastores::rekey([](void* ctx, const Progress&) {
            const bool turnOn = *(bool*)ctx;
            settings().encryptData = turnOn;
        }, &on);
    }, "Settings > Advanced (behind busy popup)");
}
} // namespace

// ------------------------------------------------------------ checks
int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("CHECK FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); g_failures++; } } while (0)

uint64_t mix(uint64_t h, const std::string& s) { for (unsigned char c : s) h = (h ^ c) * 1099511628211ULL; return (h ^ 0xFF) * 1099511628211ULL; }
uint64_t mix(uint64_t h, long long v) { return mix(h, std::to_string(v)); }

// Everything the stores hold, hashed.
uint64_t digest()
{
    uint64_t h = 1469598103934665603ULL;
    for (const Note& n : notes::all()) { h = mix(h, n.id); h = mix(h, n.body); h = mix(h, n.category); h = mix(h, n.pinned); h = mix(h, n.modified); h = mix(h, n.scribble); }
    for (const JournalEntry& e : journal::all()) { h = mix(h, e.date); h = mix(h, e.mood); h = mix(h, e.text); h = mix(h, e.modified); }
    for (const CheckList& l : lists::all()) {
        h = mix(h, l.id); h = mix(h, l.name); h = mix(h, l.color); h = mix(h, l.icon); h = mix(h, l.used);
        for (const listmath::Item& x : l.items) { h = mix(h, x.id); h = mix(h, x.text); h = mix(h, x.qty); h = mix(h, x.done); }
    }
    for (const Expense& e : expenses::all()) { h = mix(h, e.id); h = mix(h, e.date); h = mix(h, e.cents); h = mix(h, e.category); h = mix(h, e.income); h = mix(h, e.note); }
    h = mix(h, expenses::budget());
    for (const Contact& c : contacts::all()) {
        for (const std::string* f : {&c.first, &c.last, &c.company, &c.mobile, &c.home, &c.work, &c.email, &c.address, &c.notes}) h = mix(h, *f);
        h = mix(h, c.id); h = mix(h, c.birthday);
    }
    for (const Event& e : events::all()) { h = mix(h, e.id); h = mix(h, e.title); h = mix(h, e.notes); h = mix(h, e.date); h = mix(h, e.allDay); h = mix(h, e.start); h = mix(h, e.end); h = mix(h, e.repeat); h = mix(h, e.color); }
    for (const Task& t : todos::all()) { h = mix(h, t.id); h = mix(h, t.title); h = mix(h, t.notes); h = mix(h, t.priority); h = mix(h, t.due); h = mix(h, t.done); h = mix(h, t.doneOn); }
    for (const Habit& x : habits::all()) { h = mix(h, x.id); h = mix(h, x.name); h = mix(h, x.perWeek); h = mix(h, x.created); h = mix(h, tracker::packDays(x.days)); }
    for (const Countdown& c : countdowns::all()) { h = mix(h, c.id); h = mix(h, c.title); h = mix(h, c.date); h = mix(h, c.yearly); h = mix(h, c.hasTime); h = mix(h, c.color); }
    return h;
}

// What was loaded from the card is exactly what was generated, the ink is
// readable and (un)encrypted as expected, and Find agrees with a plain
// lowercase-and-search over the same data.
void checkData(bool encrypted)
{
    CHECK(notes::all().size() == 800);
    CHECK(journal::all().size() == 730);
    CHECK(lists::all().size() == 50);
    CHECK(expenses::all().size() == 3000);
    CHECK(contacts::all().size() == 1000);
    CHECK(events::all().size() == 1500);
    CHECK(todos::all().size() == 500);
    CHECK(habits::all().size() == 50);
    CHECK(countdowns::all().size() == 100);
    for (const char* f : kStoreFiles) CHECK(secure::isEncryptedFile(f) == encrypted);
    int inks = 0;
    for (const Note& n : notes::all()) {
        if (!n.scribble) continue;
        std::string data;
        CHECK(secure::read(datastores::scribbleFile(n.id), data) == secure::Read::Ok && data.compare(0, 4, "SCB2") == 0);
        CHECK(secure::isEncryptedFile(datastores::scribbleFile(n.id)) == encrypted);
        inks++;
    }
    CHECK(inks == 300);

    auto lower = [](std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; };
    for (const char* q : {"e", "garden", "CAFÉ", "zoë", "bread and", "zzzz"}) {
        int notesRef = 0, journalRef = 0, notesHit = 0, journalHit = 0;
        const std::string lq = lower(q);
        for (const Note& n : notes::all()) notesRef += lower(n.body).find(lq) != std::string::npos;
        for (const JournalEntry& e : journal::all()) journalRef += lower(e.text).find(lq) != std::string::npos;
        for (const findsearch::Hit& h : findsearch::search(q)) {
            notesHit += h.kind == findsearch::NoteHit;
            journalHit += h.kind == findsearch::JournalHit;
            CHECK(h.snippet.size() <= 210 && h.title.size() <= 170);
        }
        CHECK(notesHit == notesRef);
        CHECK(journalHit == journalRef);
    }

    const uint64_t loaded = digest();
    stress::generate(false);
    contacts::sort();
    CHECK(digest() == loaded);
}

int main()
{
    const char* root = getenv("BENCH_ROOT");
    if (!root) { fprintf(stderr, "set BENCH_ROOT\n"); return 1; }
    json::useZeroingAllocator();   // as the app does (core/SecureMem.hpp)
    storage::init();
    std::vector<uint8_t> key(32, 7);

    printf("Folio stress benchmark (3DS column = host x %.0f)\n", kDeviceFactor);
    phase([] {
        section("Generate + first save (plain)");
        measure("generate everything", 1, [] { stress::generate(true); });
        printf("\nFile sizes:\n");
        for (const char* f : kStoreFiles) printf("  %-16s %8.1f KB\n", f, fileSize(f) / 1024.0);
        long ink = 0;
        for (int i = 0; i < 300; i++) ink += fileSize(datastores::scribbleFile(1000 + i));
        printf("  %-16s %8.1f KB (300 files)\n", "scribbles/", ink / 1024.0);
    });
    phase([] {
        section("Load (plain): first open of each app");
        timeLoads();
        printf("%-44s %8.2f MB\n", "live heap with everything loaded", g_live / 1048576.0);
        checkData(false);
        section("Save (plain)");
        timeSaves();
        timeScreens();
        if (g_failures) exit(1);
    });
    phase([&] {
        section("Turn encryption on (rekey)");
        crypto::setDataKey(key);
        phaseRekey(true);
    });
    phase([&] {
        settings().encryptData = true;
        crypto::setDataKey(key);
        section("Load (encrypted)");
        timeLoads();
        checkData(true);
        if (g_failures) exit(1);
        section("Save (encrypted)");
        timeSaves();
        section("Crypto alone");
        std::string text;
        storage::readText(storage::path("notes.json"), text);
        std::string plain;
        measure("open notes.json", 3, [&] { crypto::open(key, (const uint8_t*)text.data() + 4, text.size() - 4, plain); });
        measure("seal notes.json", 3, [&] { auto s = crypto::seal(key, plain); (void)s; });
    });
    phase([&] {
        settings().encryptData = true;
        crypto::setDataKey(key);
        section("Backup");
        measure("backup::create (all files)", 1, [] { backup::create(nullptr); }, "SD speed not modelled");
        section("Turn encryption off (rekey)");
        phaseRekey(false);
    });
    phase([] {
        checkData(false);
        printf("\n%s\n", g_failures ? "CHECKS FAILED" : "Checks passed: every store and scribble survived saving, "
                                                          "encrypting and decrypting intact; Find matches a plain search.");
        if (g_failures) exit(1);
    });
    return 0;
}
