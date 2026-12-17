#include "apps/HabitsScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "apps/DataStores.hpp"
#include "apps/TrackerMath.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

uint32_t habitColor(int i)
{
    static const u32 k[kHabitColors] = {hex(0x4A5BD8), hex(0x23A257), hex(0xF0761C), hex(0xD1418F),
                                        hex(0x12A194), hex(0xDB4343), hex(0xD39B0B), hex(0x7D4ED3)};
    return k[((i % kHabitColors) + kHabitColors) % kHabitColors];
}

namespace {
const u32 kAccentHabit = hex(0x4A5BD8);
const char kDow[] = "SMTWTFS";
constexpr float kListY = 38, kListH = 160, kRowH = 40;
constexpr float kAddX = 8, kAddY = 204, kAddW = 304, kAddH = 30;
// Check targets at the right of each row (screen x): today, then yesterday.
constexpr float kTodayX = 256, kTodayW = 58;
constexpr float kYestX = 214, kYestW = 42;

long todayNumber() { return tracker::dayNumber(date::today()); }

std::string goalText(int perWeek)
{
    if (perWeek <= 0) return "Every day";
    if (perWeek == 1) return "Once a week";
    return std::to_string(perWeek) + " times a week";
}

// First day the habit counts from: when it was made, or an earlier check.
long startDay(const Habit& h)
{
    long s = h.created ? tracker::dayNumber(h.created) : (h.days.empty() ? 0 : h.days.front());
    if (!h.days.empty()) s = std::min(s, h.days.front());
    return s;
}

void drawCheck(Gfx& g, float x, float y, float w, float h, bool on, u32 color, const char* label)
{
    if (on) {
        g.roundRectV(x, y, w, h, 8, lerp(color, kWhite, 0.2f), color);
        const float s = std::min(w, h) * 0.62f, cx = x + w * 0.5f, cy = y + h * 0.5f;
        g.line(cx - s * 0.42f, cy + s * 0.02f, cx - s * 0.12f, cy + s * 0.32f, 2.8f, kWhite);
        g.line(cx - s * 0.12f, cy + s * 0.32f, cx + s * 0.44f, cy - s * 0.3f, 2.8f, kWhite);
    } else {
        g.roundRect(x, y, w, h, 8, fade(color, 0.55f));
        g.roundRect(x + 2, y + 2, w - 4, h - 4, 6.5f, ui(hex(0xFFFFFF)));
        if (label) g.text(label, x + w * 0.5f, y + (h - g.lineHeight(0.4f)) * 0.5f, 0.4f, kInkSoft, Align::Center);
    }
}

// The selected habit on the top screen: streaks and a month heat map.
void drawHabitTop(Gfx& g, const Habit& h, long today, int monthsBack)
{
    const u32 color = habitColor(h.color);
    const bool weekly = h.perWeek > 0;
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    g.rect(14, 40, 4, 180, color);

    // Left: name, goal, streaks.
    g.textFit(h.name.empty() ? "Untitled habit" : h.name.c_str(), 28, 36, 166, 0.62f, h.name.empty() ? kInkSoft : kInk);
    g.text(goalText(h.perWeek).c_str(), 28, 60, 0.42f, kInkSoft);

    const int streak = tracker::currentStreak(h.days, h.perWeek, today);
    char buf[48];
    snprintf(buf, sizeof buf, "%d", streak);
    g.setDepth(depth::kHero);
    g.text(buf, 106, 76, 2.1f, streak ? lerp(color, kInk, g_dark ? 0.0f : 0.15f) : kInkSoft, Align::Center);
    g.setDepth(depth::kContent);
    g.text(weekly ? "week streak" : "day streak", 106, 142, 0.48f, kInkSoft, Align::Center);

    struct Stat { const char* label; std::string value; } stats[3];
    const int best = tracker::bestStreak(h.days, h.perWeek);
    stats[0] = {"Best streak", std::to_string(best) + (weekly ? (best == 1 ? " week" : " weeks") : (best == 1 ? " day" : " days"))};
    stats[1] = {"Last 30 days",
                std::to_string(tracker::completionPercent(h.days, h.perWeek, startDay(h), today)) + "%"};
    if (weekly) {
        snprintf(buf, sizeof buf, "%d of %d", tracker::countIn(h.days, tracker::weekStart(today), today), h.perWeek);
        stats[2] = {"This week", buf};
    } else {
        stats[2] = {"All time", std::to_string(h.days.size()) + (h.days.size() == 1 ? " day" : " days")};
    }
    for (int i = 0; i < 3; i++) {
        const float y = 166 + i * 19;
        g.text(stats[i].label, 28, y, 0.42f, kInkSoft);
        g.text(stats[i].value.c_str(), 190, y, 0.45f, kInk, Align::Right);
    }

    // Right: the month, calendar style.
    const date::Ymd t = date::unpack(tracker::fromDayNumber(today));
    const int first = date::addMonths(date::pack(t.y, t.m, 1), -monthsBack);
    const date::Ymd m = date::unpack(first);
    const long firstDay = tracker::dayNumber(first);
    const int lead = date::weekday(m.y, m.m, 1), dim = date::daysInMonth(m.y, m.m);
    const long start = startDay(h);
    constexpr float gx = 206, gy = 78, cw = 24, ch = 21;

    g.setDepth(depth::kPanel);
    g.roundRect(gx - 6, 32, cw * 7 + 12, 196, 10, ui(hex(0xFFFFFF, 0x50)));
    g.setDepth(depth::kContent);
    snprintf(buf, sizeof buf, "%s %d", rtc::monthName(m.m - 1), m.y);
    g.text(buf, gx + cw * 3.5f, 38, 0.5f, kInk, Align::Center);
    g.text("", gx + 2, 38, 0.5f, kInkSoft);
    if (monthsBack > 0) g.text("", gx + cw * 7 - 2, 38, 0.5f, kInkSoft, Align::Right);
    for (int c = 0; c < 7; c++)
        g.text(std::string(1, kDow[c]).c_str(), gx + c * cw + cw * 0.5f, gy - 16, 0.38f, kInkSoft, Align::Center);
    for (int d = 1; d <= dim; d++) {
        const int cell = lead + d - 1;
        const float x = gx + (cell % 7) * cw, y = gy + (cell / 7) * ch;
        const long day = firstDay + d - 1;
        const bool done = tracker::has(h.days, day);
        const bool counted = day >= start && day <= today;
        if (done) g.roundRect(x + 1, y + 1, cw - 2, ch - 2, 5, color);
        else if (counted) g.roundRect(x + 1, y + 1, cw - 2, ch - 2, 5, fade(color, 0.14f));
        snprintf(buf, sizeof buf, "%d", d);
        const u32 ink = done ? kWhite : (day > today ? fade(kInkSoft, 0.5f) : (counted ? kInk : kInkSoft));
        g.text(buf, x + cw * 0.5f, y + (ch - g.lineHeight(0.38f)) * 0.5f, 0.38f, ink, Align::Center);
        if (day == today) g.rect(x + 6, y + ch - 3, cw - 12, 2, done ? kWhite : color);
    }
    const int doneInMonth = tracker::countIn(h.days, firstDay, firstDay + dim - 1);
    snprintf(buf, sizeof buf, "%d %s this month", doneInMonth, doneInMonth == 1 ? "day" : "days");
    g.text(buf, gx + cw * 3.5f, 208, 0.4f, kInkSoft, Align::Center);
}
} // namespace

// ============================================================== HabitsScene

HabitsScene::HabitsScene() : today_(todayNumber())
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(kRowH);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);   // the Circle Pad pages the heat map
    list_.setCount(count());
}

int HabitsScene::count() { return (int)habits::all().size(); }

void HabitsScene::toggle(int index, long day)
{
    auto& v = habits::all();
    if (index < 0 || index >= (int)v.size()) return;
    tracker::toggle(v[index].days, day);
    habits::save();
    sound::play(tracker::has(v[index].days, day) ? Sfx::Success : Sfx::Toggle);
}

void HabitsScene::move(int index, int by)
{
    auto& v = habits::all();
    const int to = index + by;
    if (index < 0 || to < 0 || index >= (int)v.size() || to >= (int)v.size()) return;
    std::swap(v[index], v[to]);
    habits::save();
    list_.setSelected(to);
    sound::play(Sfx::Tap);
}

void HabitsScene::newHabit(App& app)
{
    Habit h;
    h.id = habits::newId();
    h.created = date::today();
    h.color = count() % kHabitColors;
    habits::all().push_back(h);
    list_.setCount(count());
    list_.setSelected(count() - 1);
    sound::play(Sfx::Open);
    app.push(std::make_unique<HabitEditScene>(h.id, true));
}

void HabitsScene::menu(App& app, int index)
{
    const auto& v = habits::all();
    if (index < 0 || index >= (int)v.size()) return;
    const Habit& h = v[index];
    const int id = h.id;
    enum { Today, Yesterday, Edit, Up, Down, Delete };
    std::vector<std::string> labels;
    std::vector<int> actions;
    auto add = [&](const std::string& s, int a) { labels.push_back(s); actions.push_back(a); };
    add(tracker::has(h.days, today_) ? "Not done today" : "Done today", Today);
    add(tracker::has(h.days, today_ - 1) ? "Not done yesterday" : "Done yesterday", Yesterday);
    add("Edit", Edit);
    if (index > 0) add("Move up", Up);
    if (index + 1 < (int)v.size()) add("Move down", Down);
    add("!Delete", Delete);
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(h.name.empty() ? "Habit" : h.name, labels,
        [this, id, actions](App& a, int choice) {
            if (choice < 0 || choice >= (int)actions.size()) return;
            auto& w = habits::all();
            int idx = -1;
            for (int i = 0; i < (int)w.size(); i++) if (w[i].id == id) idx = i;
            if (idx < 0) return;
            switch (actions[choice]) {
            case Today: toggle(idx, today_); break;
            case Yesterday: toggle(idx, today_ - 1); break;
            case Edit: a.push(std::make_unique<HabitEditScene>(id, false)); break;
            case Up: move(idx, -1); break;
            case Down: move(idx, 1); break;
            default:
                a.push(std::make_unique<DialogScene>("Delete habit?",
                    "\"" + w[idx].name + "\" and its history will be removed.", "Delete", "Cancel",
                    [this, id](App&, bool ok) {
                        if (!ok) return;
                        auto& x = habits::all();
                        x.erase(std::remove_if(x.begin(), x.end(), [id](const Habit& k) { return k.id == id; }), x.end());
                        habits::save();
                        list_.setCount(count());
                    }, true));
            }
        }));
}

void HabitsScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    today_ = todayNumber();   // rolls over at midnight with the app open

    // A tap on a row's check toggles that day instead of selecting.
    auto zone = [](float x) { return x >= kTodayX && x < kTodayX + kTodayW ? 0 : (x >= kYestX && x < kTodayX ? 1 : -1); };
    int checkRow = -1, checkZone = -1;
    if (in.tap && zone(in.startX) >= 0 && zone(in.startX) == zone(in.x)) {
        const int r = list_.rowAt(in.startX, in.startY);
        if (r >= 0 && r == list_.rowAt(in.x, in.y)) { checkRow = r; checkZone = zone(in.x); }
    }
    // A doesn't open here (it checks today off, below); a double tap does.
    const int picked = list_.update(in, dt, ListView::kBoth, false);
    if (checkRow >= 0) {
        list_.setSelected(checkRow, false);
        toggle(checkRow, checkZone == 0 ? today_ : today_ - 1);
        return;
    }
    if (picked >= 0 && picked < count()) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<HabitEditScene>(habits::all()[picked].id, false));
        return;
    }
    if (list_.longPressed() >= 0 && list_.longPressed() < count()) {
        menu(app, list_.longPressed());
        return;
    }
    const int sel = count() ? std::min(list_.selected(), count() - 1) : -1;
    if (in.pressed(KEY_Y) && sel >= 0) {
        menu(app, sel);
        return;
    }
    if (in.pressed(KEY_A) && sel >= 0) toggle(sel, today_);   // as the hint at the top says

    if (in.repeated(KEY_L | KEY_CPAD_LEFT)) { month_++; sound::play(Sfx::Tap); }
    if (in.repeated(KEY_R | KEY_CPAD_RIGHT) && month_ > 0) { month_--; sound::play(Sfx::Tap); }

    held_ = in.holdingIn(kAddX, kAddY, kAddW, kAddH) ? 0 : -1;
    if (in.pressed(KEY_X) || in.tappedIn(kAddX, kAddY, kAddW, kAddH)) {
        newHabit(app);
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void HabitsScene::drawTop(Gfx& g)
{
    const auto& v = habits::all();
    if (v.empty()) {
        g.setDepth(depth::kPanel);
        drawPanel(g, 14, 28, 372, 204);
        g.setDepth(depth::kContent);
        drawIcon(g, IconId::Habits, 200, 100, 44, kAccentHabit, ui(kWhite));   // the panel's surface
        g.text("Build a habit, one day at a time", 200, 140, 0.55f, kInk, Align::Center);
        g.text("Check it off each day and watch the streak grow", 200, 164, 0.45f, kInkSoft, Align::Center);
        g.text("Press  or tap + New habit", 200, 196, 0.45f, kInkSoft, Align::Center);
        return;
    }
    drawHabitTop(g, v[std::min(list_.selected(), (int)v.size() - 1)], today_, month_);
}

void HabitsScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const auto& v = habits::all();
    int doneToday = 0;
    for (const Habit& h : v) doneToday += tracker::has(h.days, today_) ? 1 : 0;
    char head[48];
    // With habits listed the line is shared with the button hint, so it
    // drops the date (the top screen's month marks today).
    if (v.empty()) snprintf(head, sizeof head, "%s", date::formatShort(tracker::fromDayNumber(today_)).c_str());
    else snprintf(head, sizeof head, "%d of %d done today", doneToday, (int)v.size());
    float headW = 314 - kBackRight - 8;
    if (!v.empty()) {   // A checks today off here instead of opening: say so
        const char* hint = "\uE000 Done today  \uE003 Options";
        const float hw = g.textWidth(hint, 0.4f);
        g.text(hint, 314, 13, 0.4f, kInkSoft, Align::Right);
        headW -= hw + 8;
    }
    g.textFit(head, kBackRight + 8, 12, headW, 0.5f, kInkSoft);

    if (v.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No habits yet", "Tap + New habit to start one");
    } else {
        const int pressed = list_.pressedRow();
        const char yLetter[2] = {kDow[tracker::weekdayOfDay(today_ - 1)], 0};
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const Habit& hb = v[i];
            const u32 color = habitColor(hb.color);
            g.roundRect(x + 2, y + 2, w - 10, h - 4, 10,
                        sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90))));
            g.roundRect(x + 2, y + 6, 3, h - 12, 1.5f, color);

            const bool today = tracker::has(hb.days, today_), yesterday = tracker::has(hb.days, today_ - 1);
            drawCheck(g, kTodayX + 2, y + 4, kTodayW - 12, h - 8, today, color, nullptr);
            drawCheck(g, kYestX + 8, y + 8, kYestW - 14, h - 16, yesterday, fade(color, 0.75f), yLetter);

            const int streak = tracker::currentStreak(hb.days, hb.perWeek, today_);
            char sub[64];
            if (hb.perWeek > 0) {
                const int n = tracker::countIn(hb.days, tracker::weekStart(today_), today_);
                if (streak) snprintf(sub, sizeof sub, "%d of %d this week  ·  %d-week streak", n, hb.perWeek, streak);
                else snprintf(sub, sizeof sub, "%d of %d this week", n, hb.perWeek);
            } else if (streak) {
                snprintf(sub, sizeof sub, "%d-day streak", streak);
            } else {
                snprintf(sub, sizeof sub, today ? "Done today" : "Not done yet today");
            }
            g.clip(x + 10, y, kYestX - x - 12, h);
            g.textFit(hb.name.empty() ? "Untitled" : hb.name.c_str(), x + 14, y + 3, kYestX - x - 18, 0.52f, kInk);
            g.textFit(sub, x + 14, y + 21, kYestX - x - 18, 0.4f, streak ? lerp(color, kInk, 0.35f) : kInkSoft);
            g.unclip();
        });
    }
    drawButton(g, kAddX, kAddY, kAddW, kAddH, "+  New habit", held_ == 0, kAccentHabit);
}

// =========================================================== HabitEditScene

namespace {
constexpr float kFX = 8, kFW = 304;
constexpr float kNameY = 6, kNameH = 36;
constexpr float kGoalY = 62, kGoalH = 28, kDailyW = 70;
constexpr float kColY = 134, kColH = 26, kColX = 70, kColStep = 30;
constexpr float kEBtnY = 202, kEBtnH = 32;

float goalChipX(int n) { return n == 0 ? kFX : kFX + kDailyW + 4 + (n - 1) * ((kFW - kDailyW - 4) / 6); }
float goalChipW(int n) { return n == 0 ? kDailyW : (kFW - kDailyW - 4) / 6 - 4; }
} // namespace

HabitEditScene::HabitEditScene(int id, bool isNew) : id_(id), isNew_(isNew) {}

void HabitEditScene::editName(App& app)
{
    Habit* h = habits::find(id_);
    if (!h) return;
    const int id = id_;
    const bool firstAsk = isNew_ && !asked_;
    if (!firstAsk) sound::play(Sfx::Open);   // the first ask follows the list's Open
    asked_ = true;
    app.push(std::make_unique<TextEditScene>("Habit", h->name, TextEditScene::SingleLine, 60,
        [this, id, firstAsk](App&, bool saved, const std::string& text) {
            Habit* x = habits::find(id);
            if (!x) return;
            if (saved && !text.empty()) x->name = text;
            else if (firstAsk && x->name.empty()) abandon_ = true;
        }));
}

void HabitEditScene::close(App& app)
{
    Habit* h = habits::find(id_);
    if (h && isNew_ && h->name.empty()) {   // abandoned new habit
        auto& v = habits::all();
        const int id = id_;
        v.erase(std::remove_if(v.begin(), v.end(), [id](const Habit& x) { return x.id == id; }), v.end());
    } else {
        habits::save();
    }
    sound::play(Sfx::Close);
    app.pop();
}

void HabitEditScene::update(App& app, const Input& in, float)
{
    Habit* h = habits::find(id_);
    if (!h) { app.pop(); return; }
    if (abandon_) { close(app); return; }
    if (isNew_ && !asked_) { editName(app); return; }
    const int id = id_;

    held_ = -1;
    if (in.holdingIn(kFX, kNameY, kFW, kNameH)) held_ = 0;
    if (in.holdingIn(8, kEBtnY, 96, kEBtnH)) held_ = 2;
    if (in.holdingIn(216, kEBtnY, 96, kEBtnH)) held_ = 3;

    if (in.tappedIn(kFX, kNameY, kFW, kNameH) || in.pressed(KEY_X)) {
        editName(app);
        return;
    }
    for (int n = 0; n <= 6; n++)
        if (in.tappedIn(goalChipX(n), kGoalY, goalChipW(n), kGoalH)) { h->perWeek = n; sound::play(Sfx::Toggle); }
    if (in.pressed(KEY_L)) { h->perWeek = (h->perWeek + 6) % 7; sound::play(Sfx::Toggle); }
    if (in.pressed(KEY_R)) { h->perWeek = (h->perWeek + 1) % 7; sound::play(Sfx::Toggle); }
    for (int k = 0; k < kHabitColors; k++)
        if (in.tappedIn(kColX + k * kColStep, kColY, kColStep - 2, kColH)) { h->color = k; sound::play(Sfx::Tap); }

    if (!isNew_ && (in.pressed(KEY_Y) || in.tappedIn(8, kEBtnY, 96, kEBtnH))) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<DialogScene>("Delete habit?", "\"" + h->name + "\" and its history will be removed.",
            "Delete", "Cancel", [id](App& a, bool ok) {
                if (!ok) return;
                auto& v = habits::all();
                v.erase(std::remove_if(v.begin(), v.end(), [id](const Habit& x) { return x.id == id; }), v.end());
                habits::save();
                a.pop();
            }, true));
        return;
    }
    if (in.pressed(KEY_A | KEY_B) || in.tappedIn(216, kEBtnY, 96, kEBtnH)) close(app);
}

void HabitEditScene::drawTop(Gfx& g)
{
    const Habit* h = habits::find(id_);
    if (h) drawHabitTop(g, *h, todayNumber(), 0);
}

void HabitEditScene::drawBottom(Gfx& g)
{
    const Habit* h = habits::find(id_);
    if (!h) return;
    const u32 accent = habitColor(h->color);

    focus::add(kFX, kNameY, kFW, kNameH);
    g.roundRect(kFX, kNameY, kFW, kNameH, 10, held_ == 0 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    g.text("HABIT", kFX + 10, kNameY + 2, 0.38f, kInkSoft);
    g.textFit(h->name.empty() ? "Tap to name it" : h->name.c_str(), kFX + 10, kNameY + 15, kFW - 20, 0.52f,
              h->name.empty() ? fade(kInkSoft, 0.7f) : kInk);

    g.text("GOAL", kFX + 2, kGoalY - 13, 0.35f, kInkSoft);
    g.text("or times a week", goalChipX(1) + 2, kGoalY - 13, 0.35f, kInkSoft);
    for (int n = 0; n <= 6; n++) {
        char label[8];
        if (n == 0) snprintf(label, sizeof label, "Daily");
        else snprintf(label, sizeof label, "%d", n);
        drawChip(g, goalChipX(n), kGoalY, goalChipW(n), kGoalH, label, h->perWeek == n, false, accent);
    }
    g.text(goalText(h->perWeek).c_str(), 160, kGoalY + kGoalH + 8, 0.45f, kInkSoft, Align::Center);

    g.text("COLOR", kFX + 2, kColY + 6, 0.4f, kInkSoft);
    for (int k = 0; k < kHabitColors; k++) {
        const float x = kColX + k * kColStep;
        const float cx = x + (kColStep - 2) * 0.5f, cy = kColY + kColH * 0.5f;
        focus::add(x, kColY, kColStep - 2, kColH);
        if (k == h->color) g.circle(cx, cy, 12, fade(habitColor(k), 0.35f));
        g.circle(cx, cy, 8, habitColor(k));
    }
    g.text("  goal   Check days off in the list", 160, 172, 0.38f, kInkSoft, Align::Center);

    if (!isNew_) drawButton(g, 8, kEBtnY, 96, kEBtnH, "Delete", held_ == 2, kDanger);
    drawButton(g, 216, kEBtnY, 96, kEBtnH, "Done", held_ == 3, accent);
}
