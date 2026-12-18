#include "apps/JournalScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>

#include "apps/JournalMath.hpp"
#include "apps/JournalStore.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "core/AppVault.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentJ = hex(0x9C5B34);   // the app's leather brown
const char kDow[] = "SMTWTFS";
constexpr size_t kMaxChars = 4000;

// Bottom screen
constexpr float kTabX = 176, kTabY = 6, kTabW = 138, kTabH = 26;
constexpr float kListY = 38, kListH = 160, kRowH = 40;
constexpr float kNavY = 38, kNavH = 24, kPrevX = 8, kNextX = 276, kNavW = 36;
constexpr float kGridX = 6, kGridY = 80, kCellW = 44, kCellH = 19.5f;
constexpr float kBtnX = 8, kBtnY = 204, kBtnW = 304, kBtnH = 30;
// Top screen
constexpr float kPanelY = 28, kPanelH = 190, kPromptY = 222;
constexpr float kOtdY = 184, kOtdH = 30;   // "On this day"

std::string plural(int n, const char* one, const char* many)
{
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

// "Today", "Yesterday" or the weekday.
std::string dayWord(int d, int today)
{
    if (d == today) return "Today";
    if (d == date::addDays(today, -1)) return "Yesterday";
    const date::Ymd y = date::unpack(d);
    return rtc::weekdayName(date::weekday(y.y, y.m, y.d));
}

int entriesIn(int year, int month)
{
    int n = 0;
    for (const JournalEntry& e : journal::all())
        if (e.date / 100 == year * 100 + month) n++;
    return n;
}
} // namespace

// ================================================================== moods

uint32_t journalMoodColor(int mood)
{
    static const u32 k[journal::kMoods + 1] = {hex(0x8E9AA6), hex(0xDB4343), hex(0xF0761C), hex(0xD39B0B),
                                               hex(0x6FA819), hex(0x23A257)};
    return k[std::clamp(mood, 0, journal::kMoods)];
}

const char* journalMoodName(int mood)
{
    static const char* const k[journal::kMoods + 1] = {"No mood", "Awful", "Bad", "Okay", "Good", "Great"};
    return k[std::clamp(mood, 0, journal::kMoods)];
}

void drawJournalMood(Gfx& g, float cx, float cy, float r, int mood, uint32_t bg)
{
    mood = std::clamp(mood, 0, journal::kMoods);
    g.circle(cx, cy, r, mood ? journalMoodColor(mood) : fade(kInkSoft, 0.4f));
    const float eye = std::max(1.0f, r * 0.13f);
    g.circle(cx - r * 0.36f, cy - r * 0.2f, eye, bg);
    g.circle(cx + r * 0.36f, cy - r * 0.2f, eye, bg);
    // Mouth: a frown (Awful) through a straight line (Okay) to a smile (Great).
    static const float kCurve[journal::kMoods + 1] = {0.0f, -1.0f, -0.5f, 0.0f, 0.55f, 1.0f};
    const float k = kCurve[mood], half = r * 0.42f, y0 = cy + r * 0.36f - k * r * 0.1f;
    const float w = std::max(1.2f, r * 0.13f);
    constexpr int kSteps = 6;
    float px = cx - half, py = y0;
    for (int i = 1; i <= kSteps; i++) {
        const float t = -1.0f + 2.0f * i / kSteps;
        const float x = cx + t * half, y = y0 + k * r * 0.22f * (1.0f - t * t);
        g.line(px, py, x, y, w, bg);
        if (w > 2) g.circle(x, y, w * 0.5f, bg);
        px = x;
        py = y;
    }
    if (w > 2) g.circle(cx - half, y0, w * 0.5f, bg);
}

// ============================================================ JournalScene

namespace {
GateSpec journalGate()
{
    GateSpec s;
    s.id = AppVault::Journal;
    s.icon = IconId::Journal;
    s.accent = kAccentJ;
    s.optional = true;
    s.plainFile = "journal.json";
    s.dump = [] { return journal::toText(); };
    s.writePlain = [](const std::string& text) { return journal::writePlainFile(text); };
    // Unlocked, locked or left: the store reads again (from the protected file
    // while it is open, otherwise nothing).
    s.onOpen = [] { journal::unload(); };
    s.onClose = [] { journal::unload(); };
    return s;
}

bool journalProtected() { return AppVault::get(AppVault::Journal).onCard() || AppVault::get(AppVault::Journal).isOpen(); }
} // namespace

JournalScene::JournalScene(int showDate) : gate_(journalGate()), selDate_(date::today()), today_(date::today())
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(kRowH);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);   // the Circle Pad scrolls the entry on top
    if (debugDemo() && !journal::locked() && journal::all().empty()) {   // screenshots: sample entries, not saved
        static const char* const kText[] = {
            "Long walk by the river after work. The leaves have almost all fallen now, and the light was gold for "
            "about ten minutes before it went. Called Mom on the way back; she sounds better.",
            "Busy day. Shipped the beta at last, then pizza with the team.",
            "Rainy and slow. Read most of a book and made soup.",
            "Couldn't sleep, tired all day.",
        };
        const int moods[] = {5, 4, 3, 2};
        const int ago[] = {0, 1, 3, 365};
        for (int i = 0; i < 4; i++) {
            JournalEntry e;
            e.date = date::addDays(today_, -ago[i]);
            e.mood = moods[i];
            e.text = kText[i];
            journal::all().push_back(e);
        }
    }
    refresh();
    if (showDate) select(showDate);
}

void JournalScene::refresh()
{
    const int keep = rows_.empty() ? 0 : focusDate();
    today_ = date::today();
    rows_.clear();
    if (!journal::find(today_)) rows_.push_back(today_);   // "How was your day?"
    for (int d : journal::dates()) rows_.push_back(d);
    list_.setCount((int)rows_.size());
    if (keep) select(keep);
}

void JournalScene::select(int d)
{
    selDate_ = d;
    for (int i = 0; i < (int)rows_.size(); i++)
        if (rows_[i] == d) { list_.setSelected(i); return; }
    // A date that isn't listed (a deleted entry): the nearest older one.
    for (int i = 0; i < (int)rows_.size(); i++)
        if (rows_[i] < d) { list_.setSelected(i); return; }
    if (!rows_.empty()) list_.setSelected((int)rows_.size() - 1);
}

int JournalScene::focusDate() const
{
    if (tab_ == Month || rows_.empty()) return selDate_;
    return rows_[std::min(list_.selected(), (int)rows_.size() - 1)];
}

void JournalScene::setTab(int tab)
{
    if (tab == tab_) return;
    const int d = focusDate();
    tab_ = tab;
    select(d);
    sound::play(Sfx::Toggle);
}

void JournalScene::writeToday(App& app)
{
    if (!gate_.ready()) { pendingWrite_ = true; return; }   // after unlocking
    select(today_);
    write(app, today_);
}

void JournalScene::write(App& app, int d)
{
    if (d > today_) {
        sound::play(Sfx::Error);
        app.toast("That day hasn't happened yet");
        return;
    }
    const JournalEntry* e = journal::find(d);
    if (journal::blocked()) {   // encrypted and locked, or damaged: don't let typing get lost
        sound::play(Sfx::Error);
        app.toast("The journal can't be read, so it can't be changed");
        return;
    }
    const bool isNew = !e || (journalmath::blank(e->text) && !e->mood);
    const std::string title = d == today_ ? "How was your day?" : date::formatShort(d);
    sound::play(Sfx::Open);
    auto editor = std::make_unique<TextEditScene>(title, e ? e->text : "", TextEditScene::MultiLine, kMaxChars,
        [this, d, isNew](App& a, bool saved, const std::string& text) {
            if (!gate_.ready()) return;   // locked meanwhile (idle, sleep)
            if (!saved) return;
            const bool empty = journalmath::blank(text);
            JournalEntry* x = journal::find(d);
            if (!x) {
                if (empty) return;
                x = &journal::entryFor(d);
            }
            if (empty && !x->mood) {   // emptied, and no mood to keep: the day is unwritten again
                journal::remove(d);
            } else if (x->text != (empty ? "" : text)) {
                x->text = empty ? "" : text;
                x->modified = (long long)rtc::nowMs();
            }
            journal::save();
            refresh();
            select(d);
            body_.reset();
            JournalEntry* y = journal::find(d);
            if (isNew && y && !y->mood) pickMood(a, d);   // a new entry: how did the day feel?
        });
    if (journalProtected()) {
        // Protected: nothing written here is learned into word suggestions or
        // handwriting, and the editor closes if the journal locks itself.
        editor->setPrivacy(TextEditScene::Private);
        editor->setGuard([](const Input& in) {
            return AppVault::get(AppVault::Journal).keepAlive(in.down || in.touching || in.held);
        });
    }
    app.push(std::move(editor));
}

void JournalScene::appMenu(App& app)
{
    std::vector<std::string> labels;
    const bool prot = gate_.isProtected();
    if (prot) {
        labels = {"Change the Journal password", "!Remove password protection", "Lock now"};
    } else {
        labels = {"Protect with a password"};
    }
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Journal", labels, [this, prot](App& a, int c) {
        if (c < 0) return;
        if (!prot) { gate_.protect(a); return; }
        if (c == 0) gate_.changePassword(a);
        else if (c == 1) gate_.unprotect(a);
        else AppVault::get(AppVault::Journal).close();
    }));
}

void JournalScene::pickMood(App& app, int d)
{
    const JournalEntry* e = journal::find(d);
    sound::play(Sfx::Open);
    app.push(std::make_unique<JournalMoodScene>(d, e ? e->mood : 0, [this, d](App&, int mood) {
        if (mood < 0) return;
        JournalEntry* x = journal::find(d);
        if (!x) {
            if (!mood) return;
            x = &journal::entryFor(d);
        }
        if (!mood && journalmath::blank(x->text)) journal::remove(d);   // nothing left of it
        else x->mood = mood;
        journal::save();
        refresh();
        select(d);
    }));
}

void JournalScene::menu(App& app, int d)
{
    if (d > today_) {
        sound::play(Sfx::Error);
        app.toast("That day hasn't happened yet");
        return;
    }
    const JournalEntry* e = journal::find(d);
    enum { Edit, Mood, Delete };
    std::vector<std::string> labels;
    std::vector<int> actions;
    auto add = [&](const std::string& s, int a) { labels.push_back(s); actions.push_back(a); };
    add(e ? "Edit entry" : "Write entry", Edit);
    add(e && e->mood ? "Change mood" : "Set mood", Mood);
    if (e) add("!Delete entry", Delete);
    enum { Protection = 100 };
    add(gate_.isProtected() ? "Password protection..." : "Protect with a password...", Protection);
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(date::formatShort(d), labels, [this, d, actions](App& a, int choice) {
        if (choice < 0 || choice >= (int)actions.size()) return;
        switch (actions[choice]) {
        case Edit: write(a, d); break;
        case Mood: pickMood(a, d); break;
        case Protection: appMenu(a); break;
        default:
            a.push(std::make_unique<DialogScene>("Delete entry?",
                "Your entry for " + date::formatLong(d) + " will be removed.", "Delete", "Cancel",
                [this, d](App&, bool ok) {
                    if (!ok) return;
                    journal::remove(d);
                    journal::save();
                    refresh();
                    select(d);
                }, true));
        }
    }));
}

void JournalScene::updateMonth(App& app, const Input& in)
{
    int to = selDate_;
    if (in.repeated(KEY_DLEFT)) to = date::addDays(to, -1);
    if (in.repeated(KEY_DRIGHT)) to = date::addDays(to, 1);
    if (in.repeated(KEY_DUP)) to = date::addDays(to, -7);
    if (in.repeated(KEY_DDOWN)) to = date::addDays(to, 7);
    if (in.tappedIn(kPrevX, kNavY, kNavW, kNavH)) { to = date::addMonths(to, -1); sound::play(Sfx::Tap); }
    if (in.tappedIn(kNextX, kNavY, kNavW, kNavH)) { to = date::addMonths(to, 1); sound::play(Sfx::Tap); }
    if (to != selDate_) { selDate_ = to; return; }

    const date::Ymd m = date::unpack(selDate_);
    const int lead = date::weekday(m.y, m.m, 1), dim = date::daysInMonth(m.y, m.m);
    for (int day = 1; day <= dim; day++) {
        const int cell = lead + day - 1;
        const float x = kGridX + (cell % 7) * kCellW, y = kGridY + (cell / 7) * kCellH;
        const int d = date::pack(m.y, m.m, day);
        if (in.longPress && in.startedIn(x, y, kCellW, kCellH)) {
            in.consumeLongPress();
            selDate_ = d;
            menu(app, d);
            return;
        }
        if (in.tappedIn(x, y, kCellW, kCellH)) {
            if (d == selDate_) { write(app, d); return; }   // a second tap opens the day
            selDate_ = d;
            sound::play(Sfx::Tap);
            return;
        }
    }
    if (in.pressed(KEY_A)) write(app, selDate_);
    else if (in.pressed(KEY_Y)) menu(app, selDate_);
}

void JournalScene::update(App& app, const Input& in, float dt)
{
    const bool ready = gate_.update(app, in);
    if (ready != wasReady_) { wasReady_ = ready; refresh(); }
    if (!ready) return;
    if (pendingWrite_) { pendingWrite_ = false; writeToday(app); return; }
    if (in.pressed(KEY_SELECT)) { appMenu(app); return; }
    const bool backTap = back_.update(in);
    if (date::today() != today_) refresh();   // past midnight with the app open
    body_.update(dt);

    int tab = segmentedHit(in, kTabX, kTabY, kTabW, kTabH, 2);
    if (in.pressed(KEY_L)) tab = Entries;
    if (in.pressed(KEY_R)) tab = Month;
    if (tab >= 0 && tab != tab_) {
        setTab(tab);
        return;
    }

    held_ = in.holdingIn(kBtnX, kBtnY, kBtnW, kBtnH) ? 0 : -1;
    if (in.pressed(KEY_X) || in.tappedIn(kBtnX, kBtnY, kBtnW, kBtnH)) {
        writeToday(app);
        return;
    }
    if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
        return;
    }

    if (tab_ == Month) {
        updateMonth(app, in);
        return;
    }
    const int picked = list_.update(in, dt);
    if (picked >= 0 && picked < (int)rows_.size()) {
        write(app, rows_[picked]);
        return;
    }
    if (list_.longPressed() >= 0 && list_.longPressed() < (int)rows_.size()) {
        menu(app, rows_[list_.longPressed()]);
        return;
    }
    if (in.pressed(KEY_Y) && !rows_.empty()) menu(app, focusDate());
}

void JournalScene::drawTop(Gfx& g)
{
    if (!gate_.ready()) { gate_.drawLockedTop(g); return; }
    const int d = focusDate();
    const JournalEntry* e = journal::find(d);
    body_.follow(d);
    const u32 surface = ui(kWhite);   // under the panel's frosting: cut-outs in faces

    g.setDepth(depth::kPanel);
    drawPanel(g, 14, kPanelY, 372, kPanelH);
    g.setDepth(depth::kContent);
    g.rect(14, kPanelY + 12, 4, kPanelH - 24, e && e->mood ? journalMoodColor(e->mood) : kAccentJ);

    {   // Button prompts
        float px = 24;
        px += drawPrompt(g, px, kPromptY, "", e ? "Edit" : "Write", kInkSoft, 0.4f) + 12;
        px += drawPrompt(g, px, kPromptY, "", "Today", kInkSoft, 0.4f) + 12;
        if (d <= today_) px += drawPrompt(g, px, kPromptY, "", "Options", kInkSoft, 0.4f) + 12;
        px += drawPrompt(g, px, kPromptY, "", tab_ == Month ? "Entries" : "Month", kInkSoft, 0.4f) + 12;
        if (e) drawPrompt(g, px, kPromptY, "", "Scroll", kInkSoft, 0.4f);
    }

    // "On this day": earlier entries from the same date, at the foot of the panel.
    const std::vector<int> past = journalmath::onThisDay(journal::dates(), d);
    const float bodyBottom = past.empty() ? kPanelY + kPanelH - 6 : kOtdY - 4;
    if (!past.empty()) {
        const JournalEntry* p = journal::find(past[0]);
        g.roundRect(28, kOtdY, 346, kOtdH, 8, fade(p && p->mood ? journalMoodColor(p->mood) : kAccentJ, 0.14f));
        if (p) drawJournalMood(g, 44, kOtdY + kOtdH * 0.5f, 9, p->mood, surface);
        std::string label = "ON THIS DAY  ·  " + journalmath::agoText(journalmath::monthsBetween(past[0], d));
        if (past.size() > 1) label += "  ·  +" + std::to_string(past.size() - 1) + " more";
        g.textFit(label.c_str(), 60, kOtdY + 2, 306, 0.34f, kInkSoft);
        std::string line = p ? journalmath::firstLine(p->text) : "";
        if (line.empty()) line = p ? std::string("Felt ") + journalMoodName(p->mood) : "";
        g.textFit(line.c_str(), 60, kOtdY + 13, 306, 0.44f, kInk);
    }

    const date::Ymd ymd = date::unpack(d);
    if (e) {
        g.setDepth(depth::kHero);
        drawJournalMood(g, 50, 60, 20, e->mood, surface);
        g.textFit(date::formatLong(d).c_str(), 82, 50, 196, 0.7f, kInk);
        g.setDepth(depth::kContent);
        std::string over = rtc::weekdayName(date::weekday(ymd.y, ymd.m, ymd.d));
        if (d == today_ || d == date::addDays(today_, -1)) over = dayWord(d, today_) + "  ·  " + over;
        g.textFit(over.c_str(), 82, 36, 196, 0.42f, kInkSoft);
        if (e->mood) {
            const char* name = journalMoodName(e->mood);
            const float w = g.textWidth(name, 0.44f) + 18;
            g.roundRect(372 - w, 38, w, 20, 10, fade(journalMoodColor(e->mood), 0.22f));
            g.text(name, 372 - w * 0.5f, 40, 0.44f, kInk, Align::Center);
        }
        g.text(plural(journalmath::wordCount(e->text), "word", "words").c_str(), 372, 62, 0.4f, kInkSoft, Align::Right);
        g.rect(28, 86, 344, 1, inkA(0x22));

        float y = body_.begin(g, 24, 90, 356, bodyBottom - 90) + 2;
        if (journalmath::blank(e->text)) {
            g.text("No words today, just a mood.", 32, y, 0.48f, kInkSoft);
            y += 20;
        } else {
            y = body_.text(g, e->text, 32, y, 334, 0.5f, kInk);
        }
        body_.end(g, y + 4);
        return;
    }

    // No entry: a prompt to write, and how the journal is going.
    g.setDepth(depth::kHero);
    const char* head = d == today_ ? "How was your day?" : d < today_ ? "Nothing written" : "Not here yet";
    g.text(head, 200, 40, 0.85f, d == today_ ? lerp(kAccentJ, kInk, g_dark ? 0.6f : 0.15f) : kInkSoft, Align::Center);
    g.setDepth(depth::kContent);
    std::string sub = dayWord(d, today_);
    if (sub == "Today" || sub == "Yesterday") sub += ", " + date::formatShort(d);
    else sub = std::string(rtc::weekdayName(date::weekday(ymd.y, ymd.m, ymd.d))) + ", " + date::formatLong(d);
    g.textFit(sub.c_str(), 200, 72, 340, 0.48f, kInkSoft, Align::Center);
    const char* hint = d == today_ ? "Press  to write today's entry" : d < today_ ? "Press  to write about this day"
                                                                                       : "This day hasn't happened yet";
    g.text(hint, 200, 92, 0.42f, kInkSoft, Align::Center);

    const std::vector<int> all = journal::dates();
    const int streak = journalmath::currentStreak(all, today_);
    struct Stat { std::string value; const char* label; } stats[4] = {
        {std::to_string(streak), "day streak"},
        {std::to_string(journalmath::bestStreak(all)), "best streak"},
        {std::to_string(entriesIn(ymd.y, ymd.m)), "this month"},
        {std::to_string(all.size()), all.size() == 1 ? "entry" : "entries"},
    };
    for (int i = 0; i < 4; i++) {
        const float cx = 30 + 340 * (i + 0.5f) / 4;
        g.text(stats[i].value.c_str(), cx, 122, 0.9f, i == 0 && streak ? lerp(kAccentJ, kInk, g_dark ? 0.5f : 0.0f) : kInk,
               Align::Center);
        g.text(stats[i].label, cx, 154, 0.4f, kInkSoft, Align::Center);
    }
}

void JournalScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    if (!gate_.ready()) { gate_.drawLockedBottom(g); return; }
    const std::vector<int> all = journal::dates();
    const int streak = journalmath::currentStreak(all, today_);
    char head[64];
    if (streak) snprintf(head, sizeof head, "%d-day streak", streak);
    else snprintf(head, sizeof head, "%d %s", (int)all.size(), all.size() == 1 ? "entry" : "entries");
    g.textFit(head, kBackRight + 6, 12, kTabX - kBackRight - 12, 0.48f, streak ? kInk : kInkSoft);
    static const char* const kTabs[] = {"Entries", "Month"};
    drawSegmented(g, kTabX, kTabY, kTabW, kTabH, kTabs, 2, tab_, kAccentJ);

    const bool todayWritten = journal::find(today_) != nullptr;
    drawButton(g, kBtnX, kBtnY, kBtnW, kBtnH, todayWritten ? "Edit today's entry" : "+  Write today", held_ == 0, kAccentJ);

    if (tab_ == Month) {
        const date::Ymd m = date::unpack(selDate_);
        char title[32];
        snprintf(title, sizeof title, "%s %d", rtc::monthName(m.m - 1), m.y);
        g.text(title, 160, kNavY + 2, 0.58f, kInk, Align::Center);
        drawChip(g, kPrevX, kNavY, kNavW, kNavH, "<", false, false, kAccentJ);
        drawChip(g, kNextX, kNavY, kNavW, kNavH, ">", false, false, kAccentJ);
        for (int c = 0; c < 7; c++)
            g.text(std::string(1, kDow[c]).c_str(), kGridX + c * kCellW + kCellW * 0.5f, kGridY - 14, 0.36f, kInkSoft,
                   Align::Center);
        // This month's moods (-1: no entry), looked up once.
        int moods[32];
        std::fill(moods, moods + 32, -1);
        for (const JournalEntry& e : journal::all())
            if (e.date / 100 == m.y * 100 + m.m) moods[e.date % 100] = e.mood;
        const int lead = date::weekday(m.y, m.m, 1), dim = date::daysInMonth(m.y, m.m);
        for (int day = 1; day <= dim; day++) {
            const int cell = lead + day - 1;
            const float x = kGridX + (cell % 7) * kCellW, y = kGridY + (cell / 7) * kCellH;
            const int d = date::pack(m.y, m.m, day);
            const bool has = moods[day] >= 0, sel = d == selDate_;
            const u32 fill = has ? (moods[day] ? journalMoodColor(moods[day]) : kAccentJ) : 0;
            if (sel) g.roundRect(x + 1, y, kCellW - 2, kCellH, 7, kAccentJ);
            if (has) g.roundRect(x + 3, y + 2, kCellW - 6, kCellH - 4, 5, fill);
            else if (sel) g.roundRect(x + 3, y + 2, kCellW - 6, kCellH - 4, 5, ui(kWhite));
            char n[4];
            snprintf(n, sizeof n, "%d", day);
            const u32 ink = has ? kWhite : (d > today_ ? fade(kInkSoft, 0.5f) : kInk);
            g.text(n, x + kCellW * 0.5f, y + (kCellH - g.lineHeight(0.4f)) * 0.5f, 0.4f, ink, Align::Center);
            if (d == today_) g.rect(x + 14, y + kCellH - 4, kCellW - 28, 2, has ? kWhite : kAccentJ);
        }
        return;
    }

    if (rows_.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No entries yet", "Tap + Write today to start");
        return;
    }
    const int pressed = list_.pressedRow();
    list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        const int d = rows_[i];
        const JournalEntry* e = journal::find(d);
        const u32 bg = sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90)));
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 10, bg);
        g.roundRect(x + 2, y + 6, 3, h - 12, 1.5f, e && e->mood ? journalMoodColor(e->mood) : fade(kAccentJ, e ? 1.0f : 0.4f));

        const date::Ymd ymd = date::unpack(d);
        char num[4];
        snprintf(num, sizeof num, "%d", ymd.d);
        g.text(num, x + 26, y + 2, 0.62f, e ? kInk : kInkSoft, Align::Center);
        g.text(date::monthShort(ymd.m), x + 26, y + 23, 0.34f, kInkSoft, Align::Center);

        float tx = x + 48;
        if (e && e->mood) {
            drawJournalMood(g, tx + 9, y + h * 0.5f, 9, e->mood, withAlpha(bg, 0xFF));
            tx += 24;
        }
        const float tw = x + w - 14 - tx;
        std::string line, sub = dayWord(d, today_);
        if (!e) {
            line = "How was your day?";
            sub += "  ·  tap again to write";
        } else {
            line = journalmath::firstLine(e->text);
            if (line.empty()) line = std::string("Felt ") + journalMoodName(e->mood);
            sub += "  ·  " + plural(journalmath::wordCount(e->text), "word", "words");
            if (ymd.y != date::unpack(today_).y) sub += "  ·  " + std::to_string(ymd.y);
        }
        g.textFit(line.c_str(), tx, y + 3, tw, 0.5f, e ? kInk : lerp(kAccentJ, kInk, g_dark ? 0.6f : 0.1f));
        g.textFit(sub.c_str(), tx, y + 21, tw, 0.4f, kInkSoft);
    });
}

// ======================================================== JournalMoodScene

namespace {
constexpr float kSheetY = 54;
constexpr float kFaceY = 104, kFaceH = 78, kFaceX = 8, kFaceGap = 4;
constexpr float kFaceW = (304 - kFaceGap * 4) / 5;
constexpr float kChoiceY = 196, kChoiceH = 32;
constexpr float kNoneX = 8, kCancelX = 164, kChoiceW = 148;
float faceX(int i) { return kFaceX + i * (kFaceW + kFaceGap); }
} // namespace

JournalMoodScene::JournalMoodScene(int date, int current, Callback onPick)
    : date_(date), current_(current), onPick_(std::move(onPick)) {}

void JournalMoodScene::close(App& app, int mood)
{
    if (closed_) return;
    closed_ = true;
    sound::play(mood >= 0 ? Sfx::Toggle : Sfx::Close);
    app.pop();
    if (onPick_) onPick_(app, mood);
}

void JournalMoodScene::update(App& app, const Input& in, float)
{
    held_ = -1;
    for (int i = 0; i < journal::kMoods; i++)
        if (in.holdingIn(faceX(i), kFaceY, kFaceW, kFaceH)) held_ = i;
    if (in.holdingIn(kNoneX, kChoiceY, kChoiceW, kChoiceH)) held_ = 5;
    if (in.holdingIn(kCancelX, kChoiceY, kChoiceW, kChoiceH)) held_ = 6;

    for (int i = 0; i < journal::kMoods; i++)
        if (in.tappedIn(faceX(i), kFaceY, kFaceW, kFaceH)) { close(app, i + 1); return; }
    if (in.tappedIn(kNoneX, kChoiceY, kChoiceW, kChoiceH)) { close(app, 0); return; }
    if (in.pressed(KEY_B) || in.tappedIn(kCancelX, kChoiceY, kChoiceW, kChoiceH) || in.tappedIn(0, 0, 320, kSheetY))
        close(app, -1);
}

void JournalMoodScene::drawBottom(Gfx& g)
{
    g.roundRect(0, kSheetY + 2, 320, 240 - kSheetY + 16, 16, kShadow);
    g.roundRectV(0, kSheetY, 320, 240 - kSheetY + 16, 16, ui(hex(0xFFFFFF, 0xF6)), ui(hex(0xEEF3F8, 0xF6)));
    g.text("How did the day feel?", 160, kSheetY + 10, 0.56f, kInk, Align::Center);
    g.text(date::formatLong(date_).c_str(), 160, kSheetY + 30, 0.4f, kInkSoft, Align::Center);
    for (int i = 0; i < journal::kMoods; i++) {
        const int mood = i + 1;
        const float x = faceX(i);
        const bool on = mood == current_;
        focus::add(x, kFaceY, kFaceW, kFaceH);
        const u32 bg = held_ == i ? ui(hex(0xDCE6EF)) : on ? lerp(ui(kWhite), journalMoodColor(mood), 0.22f) : ui(kWhite);
        if (on) g.roundRect(x - 2, kFaceY - 2, kFaceW + 4, kFaceH + 4, 12, journalMoodColor(mood));
        g.roundRect(x, kFaceY, kFaceW, kFaceH, 10, bg);
        drawJournalMood(g, x + kFaceW * 0.5f, kFaceY + 30, 19, mood, bg);
        g.text(journalMoodName(mood), x + kFaceW * 0.5f, kFaceY + 56, 0.42f, kInk, Align::Center);
    }
    drawChip(g, kNoneX, kChoiceY, kChoiceW, kChoiceH, "No mood", current_ == 0, held_ == 5, kAccentJ);
    drawChip(g, kCancelX, kChoiceY, kChoiceW, kChoiceH, "Cancel", false, held_ == 6, kAccentJ);
}
