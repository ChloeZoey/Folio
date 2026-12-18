#include "apps/CountdownsScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>

#include "apps/DataStores.hpp"
#include "apps/TrackerMath.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DatePickerScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

uint32_t countdownColor(int i)
{
    static const u32 k[kCountdownColors] = {hex(0xD1418F), hex(0xDB4343), hex(0xF0761C), hex(0xD39B0B),
                                            hex(0x23A257), hex(0x12A194), hex(0x2B72D2), hex(0x7D4ED3)};
    return k[((i % kCountdownColors) + kCountdownColors) % kCountdownColors];
}

namespace {
const u32 kAccentCd = hex(0xD1418F);
constexpr float kListY = 38, kListH = 160, kRowH = 40;
constexpr float kAddX = 8, kAddY = 204, kAddW = 304, kAddH = 30;

struct Now { int today; int minute; };

Now now()
{
    const LocalTime t = rtc::now();
    return {date::pack(t.year, t.month + 1, t.day), t.hour * 60 + t.minute};
}

// Where a countdown stands right now.
struct When {
    int target;          // packed date of the (next) occurrence
    long days;           // calendar days from today to target (negative: past)
    long long minutes;   // minutes from now to its time (midnight if it has none)
    bool upcoming;
};

When whenOf(const Countdown& c, const Now& n)
{
    When w;
    w.target = c.yearly ? tracker::nextYearly(c.date, n.today) : c.date;
    w.days = date::diffDays(n.today, w.target);
    w.minutes = tracker::minutesBetween(n.today, n.minute, w.target, c.hasTime ? c.time : 0);
    // A day without a time is "today" all day long; so is a birthday.
    w.upcoming = w.days > 0 || (w.days == 0 && (!c.hasTime || c.yearly || w.minutes >= 0));
    return w;
}

std::string plural(long long n, const char* one, const char* many)
{
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

// The big number and the words under it on the card.
struct Readout { std::string big, unit; };

Readout readout(const Countdown& c, const When& w)
{
    if (w.upcoming && w.days == 0 && (!c.hasTime || w.minutes <= 0)) return {"Today", c.yearly ? "Happy day!" : "It's today"};
    // Under two days: hours and minutes (to midnight, for a day with no time).
    // Past days without a time just count days.
    const long long m = w.minutes < 0 ? -w.minutes : w.minutes;
    if (m < 2 * 1440 && (w.upcoming || c.hasTime)) {
        const char* dir = w.minutes > 0 ? " to go" : " ago";
        if (m >= 60) {
            std::string unit = (m / 60 == 1 ? "hour" : "hours");
            if (m % 60) unit += ", " + plural(m % 60, "minute", "minutes");
            return {std::to_string(m / 60), unit + dir};
        }
        return {std::to_string(m), std::string(m == 1 ? "minute" : "minutes") + dir};
    }
    const long d = w.days < 0 ? -w.days : w.days;
    return {std::to_string(d), std::string(d == 1 ? "day" : "days") + (w.upcoming ? " to go" : " since")};
}

std::string timeText(int minutes)
{
    char buf[16];
    rtc::formatHM(buf, sizeof buf, minutes / 60, minutes % 60, settings().use24h);
    return buf;
}

// "Saturday, January 9, 2027 at 9:00 AM"
std::string whenText(const Countdown& c, int target)
{
    const date::Ymd y = date::unpack(target);
    std::string s = std::string(rtc::weekdayName(date::weekday(y.y, y.m, y.d))) + ", " + date::formatLong(target);
    if (c.hasTime) s += " at " + timeText(c.time);
    return s;
}

// The selected countdown as a big card (also the editor's preview).
void drawHero(Gfx& g, const Countdown& c)
{
    const Now n = now();
    const When w = whenOf(c, n);
    const u32 color = countdownColor(c.color);

    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    g.rect(14, 40, 4, 180, color);
    g.textFit(c.title.empty() ? "Untitled" : c.title.c_str(), 200, 40, 348, 0.72f, c.title.empty() ? kInkSoft : kInk, Align::Center);

    // The number floats in front of the card.
    const Readout r = readout(c, w);
    const float bigScale = r.big.size() > 5 ? 1.7f : 2.4f;
    g.setDepth(depth::kHero);
    const float bigY = 116 - g.lineHeight(bigScale) * 0.5f;
    g.text(r.big.c_str(), 200, bigY, bigScale, lerp(color, kInk, g_dark ? 0.0f : 0.2f), Align::Center);
    g.setDepth(depth::kContent);
    g.text(r.unit.c_str(), 200, 150, 0.55f, kInkSoft, Align::Center);

    // Weeks / months breakdown, as chips.
    std::vector<std::string> parts;
    const long d = w.days < 0 ? -w.days : w.days;
    if (d >= 7) {
        std::string s = plural(d / 7, "week", "weeks");
        if (d % 7) s += ", " + plural(d % 7, "day", "days");
        parts.push_back(s);
    }
    const tracker::Span sp = tracker::calendarSpan(n.today, w.target);
    if (sp.years || sp.months) {
        std::string s;
        if (sp.years) s = plural(sp.years, "year", "years");
        if (sp.months) s += (s.empty() ? "" : ", ") + plural(sp.months, "month", "months");
        if (sp.days) s += ", " + plural(sp.days, "day", "days");
        parts.push_back(s);
    }
    if (c.yearly) {
        const int since = date::unpack(c.date).y, years = date::unpack(w.target).y - since;
        parts.push_back(years > 0 ? tracker::ordinal(years) + "  ·  since " + std::to_string(since) : "Every year");
    }
    float total = 0;
    for (const std::string& p : parts) total += g.textWidth(p.c_str(), 0.42f) + 18 + 6;
    if (total > 356 && parts.size() > 1) {   // too wide: drop the weeks
        total -= g.textWidth(parts[0].c_str(), 0.42f) + 18 + 6;
        parts.erase(parts.begin());
    }
    float x = 200 - (total - 6) * 0.5f;
    for (const std::string& p : parts) {
        const float cw = g.textWidth(p.c_str(), 0.42f) + 18;
        g.roundRect(x, 176, cw, 20, 10, fade(color, 0.16f));
        g.text(p.c_str(), x + 9, 178, 0.42f, lerp(color, kInk, 0.45f));
        x += cw + 6;
    }
    g.text(whenText(c, w.target).c_str(), 200, 206, 0.45f, kInkSoft, Align::Center);
}
} // namespace

// ========================================================== CountdownsScene

CountdownsScene::CountdownsScene()
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(kRowH);
    list_.setSelectFirst(true);
    refresh();
}

int CountdownsScene::selectedId() const
{
    if (rows_.empty()) return -1;
    return rows_[std::min(list_.selected(), (int)rows_.size() - 1)];
}

void CountdownsScene::refresh()
{
    const int keep = selectedId();
    const Now n = now();
    stamp_ = (long long)n.today * 1440 + n.minute;
    struct Row { int id; When w; int time; };
    std::vector<Row> v;
    for (const Countdown& c : countdowns::all()) v.push_back({c.id, whenOf(c, n), c.hasTime ? c.time : -1});
    std::stable_sort(v.begin(), v.end(), [](const Row& a, const Row& b) {
        if (a.w.upcoming != b.w.upcoming) return a.w.upcoming;
        if (a.w.target != b.w.target) return a.w.upcoming ? a.w.target < b.w.target : a.w.target > b.w.target;
        return a.w.upcoming ? a.time < b.time : a.time > b.time;
    });
    rows_.clear();
    upcoming_ = 0;
    for (const Row& r : v) {
        rows_.push_back(r.id);
        if (r.w.upcoming) upcoming_++;
    }
    list_.setCount((int)rows_.size());
    for (int i = 0; i < (int)rows_.size(); i++)
        if (rows_[i] == keep) list_.setSelected(i);
}

void CountdownsScene::newCountdown(App& app)
{
    Countdown c;
    c.id = countdowns::newId();
    c.date = date::addDays(date::today(), 7);
    c.color = (int)countdowns::all().size() % kCountdownColors;
    countdowns::all().push_back(c);
    sound::play(Sfx::Open);
    app.push(std::make_unique<CountdownEditScene>(c.id, true));
}

void CountdownsScene::menu(App& app, int id)
{
    const Countdown* c = countdowns::find(id);
    if (!c) return;
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(c->title.empty() ? "Countdown" : c->title,
        std::vector<std::string>{"Edit", "!Delete"},
        [this, id](App& a, int choice) {
            Countdown* x = countdowns::find(id);
            if (!x || choice < 0) return;
            if (choice == 0) { a.push(std::make_unique<CountdownEditScene>(id, false)); return; }
            a.push(std::make_unique<DialogScene>("Delete countdown?", "\"" + x->title + "\" will be removed.",
                "Delete", "Cancel", [this, id](App&, bool ok) {
                    if (!ok) return;
                    auto& v = countdowns::all();
                    v.erase(std::remove_if(v.begin(), v.end(), [id](const Countdown& k) { return k.id == id; }), v.end());
                    countdowns::save();
                    refresh();
                }, true));
        }));
}

void CountdownsScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    const Now n = now();
    if ((long long)n.today * 1440 + n.minute != stamp_) refresh();   // things move from "until" to "since"

    const int picked = list_.update(in, dt);
    if (list_.longPressed() >= 0 && list_.longPressed() < (int)rows_.size()) {
        menu(app, rows_[list_.longPressed()]);
        return;
    }
    if (in.pressed(KEY_Y) && selectedId() >= 0) {
        menu(app, selectedId());
        return;
    }
    if (picked >= 0 && picked < (int)rows_.size()) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<CountdownEditScene>(rows_[picked], false));
        return;
    }
    held_ = in.holdingIn(kAddX, kAddY, kAddW, kAddH) ? 0 : -1;
    if (in.pressed(KEY_X) || in.tappedIn(kAddX, kAddY, kAddW, kAddH)) {
        newCountdown(app);
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void CountdownsScene::drawTop(Gfx& g)
{
    const Countdown* c = countdowns::find(selectedId());
    if (!c) {
        g.setDepth(depth::kPanel);
        drawPanel(g, 14, 28, 372, 204);
        g.setDepth(depth::kContent);
        drawIcon(g, IconId::Countdowns, 200, 100, 44, kAccentCd, ui(kWhite));   // the panel's surface
        g.text("Count the days to anything", 200, 140, 0.55f, kInk, Align::Center);
        g.text("Vacations, birthdays, or days since you quit", 200, 164, 0.45f, kInkSoft, Align::Center);
        g.text("Press  or tap + New countdown", 200, 196, 0.45f, kInkSoft, Align::Center);
        return;
    }
    drawHero(g, *c);
}

void CountdownsScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    char head[48];
    const int past = (int)rows_.size() - upcoming_;
    snprintf(head, sizeof head, "%d upcoming  ·  %d past", upcoming_, past);
    g.text(head, kBackRight + 8, 12, 0.5f, kInkSoft);

    if (rows_.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No countdowns yet", "Tap + New countdown to add one");
    } else {
        const Now n = now();
        const int pressed = list_.pressedRow();
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const Countdown* c = countdowns::find(rows_[i]);
            if (!c) return;
            const When wh = whenOf(*c, n);
            const u32 color = countdownColor(c->color);
            const u8 a = sel ? 0xF0 : (i == pressed ? 0xC0 : (wh.upcoming ? 0x90 : 0x60));
            g.roundRect(x + 2, y + 2, w - 10, h - 4, 10, ui(hex(0xFFFFFF, a)));
            g.roundRect(x + 2, y + 6, 3, h - 12, 1.5f, wh.upcoming ? color : fade(color, 0.5f));

            // Right: the count.
            const float rx = x + w - 14;
            const long d = wh.days < 0 ? -wh.days : wh.days;
            if (wh.days == 0) {
                g.text("Today", rx, y + (h - g.lineHeight(0.55f)) * 0.5f, 0.55f, color, Align::Right);
            } else {
                char num[16];
                snprintf(num, sizeof num, "%ld", d);
                g.text(num, rx, y + 1, 0.62f, wh.upcoming ? lerp(color, kInk, 0.2f) : kInkSoft, Align::Right);
                const char* unit = wh.upcoming ? (d == 1 ? "day" : "days") : (d == 1 ? "day ago" : "days ago");
                g.text(unit, rx, y + 22, 0.36f, kInkSoft, Align::Right);
            }

            g.clip(x + 12, y, w - 90, h);
            g.textFit(c->title.empty() ? "Untitled" : c->title.c_str(), x + 14, y + 3, w - 94, 0.52f, wh.upcoming ? kInk : kInkSoft);
            std::string sub = date::formatShort(wh.target);
            if (c->hasTime) sub += ", " + timeText(c->time);
            if (c->yearly) sub += "  ·  yearly";
            g.textFit(sub.c_str(), x + 14, y + 21, w - 94, 0.4f, kInkSoft);
            g.unclip();
        });
    }
    drawButton(g, kAddX, kAddY, kAddW, kAddH, "+  New countdown", held_ == 0, kAccentCd);
}

// ======================================================= CountdownEditScene

namespace {
constexpr float kFX = 8, kFW = 304;
constexpr float kTitleY = 6, kTitleH = 36;
constexpr float kDateY = 58, kFieldH = 28;
constexpr float kTimeY = 108;
constexpr float kColY = 158, kColH = 26, kColX = 70, kColStep = 30;
constexpr float kEBtnY = 202, kEBtnH = 32;
}

CountdownEditScene::CountdownEditScene(int id, bool isNew) : id_(id), isNew_(isNew) {}

void CountdownEditScene::editTitle(App& app)
{
    Countdown* c = countdowns::find(id_);
    if (!c) return;
    const int id = id_;
    const bool firstAsk = isNew_ && !asked_;
    if (!firstAsk) sound::play(Sfx::Open);   // the first ask follows the list's Open
    asked_ = true;
    app.push(std::make_unique<TextEditScene>("Countdown", c->title, TextEditScene::SingleLine, 60,
        [this, id, firstAsk](App&, bool saved, const std::string& text) {
            Countdown* x = countdowns::find(id);
            if (!x) return;
            if (saved && !text.empty()) x->title = text;
            else if (firstAsk && x->title.empty()) abandon_ = true;
        }));
}

void CountdownEditScene::close(App& app)
{
    Countdown* c = countdowns::find(id_);
    if (c && isNew_ && c->title.empty()) {   // abandoned new countdown
        auto& v = countdowns::all();
        const int id = id_;
        v.erase(std::remove_if(v.begin(), v.end(), [id](const Countdown& x) { return x.id == id; }), v.end());
    } else {
        countdowns::save();
    }
    sound::play(Sfx::Close);
    app.pop();
}

void CountdownEditScene::update(App& app, const Input& in, float)
{
    Countdown* c = countdowns::find(id_);
    if (!c) { app.pop(); return; }
    if (abandon_) { close(app); return; }
    if (isNew_ && !asked_) { editTitle(app); return; }
    const int id = id_;

    held_ = -1;
    if (in.holdingIn(kFX, kTitleY, kFW, kTitleH)) held_ = 0;
    if (in.holdingIn(kFX, kDateY, 200, kFieldH)) held_ = 1;
    if (in.holdingIn(8, kEBtnY, 96, kEBtnH)) held_ = 2;
    if (in.holdingIn(216, kEBtnY, 96, kEBtnH)) held_ = 3;

    if (in.tappedIn(kFX, kTitleY, kFW, kTitleH) || in.pressed(KEY_X)) {
        editTitle(app);
        return;
    }
    if (in.tappedIn(kFX, kDateY, 200, kFieldH)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<DatePickerScene>("Countdown date", c->date, false, [id](App&, int d) {
            if (Countdown* x = countdowns::find(id); x && d > 0) x->date = d;
        }));
        return;
    }
    if (in.tappedIn(214, kDateY, 98, kFieldH)) { c->yearly = !c->yearly; sound::play(Sfx::Toggle); }

    if (in.tappedIn(kFX, kTimeY, 92, kFieldH)) { c->hasTime = !c->hasTime; sound::play(Sfx::Toggle); }
    if (c->hasTime) {
        auto bump = [&](int by) { c->time = ((c->time / 15) * 15 + by + 24 * 60) % (24 * 60); sound::play(Sfx::Tap); };
        if (in.tappedIn(108, kTimeY, 40, kFieldH)) bump(-60);
        if (in.tappedIn(152, kTimeY, 32, kFieldH)) bump(-15);
        if (in.tappedIn(236, kTimeY, 32, kFieldH)) bump(15);
        if (in.tappedIn(272, kTimeY, 40, kFieldH)) bump(60);
        if (in.repeated(KEY_L)) bump(-15);
        if (in.repeated(KEY_R)) bump(15);
    }

    for (int k = 0; k < kCountdownColors; k++)
        if (in.tappedIn(kColX + k * kColStep, kColY, kColStep - 2, kColH)) { c->color = k; sound::play(Sfx::Tap); }

    if (!isNew_ && (in.pressed(KEY_Y) || in.tappedIn(8, kEBtnY, 96, kEBtnH))) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<DialogScene>("Delete countdown?", "\"" + c->title + "\" will be removed.",
            "Delete", "Cancel", [id](App& a, bool ok) {
                if (!ok) return;
                auto& v = countdowns::all();
                v.erase(std::remove_if(v.begin(), v.end(), [id](const Countdown& x) { return x.id == id; }), v.end());
                countdowns::save();
                a.pop();
            }, true));
        return;
    }
    if (in.pressed(KEY_A | KEY_B) || in.tappedIn(216, kEBtnY, 96, kEBtnH)) close(app);
}

void CountdownEditScene::drawTop(Gfx& g)
{
    const Countdown* c = countdowns::find(id_);
    if (c) drawHero(g, *c);
}

void CountdownEditScene::drawBottom(Gfx& g)
{
    const Countdown* c = countdowns::find(id_);
    if (!c) return;
    const u32 accent = countdownColor(c->color);

    focus::add(kFX, kTitleY, kFW, kTitleH);
    g.roundRect(kFX, kTitleY, kFW, kTitleH, 10, held_ == 0 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    g.text("COUNTDOWN", kFX + 10, kTitleY + 2, 0.38f, kInkSoft);
    g.textFit(c->title.empty() ? "Tap to name it" : c->title.c_str(), kFX + 10, kTitleY + 15, kFW - 20, 0.52f,
              c->title.empty() ? fade(kInkSoft, 0.7f) : kInk);

    g.text("DATE", kFX + 2, kDateY - 13, 0.35f, kInkSoft);
    focus::add(kFX, kDateY, 200, kFieldH);
    g.roundRect(kFX, kDateY, 200, kFieldH, 10, held_ == 1 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    const date::Ymd y = date::unpack(c->date);
    char d[48];
    snprintf(d, sizeof d, "%s, %s", date::weekdayShort(date::weekday(y.y, y.m, y.d)), date::monthDayYear(y.y, y.m, y.d).c_str());
    g.text(d, kFX + 10, kDateY + 6, 0.5f, kInk);
    drawChip(g, 214, kDateY, 98, kFieldH, "Every year", c->yearly, false, accent);

    g.text("TIME", kFX + 2, kTimeY - 13, 0.35f, kInkSoft);
    drawChip(g, kFX, kTimeY, 92, kFieldH, c->hasTime ? "At a time" : "All day", c->hasTime, false, accent);
    if (c->hasTime) {
        drawChip(g, 108, kTimeY, 40, kFieldH, "-1h", false, false, accent);
        drawChip(g, 152, kTimeY, 32, kFieldH, "-", false, false, accent);
        g.text(timeText(c->time).c_str(), 210, kTimeY + 6, 0.52f, kInk, Align::Center);
        drawChip(g, 236, kTimeY, 32, kFieldH, "+", false, false, accent);
        drawChip(g, 272, kTimeY, 40, kFieldH, "+1h", false, false, accent);
    } else {
        g.text("Counts whole days", 210, kTimeY + 7, 0.45f, kInkSoft, Align::Center);
    }

    g.text("COLOR", kFX + 2, kColY + 6, 0.4f, kInkSoft);
    for (int k = 0; k < kCountdownColors; k++) {
        const float x = kColX + k * kColStep;
        const float cx = x + (kColStep - 2) * 0.5f, cy = kColY + kColH * 0.5f;
        focus::add(x, kColY, kColStep - 2, kColH);
        if (k == c->color) g.circle(cx, cy, 12, fade(countdownColor(k), 0.35f));
        g.circle(cx, cy, 8, countdownColor(k));
    }
    const char* hint = c->hasTime ? (isNew_ ? "\uE001 Done   \uE002 Title   \uE004\uE005 \u00B115 min"
                                            : "\uE001 Done   \uE002 Title   \uE003 Delete   \uE004\uE005 \u00B115 min")
                                  : (isNew_ ? "\uE001 Done   \uE002 Title" : "\uE001 Done   \uE002 Title   \uE003 Delete");
    g.text(hint, 160, kColY + kColH + 3, 0.38f, kInkSoft, Align::Center);

    if (!isNew_) drawButton(g, 8, kEBtnY, 96, kEBtnH, "Delete", held_ == 2, kDanger);
    drawButton(g, 216, kEBtnY, 96, kEBtnH, "Done", held_ == 3, accent);
}
