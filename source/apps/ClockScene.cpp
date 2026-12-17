#include "apps/ClockScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "apps/AlarmEditScene.hpp"
#include "apps/NightstandScene.hpp"
#include "apps/Services.hpp"
#include "apps/ZonePickerScene.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/BigClock.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentClock = hex(0x2B72D2);
const char* const kTabs[] = {"Alarms", "World"};
constexpr float kTabX = 42, kTabY = 6, kTabW = 162, kTabH = 26;
constexpr float kNightX = 212, kNightY = 6, kNightW = 100, kNightH = 26;
constexpr float kListY = 38, kListH = 160;
constexpr float kAddX = 8, kAddY = 204, kAddW = 304, kAddH = 30;
constexpr float kZoneX = 216, kZoneW = 96, kCityAddW = 200;   // World tab: [+ Add city][My zone]
constexpr float kToggleZoneW = 60;   // right edge of an alarm row toggles it

int homeOffset() { return settings().homeUtcOffset + (settings().homeDst ? 60 : 0); }

LocalTime cityTime(const WorldCity& c, s64 now)
{
    return rtc::fromMs(now + (s64)(c.offsetNow() - homeOffset()) * rtc::kMinuteMs);
}

// "Today, 6 hours ahead" / "Tomorrow, 14 hours ahead"
void cityRelation(char* out, size_t n, const WorldCity& c, s64 now)
{
    const int diff = c.offsetNow() - homeOffset();
    const s64 there = now + (s64)diff * rtc::kMinuteMs;
    const s64 dayDiff = (rtc::dayStart(there) - rtc::dayStart(now)) / rtc::kDayMs;
    const char* day = dayDiff > 0 ? "Tomorrow" : dayDiff < 0 ? "Yesterday" : "Today";
    const int a = abs(diff);
    if (diff == 0) snprintf(out, n, "%s, same time", day);
    else if (a % 60) snprintf(out, n, "%s, %d:%02d h %s", day, a / 60, a % 60, diff > 0 ? "ahead" : "behind");
    else snprintf(out, n, "%s, %d h %s", day, a / 60, diff > 0 ? "ahead" : "behind");
}

// Top-screen button prompts. A key that has no system-font symbol (SELECT)
// is drawn as a small key cap, so it lines up with the drawPrompt items.
struct Prompt { const char* key; const char* label; };

bool isWordKey(const char* key) { return (unsigned char)key[0] < 0x80; }

float keyCapWidth(Gfx& g, const char* key, float scale) { return g.textWidth(key, scale * 0.72f) + 8; }

float promptWidth(Gfx& g, const Prompt& p, float scale)
{
    const float kw = isWordKey(p.key) ? keyCapWidth(g, p.key, scale) : g.textWidth(p.key, scale * 1.3f);
    return kw + 4 + g.textWidth(p.label, scale);
}

// A row of prompts centered on cx.
void drawPromptRow(Gfx& g, float cx, float y, const Prompt* ps, int n, u32 color, float scale = 0.42f)
{
    constexpr float kGap = 14;
    float total = kGap * (n - 1);
    for (int i = 0; i < n; i++) total += promptWidth(g, ps[i], scale);
    float x = cx - total * 0.5f;
    for (int i = 0; i < n; i++) {
        if (isWordKey(ps[i].key)) {
            const float ks = scale * 0.72f, kw = keyCapWidth(g, ps[i].key, scale), h = g.lineHeight(scale);
            g.roundRect(x, y + 1, kw, h - 2, 4, fade(color, 0.18f));
            g.text(ps[i].key, x + 4, y + (h - g.lineHeight(ks)) * 0.5f, ks, color);
            g.text(ps[i].label, x + kw + 4, y, scale, color);
        } else {
            drawPrompt(g, x, y, ps[i].key, ps[i].label, color, scale);
        }
        x += promptWidth(g, ps[i], scale) + kGap;
    }
}
} // namespace

ClockScene::ClockScene()
{
    alarmList_.setBounds(6, kListY, 308, kListH);
    alarmList_.setRowHeight(46);
    alarmList_.setSelectFirst(true);
    cityList_.setBounds(6, kListY, 308, kListH);
    cityList_.setRowHeight(42);
    cityList_.setSelectFirst(true);
    refresh();
}

void ClockScene::refresh()
{
    alarmList_.setCount((int)services::alarms().size());
    cityList_.setCount((int)services::worldCities().size());
}

void ClockScene::onResume(App&) { refresh(); }

void ClockScene::addItem(App& app)
{
    sound::play(Sfx::Open);
    if (tab_ == 0) {
        Alarm a;
        a.id = services::newAlarmId();
        LocalTime now = rtc::now();
        a.hour = (now.hour + 1) % 24;   // a sensible starting point
        a.minute = 0;
        app.push(std::make_unique<AlarmEditScene>(a, true));
    } else {
        app.push(std::make_unique<ZonePickerScene>(
            settings().homeZoneSet ? ZonePickerScene::AddCity : ZonePickerScene::HomeZone));
    }
}

void ClockScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    // Tabs: touch or L/R
    int hit = segmentedHit(in, kTabX, kTabY, kTabW, kTabH, 2);
    if (in.pressed(KEY_L)) hit = 0;
    if (in.pressed(KEY_R)) hit = 1;
    if (hit >= 0 && hit != tab_) {
        tab_ = hit;
        sound::play(Sfx::Toggle);
    }

    const bool split = tab_ == 1 && settings().homeZoneSet;
    const float addW = split ? kCityAddW : kAddW;
    held_ = in.holdingIn(kAddX, kAddY, addW, kAddH) ? 0
          : in.holdingIn(kNightX, kNightY, kNightW, kNightH) ? 1
          : (split && in.holdingIn(kZoneX, kAddY, kZoneW, kAddH)) ? 2 : -1;
    if (split && in.tappedIn(kZoneX, kAddY, kZoneW, kAddH)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<ZonePickerScene>(ZonePickerScene::HomeZone));
        return;
    }

    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
        return;
    }
    if (in.pressed(KEY_SELECT) || in.tappedIn(kNightX, kNightY, kNightW, kNightH)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<NightstandScene>());
        return;
    }
    if (in.pressed(KEY_X) || in.tappedIn(kAddX, kAddY, addW, kAddH)) {
        addItem(app);
        return;
    }

    if (tab_ == 0) {
        auto& alarms = services::alarms();
        // Tapping the right edge of a row flips the switch instead of editing.
        int toggleRow = -1;
        if (in.tap && in.x > 314 - kToggleZoneW) toggleRow = alarmList_.rowAt(in.x, in.y);
        int picked = alarmList_.update(in, dt);
        if (toggleRow >= 0 && toggleRow < (int)alarms.size()) {
            Alarm& a = alarms[toggleRow];
            a.enabled = !a.enabled;
            a.snoozeUntil = 0;
            services::saveAlarms();
            sound::play(Sfx::Toggle);
        } else if (picked >= 0 && picked < (int)alarms.size()) {
            sound::play(Sfx::Open);
            app.push(std::make_unique<AlarmEditScene>(alarms[picked], false));
        } else if ((alarmList_.longPressed() >= 0 || in.pressed(KEY_Y)) && !alarms.empty()) {
            alarmMenu(app, alarmList_.selected());
        }
    } else {
        int picked = cityList_.update(in, dt);
        if (!settings().homeZoneSet) {
            if (picked >= 0) addItem(app);
            return;
        }
        auto& cities = services::worldCities();
        const int sel = cityList_.selected();
        if (cities.empty() && in.pressed(KEY_Y)) {   // no city menu yet: Y is the "My zone" chip
            sound::play(Sfx::Open);
            app.push(std::make_unique<ZonePickerScene>(ZonePickerScene::HomeZone));
            return;
        }
        if ((picked >= 0 || cityList_.longPressed() >= 0 || in.pressed(KEY_Y)) && sel < (int)cities.size()) {
            const std::string name = cities[sel].name;
            sound::play(Sfx::Open);
            app.push(std::make_unique<ActionSheetScene>(name,
                std::vector<std::string>{cities[sel].dst ? "Summer time off" : "Summer time on", "My time zone",
                                         "!Remove"},
                [sel, name](App& a, int choice) {
                    auto& list = services::worldCities();
                    if (choice < 0 || sel >= (int)list.size()) return;
                    if (choice == 0) {
                        WorldCity& c = list[sel];
                        c.dst = !c.dst;
                        services::saveWorldCities();
                        a.toast(c.dst ? "Summer time on" : "Summer time off");
                        return;
                    }
                    if (choice == 1) {   // the "My zone" chip, from the buttons
                        a.push(std::make_unique<ZonePickerScene>(ZonePickerScene::HomeZone));
                        return;
                    }
                    a.push(std::make_unique<DialogScene>(
                        "Remove " + name + "?", "It will be taken off your world clocks.", "Remove", "Cancel",
                        [sel](App&, bool remove) {
                            auto& l = services::worldCities();
                            if (!remove || sel >= (int)l.size()) return;
                            l.erase(l.begin() + sel);
                            services::saveWorldCities();
                        }, true));
                }));
        }
    }
}

void ClockScene::alarmMenu(App& app, int index)
{
    auto& alarms = services::alarms();
    if (index < 0 || index >= (int)alarms.size()) return;
    const Alarm& a = alarms[index];
    const int id = a.id;
    char t[16];
    rtc::formatHM(t, sizeof t, a.hour, a.minute, settings().use24h);
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(a.label.empty() ? std::string("Alarm ") + t : a.label,
        std::vector<std::string>{a.enabled ? "Turn off" : "Turn on", "Edit", "!Delete"},
        [id](App& ap, int choice) {
            auto& list = services::alarms();
            auto it = std::find_if(list.begin(), list.end(), [id](const Alarm& x) { return x.id == id; });
            if (choice < 0 || it == list.end()) return;
            if (choice == 0) {
                it->enabled = !it->enabled;
                it->snoozeUntil = 0;
                services::saveAlarms();
            } else if (choice == 1) {
                ap.push(std::make_unique<AlarmEditScene>(*it, false));
            } else {   // the same confirmation as the alarm editor's Delete
                ap.push(std::make_unique<DialogScene>(
                    "Delete alarm?", "This alarm will be removed.", "Delete", "Cancel",
                    [id](App&, bool ok) {
                        if (!ok) return;
                        auto& l = services::alarms();
                        l.erase(std::remove_if(l.begin(), l.end(), [id](const Alarm& x) { return x.id == id; }),
                                l.end());
                        services::saveAlarms();
                    }, true));
            }
        }));
}

void ClockScene::drawTop(Gfx& g)
{
    const s64 nowMs = (s64)rtc::nowMs();
    const LocalTime now = rtc::now();

    BigClockStyle st;
    st.on = kInk;
    st.off = kInkGhost;
    st.accent = kAccentClock;
    g.setDepth(depth::kHero);
    drawBigClock(g, 200, 30, now, st);

    char buf[64];
    rtc::formatLongDate(buf, sizeof buf, now);
    g.setDepth(depth::kContent);
    g.text(buf, 200, 108, 0.58f, kInkSoft, Align::Center);

    // Cards: next alarm, then world clocks (from the selected city on the
    // World tab); a card no city fills says where to set one up, or sums up
    // the alarms.
    enum Card { City, SetZone, AddCity, Summary };
    const auto& cities = services::worldCities();
    const int firstCity = tab_ == 1 && !cities.empty() ? std::min(cityList_.selected(), (int)cities.size() - 1) : 0;
    auto cardFor = [&](int k) {   // k: 0 or 1, the second and third card
        if (!settings().homeZoneSet) return k == 0 ? SetZone : Summary;
        if (firstCity + k < (int)cities.size()) return City;
        return cities.empty() && k == 0 ? AddCity : Summary;
    };
    const float cy = 134, ch = 80, cw = 120, gap = 8, cx0 = (400 - (3 * cw + 2 * gap)) * 0.5f;
    const float mid = cw * 0.5f, hy = cy + 7, my = cy + 26, sy = cy + 54;   // header, main and sub lines
    for (int i = 0; i < 3; i++) {
        float x = cx0 + i * (cw + gap);
        g.setDepth(depth::kPanel);
        drawPanel(g, x, cy, cw, ch, 10);
        g.setDepth(depth::kContent);
        if (i == 0) {
            drawIcon(g, IconId::Clock, x + 16, cy + 16, 18, kAccentClock, kWhite);
            // The selected alarm on the Alarms tab, otherwise the next one.
            s64 when = 0;
            const Alarm* a = nullptr;
            const auto& alarms = services::alarms();
            const bool showSel = tab_ == 0 && !alarms.empty();
            if (showSel) {
                a = &alarms[std::min(alarmList_.selected(), (int)alarms.size() - 1)];
                when = services::nextRing(*a, nowMs);
            } else {
                a = services::nextAlarm(nowMs, &when);
            }
            g.textFit(showSel ? (a->label.empty() ? "Alarm" : a->label.c_str()) : "Next alarm", x + 28, hy,
                      cw - 36, 0.42f, kInkSoft);
            if (showSel && !when) {
                rtc::formatHM(buf, sizeof buf, a->hour, a->minute, settings().use24h);
                g.text(buf, x + mid, my, 0.75f, kInkSoft, Align::Center);
                g.text("Off", x + mid, sy, 0.42f, kInkSoft, Align::Center);
                a = nullptr;
                when = -1;
            }
            if (a) {
                LocalTime t = rtc::fromMs(when);
                rtc::formatTime(buf, sizeof buf, t, settings().use24h);
                g.text(buf, x + mid, my, 0.75f, kInk, Align::Center);
                s64 mins = (when - nowMs + rtc::kMinuteMs - 1) / rtc::kMinuteMs;
                if (mins >= 60 * 24) snprintf(buf, sizeof buf, "in %lld d", (long long)(mins / 1440));
                else snprintf(buf, sizeof buf, "in %lld h %lld min", (long long)(mins / 60), (long long)(mins % 60));
                g.text(buf, x + mid, sy, 0.42f, kInkSoft, Align::Center);
            } else if (when != -1) {
                g.text("None set", x + mid, cy + 32, 0.55f, kInkSoft, Align::Center);
            }
            continue;
        }
        switch (cardFor(i - 1)) {
        case City: {
            const WorldCity& c = cities[firstCity + i - 1];
            g.textFit(c.name.c_str(), x + mid, hy, cw - 12, 0.45f, kInkSoft, Align::Center);
            LocalTime t = cityTime(c, nowMs);
            rtc::formatTime(buf, sizeof buf, t, settings().use24h);
            g.text(buf, x + mid, my, 0.75f, kInk, Align::Center);
            const s64 dd = (rtc::dayStart(nowMs + (s64)(c.offsetNow() - homeOffset()) * rtc::kMinuteMs) - rtc::dayStart(nowMs)) / rtc::kDayMs;
            g.text(dd > 0 ? "Tomorrow" : dd < 0 ? "Yesterday" : "Today", x + mid, sy, 0.42f, kInkSoft, Align::Center);
            break;
        }
        case SetZone:
        case AddCity:
            g.text("World clocks", x + mid, hy, 0.42f, kInkSoft, Align::Center);
            g.textWrapped(cardFor(i - 1) == SetZone ? "Set your time zone in the World tab"
                                                    : "Add a city in the World tab",
                          x + 10, my + 2, 0.42f, kInkSoft, cw - 20);
            break;
        case Summary: {
            const auto& alarms = services::alarms();
            if (alarms.empty()) {
                g.text("Nightstand", x + mid, hy, 0.42f, kInkSoft, Align::Center);
                g.textWrapped("A dim bedside clock for the night", x + 10, my + 2, 0.42f, kInkSoft, cw - 20);
                break;
            }
            int on = 0;
            for (const Alarm& al : alarms) on += al.enabled ? 1 : 0;
            g.text("Alarms", x + mid, hy, 0.42f, kInkSoft, Align::Center);
            snprintf(buf, sizeof buf, "%d on", on);
            g.text(buf, x + mid, my, 0.75f, on ? kInk : kInkSoft, Align::Center);
            snprintf(buf, sizeof buf, alarms.size() == 1 ? "of 1 alarm" : "of %d alarms", (int)alarms.size());
            g.text(buf, x + mid, sy, 0.42f, kInkSoft, Align::Center);
            break;
        }
        }
    }

    // Button prompts. SELECT has no symbol: it's drawn as a key cap.
    Prompt ps[4];
    int n = 0;
    ps[n++] = {"\uE004\uE005", "Tabs"};
    if (tab_ == 0) {
        ps[n++] = {"\uE002", "New alarm"};
        if (!services::alarms().empty()) ps[n++] = {"\uE003", "Menu"};
    } else if (!settings().homeZoneSet) {
        ps[n++] = {"\uE002", "My zone"};
    } else {
        ps[n++] = {"\uE002", "Add city"};
        ps[n++] = {"\uE003", cities.empty() ? "My zone" : "Menu"};
    }
    ps[n++] = {"SELECT", "Nightstand"};
    drawPromptRow(g, 200, cy + ch + 7, ps, n, kInkSoft);
}

void ClockScene::drawAlarms(Gfx& g)
{
    auto& alarms = services::alarms();
    if (alarms.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No alarms yet", "Tap + New alarm to add one");
        return;
    }
    const int pressed = alarmList_.pressedRow();
    alarmList_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        const Alarm& a = alarms[i];
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 10,
                    sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90))));
        if (sel) g.roundRect(x + 2, y + 2, 4, h - 4, 2, kAccentClock);
        char t[16];
        rtc::formatHM(t, sizeof t, a.hour, a.minute, settings().use24h);
        const u32 ink = a.enabled ? kInk : fade(kInkSoft, 0.7f);
        g.text(t, x + 14, y + 4, 0.72f, ink);
        std::string sub = services::describeDays(a.days);
        if (!a.label.empty()) sub = a.label + "  ·  " + sub;
        if (a.snoozeUntil) sub = "Snoozed  ·  " + sub;
        g.textFit(sub.c_str(), x + 14, y + 27, w - 80, 0.42f, kInkSoft);   // stops short of the toggle
        drawToggle(g, x + w - 58, y + (h - 22) * 0.5f, a.enabled, kAccentClock);
    });
}

void ClockScene::drawWorld(Gfx& g)
{
    if (!settings().homeZoneSet) {
        drawPanel(g, 16, kListY + 18, 288, 120);
        g.text("Where is your 3DS?", 160, kListY + 32, 0.6f, kInk, Align::Center);
        g.textWrapped("World clocks need to know your own time zone. Tap below to choose it.",
                      30, kListY + 58, 0.45f, kInkSoft, 260);
        return;
    }
    auto& cities = services::worldCities();
    if (cities.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No cities", "Tap + Add city to add one");
        return;
    }
    const s64 now = (s64)rtc::nowMs();
    const int pressed = cityList_.pressedRow();
    cityList_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        const WorldCity& c = cities[i];
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 10,
                    sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90))));
        if (sel) g.roundRect(x + 2, y + 2, 4, h - 4, 2, kAccentClock);
        g.textFit(c.name.c_str(), x + 14, y + 4, w - 120, 0.55f, kInk);   // leaves room for the time
        char buf[48];
        cityRelation(buf, sizeof buf, c, now);
        g.text(buf, x + 14, y + 23, 0.4f, kInkSoft);
        LocalTime t = cityTime(c, now);
        rtc::formatTime(buf, sizeof buf, t, settings().use24h);
        g.text(buf, x + w - 18, y + (h - g.lineHeight(0.62f)) * 0.5f, 0.62f, kInk, Align::Right);
    });
}

void ClockScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    drawSegmented(g, kTabX, kTabY, kTabW, kTabH, kTabs, 2, tab_, kAccentClock);
    drawChip(g, kNightX, kNightY, kNightW, kNightH, "Nightstand", false, held_ == 1, kAccentClock);

    if (tab_ == 0) drawAlarms(g);
    else drawWorld(g);

    if (tab_ == 0) {
        drawButton(g, kAddX, kAddY, kAddW, kAddH, "+  New alarm", held_ == 0, kAccentClock);
    } else if (!settings().homeZoneSet) {
        drawButton(g, kAddX, kAddY, kAddW, kAddH, "Choose my time zone", held_ == 0, kAccentClock);
    } else {
        drawButton(g, kAddX, kAddY, kCityAddW, kAddH, "+  Add city", held_ == 0, kAccentClock);
        drawChip(g, kZoneX, kAddY, kZoneW, kAddH, "My zone", false, held_ == 2, kAccentClock);
    }
}
