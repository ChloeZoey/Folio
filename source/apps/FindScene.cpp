#include "apps/FindScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <memory>

#include "apps/AppRegistry.hpp"
#include "apps/CalendarScene.hpp"
#include "apps/ContactsScene.hpp"
#include "apps/CountdownsScene.hpp"
#include "apps/HabitsScene.hpp"
#include "apps/JournalScene.hpp"
#include "apps/JournalStore.hpp"
#include "apps/NotesScene.hpp"
#include "apps/DataStores.hpp"
#include "apps/TodoScene.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr float kBoxX = 40, kBoxY = 6, kBoxW = 274, kBoxH = 28;
constexpr float kListY = 40, kListH = 194;

std::string lowerStr(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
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
    std::string s = text.substr(start, std::min(end - start, width));
    return (start > 0 && text[start - 1] != '\n' ? "..." : "") + s;
}

IconId iconFor(int kind)
{
    static const IconId k[] = {IconId::Todo, IconId::Contacts, IconId::Notes, IconId::Calendar,
                               IconId::Countdowns, IconId::Habits, IconId::Journal};
    return k[kind];
}

u32 colorFor(int kind)
{
    static const char* const names[] = {"To-Do", "Contacts", "Notes", "Calendar", "Countdowns", "Habits", "Journal"};
    int i = apps::find(names[kind]);
    return i >= 0 ? apps::get(i).colorBottom : kAccentDeep;
}

const char* kindName(int kind)
{
    static const char* const k[] = {"Task", "Contact", "Note", "Event", "Countdown", "Habit", "Journal entry"};
    return k[kind];
}
} // namespace

FindScene::FindScene()
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(38);
    list_.setSelectFirst(true);   // tap selects (shown on top), double tap opens
    if (debugDemo()) {   // screenshot builds: show results without typing
        query_ = "pla";
        asked_ = true;
        search();
    }
}

void FindScene::search()
{
    hits_.clear();
    const std::string q = lowerStr(query_);
    if (q.empty()) { list_.setCount(0); return; }

    for (const Task& t : todos::all()) {
        const std::string hay = lowerStr(t.title + "\n" + t.notes);
        size_t at = hay.find(q);
        if (at == std::string::npos) continue;
        std::string sub = t.done ? "Done" : (t.due ? "Due " + date::relative(t.due) : "Someday");
        hits_.push_back({TaskHit, t.id, t.title, at > t.title.size() ? snippetOf(t.notes, at - t.title.size() - 1) : sub});
    }
    for (const Contact& c : contacts::all()) {
        const std::string fields[] = {c.displayName(), c.company, c.mobile, c.home, c.work, c.email, c.address, c.notes};
        for (const std::string& f : fields) {
            size_t at = lowerStr(f).find(q);
            if (at == std::string::npos) continue;
            hits_.push_back({ContactHit, c.id, c.displayName(), &f == &fields[0] ? (c.mobile.empty() ? c.email : c.mobile) : snippetOf(f, at)});
            break;
        }
    }
    for (const Note& n : notes::all()) {
        size_t at = lowerStr(n.body).find(q);
        if (at == std::string::npos) continue;
        const size_t firstLine = n.body.find('\n');
        hits_.push_back({NoteHit, n.id, n.title(), at < firstLine ? n.preview() : snippetOf(n.body, at)});
    }
    for (const Event& e : events::all()) {
        size_t at = lowerStr(e.title + "\n" + e.notes).find(q);
        if (at == std::string::npos) continue;
        std::string sub = date::formatShort(e.date);
        if (e.repeat) sub += std::string(", repeats ") + events::repeatName(e.repeat);
        hits_.push_back({EventHit, e.id, e.title.empty() ? "Untitled" : e.title, sub});
    }
    for (const Countdown& c : countdowns::all()) {
        if (lowerStr(c.title).find(q) == std::string::npos) continue;
        hits_.push_back({CountdownHit, c.id, c.title, date::formatLong(c.date) + (c.yearly ? ", every year" : "")});
    }
    for (const Habit& h : habits::all()) {
        if (lowerStr(h.name).find(q) == std::string::npos) continue;
        hits_.push_back({HabitHit, h.id, h.name, h.perWeek ? std::to_string(h.perWeek) + " times a week" : "Every day"});
    }
    for (const JournalEntry& e : journal::all()) {   // id: the entry's date
        size_t at = lowerStr(e.text).find(q);
        if (at == std::string::npos) continue;
        hits_.push_back({JournalHit, e.date, date::formatLong(e.date), snippetOf(e.text, at)});
    }
    list_.setCount((int)hits_.size());
}

void FindScene::ask(App& app)
{
    app.push(std::make_unique<TextEditScene>("Find", query_, TextEditScene::SingleLine, 40,
        [this](App& a, bool saved, const std::string& text) {
            if (!saved) {
                if (query_.empty()) a.pop();   // cancelled before searching anything
                return;
            }
            query_ = text;
            list_.setSelected(0);
            search();
        }));
}

void FindScene::open(App& app, const Hit& h)
{
    if (h.kind == NoteHit) {   // same editor as Notes (an emptied note is deleted)
        NotesScene::openNote(app, h.id);
        return;
    }
    sound::play(Sfx::Open);
    switch (h.kind) {
    case TaskHit: app.push(std::make_unique<TaskEditScene>(h.id)); break;
    case ContactHit: app.push(std::make_unique<ContactEditScene>(h.id, false)); break;
    case EventHit: app.push(std::make_unique<EventEditScene>(h.id, false)); break;
    case CountdownHit: app.push(std::make_unique<CountdownEditScene>(h.id, false)); break;
    case HabitHit: app.push(std::make_unique<HabitEditScene>(h.id, false)); break;
    case JournalHit: app.push(std::make_unique<JournalScene>(h.id)); break;
    case NoteHit: case kKinds: break;
    }
}

void FindScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    if (!asked_) {   // open the keyboard straight away
        asked_ = true;
        ask(app);
        return;
    }
    int picked = list_.update(in, dt);
    if (picked >= 0 && picked < (int)hits_.size()) {
        open(app, hits_[picked]);
        return;
    }
    if (list_.longPressed() >= 0 && list_.longPressed() < (int)hits_.size()) {
        const Hit hit = hits_[list_.longPressed()];
        sound::play(Sfx::Open);
        app.push(std::make_unique<ActionSheetScene>(hit.title, std::vector<std::string>{"Open", "New search"},
            [this, hit](App& a, int choice) {
                if (choice == 0) open(a, hit);
                else if (choice == 1) ask(a);
            }));
        return;
    }
    held_ = in.holdingIn(kBoxX, kBoxY, kBoxW, kBoxH) ? 0 : -1;
    if (in.pressed(KEY_X | KEY_Y) || in.tappedIn(kBoxX, kBoxY, kBoxW, kBoxH)) {
        sound::play(Sfx::Open);
        ask(app);
        return;
    }
    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void FindScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    if (query_.empty()) {
        drawIcon(g, IconId::Find, 200, 100, 44, kAccentDeep, ui(kWhite));
        g.text("Search tasks, contacts, notes, events,", 200, 132, 0.5f, kInkSoft, Align::Center);
        g.text("countdowns and habits", 200, 152, 0.5f, kInkSoft, Align::Center);
        return;
    }
    if (hits_.empty()) {
        char buf[80];
        snprintf(buf, sizeof buf, "Nothing matches \"%s\"", query_.c_str());
        g.textFit(buf, 200, 110, 350, 0.6f, kInkSoft, Align::Center);
        g.text("Press  to search again", 200, 140, 0.45f, kInkSoft, Align::Center);
        return;
    }
    // Counts per kind, then the selected result in full.
    int counts[kKinds] = {};
    for (const Hit& h : hits_) counts[h.kind]++;
    float x = 30;
    for (int k = 0; k < kKinds; k++) {
        // Countdowns and habits only when they match; then, to fit, no empty kinds at all.
        if (!counts[k] && (k >= 4 || counts[4] || counts[5] || counts[6])) continue;
        char buf[24];
        if (k == JournalHit) snprintf(buf, sizeof buf, "%d %s", counts[k], counts[k] == 1 ? "Entry" : "Entries");
        else snprintf(buf, sizeof buf, "%d %s%s", counts[k], kindName(k), counts[k] == 1 ? "" : "s");
        const float w = g.textWidth(buf, 0.42f) + 16;
        if (x + w > 372) break;
        g.roundRect(x, 40, w, 20, 10, fade(colorFor(k), counts[k] ? 0.22f : 0.08f));
        g.text(buf, x + 8, 42, 0.42f, counts[k] ? kInk : kInkSoft);
        x += w + 6;
    }
    const Hit& h = hits_[std::min(list_.selected(), (int)hits_.size() - 1)];
    drawAppTile(g, iconFor(h.kind), 30, 76, 44, lerp(colorFor(h.kind), kWhite, 0.3f), colorFor(h.kind));
    g.text(kindName(h.kind), 88, 78, 0.42f, kInkSoft);
    g.textFit(h.title.c_str(), 88, 94, 284, 0.7f, kInk);
    g.textWrapped(h.snippet.c_str(), 30, 136, 0.5f, kInkSoft, 340);
    float px = 30;
    px += drawPrompt(g, px, 206, "\uE000", "Open", kInkSoft, 0.42f) + 14;
    drawPrompt(g, px, 206, "\uE003", "New search", kInkSoft, 0.42f);
    g.text("Double tap a result to open it", 370, 206, 0.42f, kInkSoft, Align::Right);
}

void FindScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const u32 boxBg = held_ == 0 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8));
    g.roundRect(kBoxX, kBoxY, kBoxW, kBoxH, 14, boxBg);
    drawIcon(g, IconId::Find, kBoxX + 16, kBoxY + 14, 16, kInkSoft, withAlpha(boxBg, 0xFF));
    float countW = 0;
    if (!query_.empty()) {
        char n[16];
        snprintf(n, sizeof n, "%d", (int)hits_.size());
        countW = g.text(n, kBoxX + kBoxW - 12, kBoxY + 7, 0.45f, kInkSoft, Align::Right) + 8;
    }
    g.textFit(query_.empty() ? "Tap to search" : query_.c_str(), kBoxX + 30, kBoxY + 6, kBoxW - 42 - countW, 0.5f,
              query_.empty() ? kInkSoft : kInk);
    if (hits_.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, query_.empty() ? "Type something to find" : "No results", nullptr);
        return;
    }
    const int pressed = list_.pressedRow();
    list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        const Hit& hit = hits_[i];
        const u32 bg = sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x88)));
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 10, bg);
        if (sel) g.roundRect(x + 2, y + 2, 4, h - 4, 2, colorFor(hit.kind));
        drawIcon(g, iconFor(hit.kind), x + 20, y + h * 0.5f, 18, colorFor(hit.kind), withAlpha(bg, 0xFF));
        g.clip(x + 36, y, w - 50, h);
        g.text(hit.title.c_str(), x + 38, y + 3, 0.5f, kInk);
        g.text(hit.snippet.c_str(), x + 38, y + 19, 0.4f, kInkSoft);
        g.unclip();
    });
}
