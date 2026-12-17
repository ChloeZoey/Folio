#include "apps/AlarmEditScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <memory>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentClock = hex(0x2B72D2);
constexpr float kWheelY = 6, kWheelH = 108;
// Sound row: < name >. The name plays the sound; the arrows (or L/R) pick another.
constexpr float kSoundY = 120, kSoundH = 28, kArrowW = 44;
constexpr float kPrevX = 20, kNextX = 300 - kArrowW, kNameX = kPrevX + kArrowW + 6, kNameW = kNextX - 6 - kNameX;
constexpr float kDaysY = 154, kDayW = 36, kDaysX = (320 - 7 * 42 + 6) / 2.0f;
constexpr float kBtnY = 198, kBtnH = 34;
const char* const kDayLetters[] = {"S", "M", "T", "W", "T", "F", "S"};

struct Btn { float x, w; };
// Layout depends on whether Delete is shown.
Btn cancelBtn(bool del) { return del ? Btn{110, 96} : Btn{20, 134}; }
Btn saveBtn(bool del) { return del ? Btn{212, 96} : Btn{166, 134}; }
constexpr Btn kDeleteBtn{12, 92};
}

AlarmEditScene::AlarmEditScene(const Alarm& alarm, bool isNew) : alarm_(alarm), isNew_(isNew)
{
    const bool h24 = settings().use24h;
    if (h24) {
        hourW_.setBounds(56, kWheelY, 96, kWheelH);
        minuteW_.setBounds(168, kWheelY, 96, kWheelH);
        hourW_.setRange(24, true);
        hourW_.setValue(alarm.hour);
    } else {
        hourW_.setBounds(24, kWheelY, 86, kWheelH);
        minuteW_.setBounds(118, kWheelY, 86, kWheelH);
        ampmW_.setBounds(212, kWheelY, 84, kWheelH);
        hourW_.setRange(12, true);
        hourW_.setValue(alarm.hour % 12);   // index 0 shows as "12"
        ampmW_.setRange(2, false);
        ampmW_.setValue(alarm.hour >= 12 ? 1 : 0);
    }
    minuteW_.setRange(60, true);
    minuteW_.setValue(alarm.minute);
}

AlarmEditScene::~AlarmEditScene()
{
    sound::stopPreview();
}

void AlarmEditScene::stepSound(int dir)
{
    const int n = sound::toneCount();
    alarm_.sound = ((alarm_.sound + dir) % n + n) % n;
    sound::preview(alarm_.sound);
}

int AlarmEditScene::hour24() const
{
    if (settings().use24h) return hourW_.value();
    return hourW_.value() % 12 + (ampmW_.value() ? 12 : 0);
}

void AlarmEditScene::save(App& app)
{
    alarm_.hour = hour24();
    alarm_.minute = minuteW_.value();
    alarm_.enabled = true;
    alarm_.snoozeUntil = 0;
    auto& list = services::alarms();
    if (isNew_) {
        list.push_back(alarm_);
    } else {
        for (Alarm& a : list)
            if (a.id == alarm_.id) a = alarm_;
    }
    std::sort(list.begin(), list.end(), [](const Alarm& a, const Alarm& b) {
        return a.hour * 60 + a.minute < b.hour * 60 + b.minute;
    });
    services::saveAlarms();
    sound::play(Sfx::Success);
    app.pop();
}

void AlarmEditScene::update(App& app, const Input& in, float dt)
{
    const bool h24 = settings().use24h;
    const int wheels = h24 ? 2 : 3;
    if (in.repeated(KEY_LEFT)) focus_ = std::max(0, focus_ - 1);
    if (in.repeated(KEY_RIGHT)) focus_ = std::min(wheels - 1, focus_ + 1);
    if (in.touchDown) {
        if (hourW_.contains(in.x, in.y)) focus_ = 0;
        else if (minuteW_.contains(in.x, in.y)) focus_ = 1;
        else if (!h24 && ampmW_.contains(in.x, in.y)) focus_ = 2;
    }
    hourW_.update(in, dt, focus_ == 0);
    minuteW_.update(in, dt, focus_ == 1);
    if (!h24) ampmW_.update(in, dt, focus_ == 2);

    // Day toggles
    for (int d = 0; d < 7; d++) {
        if (in.tappedIn(kDaysX + d * 42, kDaysY, kDayW, kDayW)) {
            alarm_.days ^= (u8)(1 << d);
            sound::play(Sfx::Toggle);
        }
    }

    // Sound
    if (in.pressed(KEY_L) || in.tappedIn(kPrevX, kSoundY, kArrowW, kSoundH)) stepSound(-1);
    if (in.pressed(KEY_R) || in.tappedIn(kNextX, kSoundY, kArrowW, kSoundH)) stepSound(1);
    if (in.tappedIn(kNameX, kSoundY, kNameW, kSoundH)) sound::preview(alarm_.sound);

    if (in.pressed(KEY_X)) {
        app.push(std::make_unique<TextEditScene>(
            "Alarm label", alarm_.label, TextEditScene::SingleLine, 32,
            [this](App&, bool saved, const std::string& text) { if (saved) alarm_.label = text; }));
        return;
    }

    const bool del = !isNew_;
    const Btn c = cancelBtn(del), s = saveBtn(del);
    held_ = in.holdingIn(c.x, kBtnY, c.w, kBtnH) ? 0
          : in.holdingIn(s.x, kBtnY, s.w, kBtnH) ? 1
          : (del && in.holdingIn(kDeleteBtn.x, kBtnY, kDeleteBtn.w, kBtnH)) ? 2
          : in.holdingIn(kPrevX, kSoundY, kArrowW, kSoundH) ? 3
          : in.holdingIn(kNameX, kSoundY, kNameW, kSoundH) ? 4
          : in.holdingIn(kNextX, kSoundY, kArrowW, kSoundH) ? 5 : -1;

    if (in.pressed(KEY_A) || in.tappedIn(s.x, kBtnY, s.w, kBtnH)) {
        save(app);
    } else if (in.pressed(KEY_B) || in.tappedIn(c.x, kBtnY, c.w, kBtnH)) {
        sound::play(Sfx::Close);
        app.pop();
    } else if (del && (in.pressed(KEY_Y) || in.tappedIn(kDeleteBtn.x, kBtnY, kDeleteBtn.w, kBtnH))) {
        const int id = alarm_.id;
        app.push(std::make_unique<DialogScene>(
            "Delete alarm?", "This alarm will be removed.", "Delete", "Cancel",
            [id](App& a, bool ok) {
                if (!ok) return;
                auto& list = services::alarms();
                list.erase(std::remove_if(list.begin(), list.end(),
                                          [id](const Alarm& x) { return x.id == id; }), list.end());
                services::saveAlarms();
                a.pop();   // close the editor too
            }, true));
    }
}

void AlarmEditScene::drawTop(Gfx& g)
{
    const int h = hour24(), m = minuteW_.value();
    const bool h24 = settings().use24h;
    char hhmm[8];
    int shown = h24 ? h : (h % 12 == 0 ? 12 : h % 12);
    snprintf(hhmm, sizeof hhmm, h24 ? "%02d:%02d" : "%2d:%02d", shown, m);

    SegmentStyle st;
    st.digitW = 40; st.digitH = 74; st.thickness = 9.5f; st.spacing = 10;
    st.on = kInk; st.off = kInkGhost;
    const float w = segmentWidth(hhmm, st) + (h24 ? 0 : 50);
    const float x = (Gfx::kTopW - w) * 0.5f;
    g.setDepth(depth::kHero);
    segmentDraw(g, hhmm, x, 40, st);
    if (!h24) g.text(h < 12 ? "AM" : "PM", x + w - 22, 90, 0.75f, kAccentClock, Align::Center);

    g.setDepth(depth::kPanel);
    drawPanel(g, 40, 136, 320, 82);
    g.setDepth(depth::kContent);
    std::string days = services::describeDays(alarm_.days);
    if (!alarm_.label.empty()) days = alarm_.label + "  ·  " + days;
    g.text(days.c_str(), 200, 146, 0.62f, kInk, Align::Center);

    // "Rings in 8 hours 12 minutes"
    const s64 now = (s64)rtc::nowMs();
    s64 t = 0;
    for (int d = 0; d <= 7 && !t; d++) {
        s64 c = rtc::dayStart(now) + d * rtc::kDayMs + h * rtc::kHourMs + m * rtc::kMinuteMs;
        if (c > now && (alarm_.days == 0 || (alarm_.days & (1 << rtc::weekdayOf(c))))) t = c;
    }
    char in[64] = "";
    if (t) {
        s64 mins = (t - now + rtc::kMinuteMs - 1) / rtc::kMinuteMs;
        int dd = (int)(mins / 1440), hh = (int)(mins / 60 % 24), mm = (int)(mins % 60);
        if (dd > 0) snprintf(in, sizeof in, "Rings in %d d %d h %d min", dd, hh, mm);
        else if (hh > 0) snprintf(in, sizeof in, "Rings in %d h %d min", hh, mm);
        else snprintf(in, sizeof in, "Rings in %d min", mm);
    }
    g.text(in, 200, 174, 0.5f, kInkSoft, Align::Center);
    g.text(" Choose    Sound    Label    Save    Cancel", 200, 196, 0.42f, kInkSoft, Align::Center);
}

void AlarmEditScene::drawBottom(Gfx& g)
{
    const bool h24 = settings().use24h;
    hourW_.draw(g, [h24](int v, char* out, int n) {
        snprintf(out, n, "%d", h24 ? v : (v == 0 ? 12 : v));
    }, focus_ == 0, kAccentClock);
    minuteW_.draw(g, [](int v, char* out, int n) { snprintf(out, n, "%02d", v); }, focus_ == 1, kAccentClock);
    if (!h24)
        ampmW_.draw(g, [](int v, char* out, int n) { snprintf(out, n, "%s", v ? "PM" : "AM"); },
                    focus_ == 2, kAccentClock);

    char name[40];
    snprintf(name, sizeof name, "Sound: %s", sound::toneName(alarm_.sound));
    drawChip(g, kPrevX, kSoundY, kArrowW, kSoundH, "<", false, held_ == 3, kAccentClock);
    drawChip(g, kNameX, kSoundY, kNameW, kSoundH, name, false, held_ == 4, kAccentClock);
    drawChip(g, kNextX, kSoundY, kArrowW, kSoundH, ">", false, held_ == 5, kAccentClock);

    for (int d = 0; d < 7; d++) {
        const bool on = alarm_.days & (1 << d);
        const float cx = kDaysX + d * 42 + kDayW * 0.5f, cy = kDaysY + kDayW * 0.5f;
        g.circle(cx, cy + 1, kDayW * 0.5f, kShadow);
        g.circle(cx, cy, kDayW * 0.5f, on ? kAccentClock : ui(hex(0xFFFFFF, 0xE0)));
        g.text(kDayLetters[d], cx, cy - g.lineHeight(0.55f) * 0.5f, 0.55f, on ? kWhite : kInkSoft, Align::Center);
    }

    const bool del = !isNew_;
    if (del) drawButton(g, kDeleteBtn.x, kBtnY, kDeleteBtn.w, kBtnH, "Delete", held_ == 2, kDanger);
    const Btn c = cancelBtn(del), s = saveBtn(del);
    drawIconButton(g, c.x, kBtnY, c.w, kBtnH, IconId::Back, "Cancel", held_ == 0, kInkSoft);
    drawButton(g, s.x, kBtnY, s.w, kBtnH, "Save", held_ == 1, kAccentClock);
}
