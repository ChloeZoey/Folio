#include "ui/RadialMenu.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "apps/AppRegistry.hpp"
#include "apps/CalendarScene.hpp"
#include "apps/FindScene.hpp"
#include "apps/NotesScene.hpp"
#include "apps/Services.hpp"
#include "apps/TodoScene.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Input.hpp"
#include "core/Lock.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {

constexpr float kPi = 3.14159265f;

// The C-stick reads roughly -150..150. libctru keeps its position current on
// a New 3DS (hidInit starts ir:rst there); elsewhere it stays at 0,0.
constexpr float kStickRange = 140.0f;
constexpr float kOpenAt = 0.3f;     // pushed this far: the wheel appears
constexpr float kPickAt = 0.6f;     // this far: the slice it points at is picked
constexpr float kCenterAt = 0.2f;   // back under this: let go (run the pick, or cancel)
constexpr u32 kStickKeys = KEY_CSTICK_RIGHT | KEY_CSTICK_LEFT | KEY_CSTICK_UP | KEY_CSTICK_DOWN;

constexpr float kFadeIn = 0.12f, kFadeOut = 0.18f;   // seconds

// Wheel on the touch screen.
constexpr float kCX = Gfx::kBottomW * 0.5f, kCY = Gfx::kH * 0.5f;
constexpr float kOuterR = 106.0f, kHubR = 30.0f, kTileR = 70.0f, kTile = 34.0f;

// Slices clockwise from straight up, so each sits where the stick points.
enum class Act { Home, NewTask, NewNote, NewEvent, Find, Stopwatch, Timer, Lock };
constexpr Act kActs[RadialMenu::kSlices] = {
    Act::Home, Act::NewTask, Act::NewNote, Act::NewEvent, Act::Find, Act::Stopwatch, Act::Timer, Act::Lock,
};

const AppInfo* appInfo(const char* name)
{
    const int i = apps::find(name);
    return i >= 0 ? &apps::get(i) : nullptr;
}

const char* label(Act a)
{
    switch (a) {
    case Act::Home: return "Home";
    case Act::NewTask: return "New task";
    case Act::NewNote: return "New note";
    case Act::NewEvent: return "New event";
    case Act::Find: return "Find";
    case Act::Stopwatch: return services::stopwatch().running ? "Stop stopwatch" : "Start stopwatch";
    case Act::Timer: return "Timer";
    case Act::Lock: return "Lock now";
    }
    return "";
}

bool available(Act a, App& app)
{
    if (a == Act::Home) return app.depth() > 1;
    if (a == Act::Lock) return lock::enabled();
    return true;
}

// Glyph and tile colors for a slice.
void look(Act a, IconId& icon, u32& top, u32& bottom)
{
    const char* appName = nullptr;
    switch (a) {
    case Act::NewTask: appName = "To-Do"; icon = IconId::Todo; break;
    case Act::NewNote: appName = "Notes"; icon = IconId::Notes; break;
    case Act::NewEvent: appName = "Calendar"; icon = IconId::Calendar; break;
    case Act::Stopwatch: appName = "Stopwatch"; icon = IconId::Stopwatch; break;
    case Act::Timer: appName = "Timer"; icon = IconId::Timer; break;
    case Act::Find: icon = IconId::Find; break;
    case Act::Lock: icon = IconId::Lock; break;
    case Act::Home: icon = IconId::Back; break;   // tile drawn with a house instead
    }
    if (const AppInfo* info = appName ? appInfo(appName) : nullptr) {
        top = info->colorTop;
        bottom = info->colorBottom;
    } else if (a == Act::Lock) {
        top = hex(0x8B98A8);
        bottom = hex(0x55627A);
    } else {
        top = hex(0x4FC6E6);
        bottom = kAccentDeep;
    }
}

// Like drawAppTile, centered, with a fade (and a house for Home).
void tile(Gfx& g, Act a, float cx, float cy, float size, float alpha, float dim)
{
    IconId icon;
    u32 top, bottom;
    look(a, icon, top, bottom);
    top = lerp(top, hex(0x9AA6B2), dim);
    bottom = lerp(bottom, hex(0x6E7A86), dim);
    const float x = cx - size * 0.5f, y = cy - size * 0.5f, r = size * 0.24f;
    g.roundRect(x, y + size * 0.06f, size, size, r, fade(kShadow, alpha));
    g.roundRectV(x, y, size, size, r, fade(top, alpha), fade(bottom, alpha));
    g.roundRectV(x + 2, y + 2, size - 4, size * 0.48f, r - 2, fade(hex(0xFFFFFF, 0x66), alpha), fade(hex(0xFFFFFF, 0x08), alpha));
    const u32 fg = fade(kWhite, alpha), bg = fade(lerp(top, bottom, 0.5f), alpha);
    if (a == Act::Home) {
        const float u = size / 32.0f;
        g.tri(cx - 10 * u, cy - 1 * u, cx + 10 * u, cy - 1 * u, cx, cy - 10 * u, fg);   // roof
        g.rect(cx - 7 * u, cy - 1 * u, 14 * u, 10 * u, fg);
        g.rect(cx - 2 * u, cy + 3 * u, 4 * u, 6 * u, bg);                             // door
    } else {
        drawIcon(g, icon, cx, cy, std::round(size * 0.76f), fg, bg);
    }
    // "+" badge on the actions that make something new.
    if (a == Act::NewTask || a == Act::NewNote || a == Act::NewEvent) {
        const float bx = x + size - 3, by = y + 3, br = size * 0.2f;
        g.circle(bx, by, br, fade(kWhite, alpha));
        g.rect(bx - br * 0.55f, by - 1, br * 1.1f, 2, fade(bottom, alpha));
        g.rect(bx - 1, by - br * 0.55f, 2, br * 1.1f, fade(bottom, alpha));
    }
}

// Opens an app from the launcher, the way START then tapping its tile would.
// Returns the new scene (owned by App's stack) so its "new item" editor can be
// queued right behind it.
template <typename T> T* openApp(App& app)
{
    if (app.depth() > 1) app.goHome();
    auto scene = std::make_unique<T>();
    T* raw = scene.get();
    sound::play(Sfx::Open);
    app.push(std::move(scene));
    return raw;
}

void openByName(App& app, const char* name)
{
    const int i = apps::find(name);
    if (i < 0) return;
    if (app.depth() > 1) app.goHome();
    sound::play(Sfx::Open);
    app.push(apps::create(i));
}

} // namespace

bool RadialMenu::update(App& app, const Input& in, float dt, bool allowed)
{
    // Fade toward open/closed.
    if (open_) alpha_ = std::min(1.0f, alpha_ + dt / kFadeIn);
    else {
        alpha_ = std::max(0.0f, alpha_ - dt / kFadeOut);
        if (alpha_ <= 0) fired_ = -1;
    }

    circlePosition pos{};
    hidCstickRead(&pos);
    float x = pos.dx / kStickRange, y = -pos.dy / kStickRange;
    if (x == 0 && y == 0 && (in.held & kStickKeys)) {   // digital only: use the directions
        x = (in.held & KEY_CSTICK_RIGHT ? 1.0f : 0.0f) - (in.held & KEY_CSTICK_LEFT ? 1.0f : 0.0f);
        y = (in.held & KEY_CSTICK_DOWN ? 1.0f : 0.0f) - (in.held & KEY_CSTICK_UP ? 1.0f : 0.0f);
    }
    float mag = sqrtf(x * x + y * y);
    if (mag > 1.0f) { x /= mag; y /= mag; mag = 1.0f; }
    sx_ = x;
    sy_ = y;

    if (mag < kCenterAt) needCenter_ = false;
    if (!allowed) {
        if (open_) close(false);
        if (mag >= kOpenAt) needCenter_ = true;   // pushed where it can't open: wait for a fresh push
        return false;
    }

    if (!open_) {
        if (needCenter_ || mag < kOpenAt) return false;
        open_ = true;
        sel_ = -1;
        fired_ = -1;
        sound::play(Sfx::Tap);
    }

    if (in.pressed(KEY_B)) {
        sound::play(Sfx::Close);
        close(true);
        return true;
    }
    if (mag >= kPickAt) {
        // Angle clockwise from straight up, in slices.
        float turns = atan2f(x, -y) / (2.0f * kPi);
        if (turns < 0) turns += 1.0f;
        const int s = (int)std::floor(turns * kSlices + 0.5f) % kSlices;
        if (s != sel_ && sel_ >= 0) sound::play(Sfx::Tap);   // the first pick is heard with the opening
        sel_ = s;
    }
    if (mag < kCenterAt || in.pressed(KEY_A)) {
        const int s = sel_;
        close(in.pressed(KEY_A));
        if (s >= 0) activate(app, s);
    }
    return true;   // the scene below gets no input while the wheel is up
}

void RadialMenu::close(bool needCenter)
{
    open_ = false;
    fired_ = sel_;
    sel_ = -1;
    needCenter_ = needCenter;
}

void RadialMenu::activate(App& app, int slice)
{
    const Act a = kActs[slice];
    if (!available(a, app)) {
        if (a == Act::Lock) app.toast("Set a PIN or pattern in Settings first");
        fired_ = -1;
        return;
    }
    switch (a) {
    case Act::Home: app.goHome(); break;
    case Act::NewTask: openApp<TodoScene>(app)->quickAdd(app); break;
    case Act::NewNote: openApp<NotesScene>(app)->newTextNote(app); break;
    case Act::NewEvent: openApp<CalendarScene>(app)->newEvent(app); break;
    case Act::Find: openApp<FindScene>(app); break;
    case Act::Timer: openByName(app, "Timer"); break;
    case Act::Lock:
        sound::play(Sfx::Close);
        app.lockNow();
        break;
    case Act::Stopwatch: {
        // Same as Start/Stop in the Stopwatch app, without leaving this screen.
        Stopwatch& sw = services::stopwatch();
        const s64 now = (s64)rtc::nowMs();
        if (sw.running) {
            sw.accumulatedMs += now - sw.startMs;
            sw.running = false;
        } else {
            sw.startMs = now;
            sw.running = true;
        }
        services::saveStopwatch();
        sound::play(Sfx::Toggle);
        char t[24], msg[48];
        rtc::formatDuration(t, sizeof t, sw.elapsed(now), true);
        snprintf(msg, sizeof msg, sw.running ? "Stopwatch running (%s)" : "Stopwatch stopped at %s", t);
        app.toast(msg);
        break;
    }
    }
}

void RadialMenu::draw(Gfx& g, App& app) const
{
    if (alpha_ <= 0) return;
    const float a = alpha_;
    const int lit = open_ ? sel_ : fired_;
    g.setDepth(0.0f);
    g.resetClip();
    g.rect(0, 0, g.width(), g.height(), fade(hex(0x0E1A26, 0xA0), a));

    if (g.isTop()) {
        // What letting go will do.
        const float cx = Gfx::kTopW * 0.5f, cy = Gfx::kH * 0.5f;
        const float w = 280, h = 84, x = cx - w * 0.5f, y = cy - h * 0.5f;
        g.setDepth(depth::kPanel);
        g.roundRect(x, y + 3, w, h, 16, fade(kShadow, a));
        g.roundRectV(x, y, w, h, 16, fade(ui(hex(0xFFFFFF, 0xF6)), a), fade(ui(hex(0xEEF3F8, 0xF6)), a));
        g.setDepth(depth::kContent);
        if (lit >= 0) {
            const Act act = kActs[lit];
            const bool ok = available(act, app);
            tile(g, act, x + 42, cy, 44, a, ok ? 0.0f : 1.0f);
            g.text(label(act), x + 76, y + 18, 0.7f, fade(ok ? kInk : kInkSoft, a));
            const char* hint = act == Act::Lock && !ok ? "No PIN or pattern set"
                             : act == Act::Home && !ok ? "Already home"
                             : "Let go to choose  \xEE\x80\x81 Cancel";
            g.text(hint, x + 76, y + 48, 0.45f, fade(kInkSoft, a));
        } else {
            g.text("Quick menu", cx, y + 18, 0.7f, fade(kInk, a), Align::Center);
            g.text("Point the C-stick at an action", cx, y + 48, 0.45f, fade(kInkSoft, a), Align::Center);
        }
        g.setDepth(0.0f);
        return;
    }

    // The wheel: a disc of slices around a hub that shows the stick.
    g.circle(kCX, kCY + 3, kOuterR, fade(kShadow, a));
    g.circle(kCX, kCY, kOuterR, fade(ui(hex(0xFFFFFF, 0xF0)), a));
    const float step = 2.0f * kPi / kSlices;
    for (int i = 0; i < kSlices; i++) {
        const float mid = -kPi * 0.5f + i * step;
        if (i == lit) g.pie(kCX, kCY, kOuterR - 3, mid - step * 0.5f, mid + step * 0.5f, fade(withAlpha(kAccent, 0x50), a));
        const float edge = mid + step * 0.5f;
        g.line(kCX + cosf(edge) * (kHubR + 4), kCY + sinf(edge) * (kHubR + 4),
               kCX + cosf(edge) * (kOuterR - 6), kCY + sinf(edge) * (kOuterR - 6), 1.0f, fade(inkA(0x18), a));
    }
    for (int i = 0; i < kSlices; i++) {
        const float mid = -kPi * 0.5f + i * step;
        const Act act = kActs[i];
        const float size = i == lit ? kTile + 6 : kTile;
        tile(g, act, kCX + cosf(mid) * kTileR, kCY + sinf(mid) * kTileR, size, a, available(act, app) ? 0.0f : 0.7f);
    }
    g.circle(kCX, kCY, kHubR, fade(ui(hex(0xE4EBF2)), a));
    g.ring(kCX, kCY, kHubR - 1, kHubR, fade(inkA(0x20), a));
    if (open_)
        g.circle(kCX + sx_ * (kHubR - 9), kCY + sy_ * (kHubR - 9), 7, fade(sel_ >= 0 ? kAccentDeep : kInkSoft, a));
}
