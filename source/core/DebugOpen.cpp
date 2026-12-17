#include "core/DebugOpen.hpp"

#ifdef POCKETOS_AUTOOPEN
#include <cstring>
#include <memory>
#include <string>

#include "apps/AppRegistry.hpp"
#include "apps/DataStores.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/App.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"

namespace {
// In-memory sample data for screenshots (only saved if the scene edits it).
void seedDemoData()
{
    const int today = date::today();
    if (todos::all().empty()) {
        const struct { const char* t; int p; int due; bool done; } tasks[] = {
            {"Renew library books", 2, date::addDays(today, -1), false},
            {"Call the dentist", 1, today, false},
            {"Water the plants", 3, today, false},
            {"Pick up dry cleaning", 3, today, true},
            {"Plan weekend hike", 4, date::addDays(today, 3), false},
            {"Learn to juggle", 5, 0, false},
        };
        for (auto& x : tasks) {
            Task t; t.id = todos::newId(); t.title = x.t; t.priority = x.p; t.due = x.due; t.done = x.done;
            if (x.done) t.doneOn = today;
            todos::all().push_back(t);
        }
        todos::all()[1].notes = "Ask about moving the cleaning to a Saturday morning.";
    }
    if (contacts::all().empty()) {
        const struct { const char* f; const char* l; const char* co; const char* m; const char* e; int b; } people[] = {
            {"Ada", "Lovelace", "Analytical Engines", "555-0142", "ada@example.com", 18151210},
            {"Grace", "Hopper", "", "555-0199", "grace@example.com", 19061209},
            {"Alan", "Turing", "", "555-0123", "", 19120623},
            {"Katherine", "Johnson", "NASA", "555-0167", "kj@example.com", 0},
            {"", "", "Pizza Planet", "555-0100", "", 0},
            {"Linus", "Pauling", "", "", "linus@example.com", 0},
        };
        for (auto& x : people) {
            Contact c; c.id = contacts::newId(); c.first = x.f; c.last = x.l; c.company = x.co;
            c.mobile = x.m; c.email = x.e; c.birthday = x.b;
            contacts::all().push_back(c);
        }
        contacts::all()[0].address = "12 St James's Square\nLondon";
        contacts::all()[0].notes = "First programmer. Ask about the Bernoulli numbers.";
        contacts::sort();
    }
    if (events::all().empty()) {
        const struct { const char* t; int day; bool allDay; int start, end, repeat, color; } evs[] = {
            {"Team standup", 0, false, 9 * 60 + 30, 9 * 60 + 45, events::Weekly, 3},
            {"Lunch with Sam", 0, false, 12 * 60 + 30, 13 * 60 + 30, events::None, 2},
            {"Yoga", 1, false, 18 * 60, 19 * 60, events::Weekly, 4},
            {"Dentist", 2, false, 10 * 60, 11 * 60, events::None, 0},
            {"Holiday party", 5, false, 19 * 60, 23 * 60, events::None, 1},
            {"Winter break", 9, true, 0, 0, events::None, 5},
        };
        for (auto& x : evs) {
            Event e; e.id = events::newId(); e.title = x.t; e.date = date::addDays(today, x.day);
            e.allDay = x.allDay; e.start = x.start; e.end = x.end; e.repeat = x.repeat; e.color = x.color;
            events::all().push_back(e);
        }
    }
    if (notes::all().empty()) {
        const long long now = (long long)rtc::nowMs();
        const struct { const char* b; int cat; bool pin; long long ago; } ns[] = {
            {"Groceries\nEggs, oat milk, basil, lemons, the good bread, coffee beans", 1, true, 0},
            {"Gift ideas\nMom: herb garden kit\nSam: puzzle box\nAlex: the board game from the cafe", 1, false, 3600000LL * 5},
            {"Q1 planning\nShip the beta by March. Hire one more designer. Move standup to 9:30.", 2, false, 86400000LL * 2},
            {"App idea\nA PDA for the 3DS with a Palm-style launcher and stereoscopic clock.", 3, false, 86400000LL * 6},
        };
        for (auto& x : ns) {
            Note n; n.id = notes::newId(); n.body = x.b; n.category = x.cat; n.pinned = x.pin; n.modified = now - x.ago;
            notes::all().push_back(n);
        }
        notes::sort();
    }
}
} // namespace

void debugAutoOpen(App& app)
{
    if (debugDemo()) seedDemoData();
    const char* name = POCKETOS_AUTOOPEN;
    // "app/extra" opens the app; scenes may read the extra via debugExtra().
    char base[32];
    strncpy(base, name, sizeof base - 1);
    base[sizeof base - 1] = 0;
    if (char* slash = strchr(base, '/')) *slash = 0;

    if (strcmp(base, "editor") == 0) {
        app.push(std::make_unique<TextEditScene>(
            "New note", "Shopping list for Saturday. Remember to pick up the dry cleaning before noon,\nand call about the dentist appointment.",
            TextEditScene::MultiLine, 2000, nullptr));
        return;
    }
    if (strcmp(base, "dialog") == 0) {
        app.push(std::make_unique<DialogScene>("Delete this note?", "It will be removed from your SD card. This can't be undone.",
                                               "Delete", "Cancel", nullptr, true));
        return;
    }
    int i = apps::find(base);
    if (i >= 0) app.push(apps::create(i));
}

bool debugDemo()
{
    const std::string name = POCKETOS_AUTOOPEN;
    return name.find("/demo") != std::string::npos;
}

bool debugFlag(const char* flag)
{
    return std::string(POCKETOS_AUTOOPEN).find(flag) != std::string::npos;
}
#else
bool debugFlag(const char*) { return false; }
void debugAutoOpen(App&) {}
bool debugDemo() { return false; }
#endif
