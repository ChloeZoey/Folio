#include "apps/ZonePickerScene.hpp"

#include <3ds.h>
#include <cstdio>
#include <cstdlib>

#include "apps/Services.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentClock = hex(0x2B72D2);
constexpr float kDstX = 200, kDstY = 6, kDstW = 112, kDstH = 26;

void formatOffset(char* out, size_t n, int minutes)
{
    const char sign = minutes < 0 ? '-' : '+';
    int a = abs(minutes);
    if (a % 60) snprintf(out, n, "UTC%c%d:%02d", sign, a / 60, a % 60);
    else snprintf(out, n, "UTC%c%d", sign, a / 60);
}
} // namespace

ZonePickerScene::ZonePickerScene(Mode mode) : mode_(mode)
{
    int n = 0;
    cityCatalog(&n);
    list_.setBounds(6, 38, 308, 196);
    list_.setRowHeight(34);
    list_.setCount(n);
    list_.setSelectFirst(true);   // a tap previews the city on the top screen, a double tap (or A) picks it
    if (mode == HomeZone) dst_ = settings().homeDst;

    // Start on the current home zone if there is one.
    const CityInfo* cities = cityCatalog(&n);
    for (int i = 0; i < n; i++) {
        if (mode == HomeZone && settings().homeZoneSet && cities[i].utcOffset == settings().homeUtcOffset) {
            list_.setSelected(i);
            break;
        }
    }
}

void ZonePickerScene::choose(App& app, int index)
{
    int n = 0;
    const CityInfo& c = cityCatalog(&n)[index];
    if (mode_ == HomeZone) {
        settings().homeZoneSet = true;
        settings().homeUtcOffset = c.utcOffset;
        settings().homeDst = dst_;
        settings().save();
    } else {
        services::worldCities().push_back({c.name, c.utcOffset, dst_});
        services::saveWorldCities();
    }
    sound::play(Sfx::Success);
    app.pop();
}

void ZonePickerScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    int chosen = list_.update(in, dt);
    if (chosen >= 0) {
        choose(app, chosen);
        return;
    }
    dstHeld_ = in.holdingIn(kDstX, kDstY, kDstW, kDstH);
    if (in.pressed(KEY_Y) || in.tappedIn(kDstX, kDstY, kDstW, kDstH)) {
        dst_ = !dst_;
        sound::play(Sfx::Toggle);
    }
    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void ZonePickerScene::drawTop(Gfx& g)
{
    int n = 0;
    const CityInfo& c = cityCatalog(&n)[list_.selected()];
    const int offset = c.utcOffset + (dst_ ? 60 : 0);

    g.setDepth(depth::kContent);
    g.textFit(c.name, 200, 40, 380, 1.0f, kInk, Align::Center);
    char buf[48];
    formatOffset(buf, sizeof buf, offset);
    g.text(buf, 200, 78, 0.65f, kAccentClock, Align::Center);

    g.setDepth(depth::kPanel);
    drawPanel(g, 30, 116, 340, 96);
    g.setDepth(depth::kContent);
    if (mode_ == HomeZone) {
        g.textWrapped("Pick the city whose time your 3DS clock is set to. PocketOS uses it "
                      "to work out the time in other cities.", 46, 126, 0.5f, kInkSoft, 310);
    } else if (settings().homeZoneSet) {
        // Preview the city's time now.
        const int home = settings().homeUtcOffset + (settings().homeDst ? 60 : 0);
        LocalTime t = rtc::fromMs((s64)rtc::nowMs() + (s64)(offset - home) * rtc::kMinuteMs);
        rtc::formatTime(buf, sizeof buf, t, settings().use24h);
        g.text("Time there now", 200, 128, 0.5f, kInkSoft, Align::Center);
        g.text(buf, 200, 150, 0.9f, kInk, Align::Center);
    }
    // Button prompts, centered.
    struct P { const char* key; const char* label; };
    const P ps[] = {{"\uE000", "Choose"}, {"\uE003", "Summer time"}, {"\uE001", "Back"}};
    constexpr float kScale = 0.42f, kGap = 14;
    float total = kGap * 2;
    for (const P& p : ps) total += g.textWidth(p.key, kScale * 1.3f) + 4 + g.textWidth(p.label, kScale);
    float x = 200 - total * 0.5f;
    for (const P& p : ps) x += drawPrompt(g, x, 218, p.key, p.label, kInkSoft, kScale) + kGap;
}

void ZonePickerScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text(mode_ == HomeZone ? "Choose your city" : "Choose a city", 44, 9, 0.55f, kInk);
    drawChip(g, kDstX, kDstY, kDstW, kDstH, dst_ ? "Summer time: on" : "Summer time: off",
             dst_, dstHeld_, kAccentClock);

    int n = 0;
    const CityInfo* cities = cityCatalog(&n);
    const int pressed = list_.pressedRow();
    list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        if (sel || i == pressed) g.roundRect(x + 2, y + 2, w - 10, h - 4, 8, sel ? fade(kAccentClock, 0.2f) : ui(hex(0xFFFFFF, 0x80)));
        g.text(cities[i].name, x + 12, y + (h - g.lineHeight(0.55f)) * 0.5f, 0.55f, kInk);
        char buf[24];
        formatOffset(buf, sizeof buf, cities[i].utcOffset + (dst_ ? 60 : 0));
        g.text(buf, x + w - 16, y + (h - g.lineHeight(0.45f)) * 0.5f, 0.45f, kInkSoft, Align::Right);
    });
}
