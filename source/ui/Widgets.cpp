#include "ui/Widgets.hpp"

#include <cmath>

#include "apps/Services.hpp"
#include "core/Clock.hpp"
#include "core/Settings.hpp"
#include "core/SystemStatus.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

void drawPanel(Gfx& g, float x, float y, float w, float h, float r)
{
    g.roundRect(x, y + 2, w, h, r, kShadow);
    g.roundRect(x, y, w, h, r, kPanelEdge);
    g.roundRectV(x + 1, y + 1.5f, w - 2, h - 2.5f, r - 1, ui(hex(0xFFFFFF, 0xC8)), ui(hex(0xF2F6FA, 0xB0)));
}

void drawButton(Gfx& g, float x, float y, float w, float h, const char* label,
                bool pressed, u32 accent)
{
    focus::add(x, y, w, h);
    const float r = h * 0.35f;
    const float lift = pressed ? 0.0f : 2.0f;
    g.roundRect(x, y + 2, w, h, r, kShadow);
    g.roundRectV(x, y + 2 - lift, w, h, r,
                 pressed ? lerp(accent, kInk, 0.15f) : lerp(accent, kWhite, 0.25f),
                 pressed ? lerp(accent, kInk, 0.25f) : accent);
    const float scale = 0.6f;
    g.text(label, x + w * 0.5f, y + 2 - lift + (h - g.lineHeight(scale)) * 0.5f, scale,
           kWhite, Align::Center);
}

void drawIconButton(Gfx& g, float x, float y, float w, float h, IconId icon, const char* label,
                    bool pressed, u32 accent)
{
    focus::add(x, y, w, h);
    const float r = h * 0.35f;
    const float lift = pressed ? 0.0f : 1.5f;
    const float top = y + 1.5f - lift;
    g.roundRect(x, y + 1.5f, w, h, r, kShadow);
    g.roundRectV(x, top, w, h, r,
                 pressed ? ui(hex(0xDDE7F0)) : ui(hex(0xFFFFFF, 0xF0)),
                 pressed ? ui(hex(0xCBD8E4)) : ui(hex(0xE8EFF5, 0xF0)));
    const float iconSize = h * 0.62f;
    const float scale = 0.5f;
    const float textW = g.textWidth(label, scale);
    const float total = iconSize + 4 + textW;
    const float left = x + (w - total) * 0.5f;
    drawIcon(g, icon, left + iconSize * 0.5f, top + h * 0.5f, iconSize, accent, ui(hex(0xF4F8FB)));
    g.text(label, left + iconSize + 4, top + (h - g.lineHeight(scale)) * 0.5f, scale, kInk);
}

namespace {

void drawWifi(Gfx& g, float x, float y, const SystemStatus& st)
{
    // Three bars of increasing height, bottom-aligned at y + 12. Whole
    // pixels only, so every bar is the same width on screen.
    x = std::round(x);
    y = std::round(y);
    for (int i = 0; i < 3; i++) {
        const float h = 4.0f + i * 3.0f;
        const bool lit = st.wifiConnected() && i < st.wifiBars();
        g.rect(x + i * 5.0f, y + 12 - h, 3, h, lit ? kInk : inkA(0x30));
    }
}

void drawBattery(Gfx& g, float x, float y, const SystemStatus& st)
{
    const float w = 22, h = 11;
    const int level = st.batteryLevel();
    u32 fill = st.charging() ? kGood : (level <= 1 ? kDanger : kInk);
    g.roundRect(x, y, w, h, 2.5f, inkA(0xB0));
    g.roundRect(x + 1.2f, y + 1.2f, w - 2.4f, h - 2.4f, 1.6f, ui(hex(0xF4F8FB)));
    g.rect(x + w, y + 3, 2, h - 6, inkA(0xB0));
    const float inner = w - 4.4f;
    const float fw = inner * (level / 5.0f);
    if (fw > 0) g.rect(x + 2.2f, y + 2.2f, fw, h - 4.4f, fill);
    if (st.charging()) {   // small lightning bolt
        float cx = x + w * 0.5f, cy = y + h * 0.5f;
        g.tri(cx + 1, cy - 5, cx - 3, cy + 1, cx, cy + 1, kWhite);
        g.tri(cx - 1, cy + 5, cx + 3, cy - 1, cx, cy - 1, kWhite);
    }
}

} // namespace

void drawStatusBar(Gfx& g, const char* title, const SystemStatus& status)
{
    const float W = g.width(), H = kStatusBarH;
    g.rectV(0, 0, W, H, ui(hex(0xFFFFFF, 0xE0)), ui(hex(0xF0F5F9, 0xC8)));
    g.rect(0, H - 1, W, 1, hex(0x9FB4C6, 0x80));
    g.rect(0, H, W, 1, ui(hex(0xFFFFFF, 0x90)));

    const float scale = 0.5f;
    const float ty = (H - g.lineHeight(scale)) * 0.5f;
    g.circle(9, H * 0.5f, 3.2f, kAccent);
    g.text(title, 17, ty, scale, kInk);

    char buf[32];
    LocalTime now = rtc::now();
    rtc::formatTime(buf, sizeof buf, now, settings().use24h);
    g.text(buf, W * 0.5f, ty, scale, kInk, Align::Center);

    // Badges for things running in the background, right to left.
    const s64 nowMs = (s64)rtc::nowMs();
    float bx = W - 54;
    const float badge = 0.45f;
    if (const CountdownTimer* t = services::soonestTimer(nowMs)) {
        rtc::formatDuration(buf, sizeof buf, t->remaining(nowMs) + 999);
        float w = g.textWidth(buf, badge);
        bx -= w;
        g.text(buf, bx, (H - g.lineHeight(badge)) * 0.5f, badge, hex(0xF0761C));
        bx -= 9;
        drawIcon(g, IconId::Timer, bx, H * 0.5f, 15, hex(0xF0761C), kWhite);
        bx -= 12;
    }
    if (services::stopwatch().running) {
        drawIcon(g, IconId::Stopwatch, bx, H * 0.5f, 15, hex(0x23A257), kWhite);
        bx -= 16;
    }
    if (services::nextAlarm(nowMs, nullptr)) {
        drawIcon(g, IconId::Clock, bx, H * 0.5f, 15, hex(0x2B72D2), kWhite);
    }

    drawWifi(g, W - 46, 4, status);
    drawBattery(g, W - 30, 4.5f, status);
}

void drawBackdrop(Gfx& g, float timeSec, float alpha)
{
    const float W = g.width(), H = g.height();
    const bool top = g.isTop();
    const u32 c0 = top ? kBgTop0 : kBgBottom0;
    const u32 c1 = top ? kBgTop1 : kBgBottom1;
    g.rectV(0, 0, W, H, fade(c0, alpha), fade(c1, alpha));

    // A slowly drifting grid gives the "futuristic" feel without distraction.
    // Each direction wraps on its own (a shared wrap made the horizontal
    // lines jump half a cell every few seconds), and lines sit on whole
    // pixels so they keep a constant brightness as they move.
    const float cell = 24.0f;
    const float t = fmodf(timeSec, 12.0f);   // one full cycle of both drifts; keeps floats small
    const float dx = std::floor(fmodf(t * 4.0f, cell));
    const float dy = std::floor(fmodf(t * 2.0f, cell));
    const u32 grid = fade(kGrid, alpha);
    for (float x = -cell + dx; x < W; x += cell) g.rect(x, 0, 1, H, grid);
    for (float y = -cell + dy; y < H; y += cell) g.rect(0, y, W, 1, grid);

    // Soft light bloom in the upper corner.
    g.circle(W * 0.82f, H * 0.08f, 90, fade(ui(hex(0xFFFFFF, 0x50)), alpha));
}

#include "core/Input.hpp"
#include "ui/Focus.hpp"

void drawSegmented(Gfx& g, float x, float y, float w, float h,
                   const char* const* labels, int count, int selected, u32 accent)
{
    for (int i = 0; i < count; i++) focus::add(x + w * i / count, y, w / count, h);
    const float r = h * 0.5f;
    g.roundRect(x, y, w, h, r, inkA(0x14));
    const float segW = w / count;
    if (selected >= 0 && selected < count) {
        g.roundRect(x + selected * segW + 2, y + 3, segW - 4, h - 4, r - 2, kShadow);
        g.roundRectV(x + selected * segW + 2, y + 2, segW - 4, h - 4, r - 2,
                     lerp(accent, kWhite, 0.2f), accent);
    }
    const float scale = 0.48f;
    for (int i = 0; i < count; i++) {
        g.text(labels[i], x + segW * (i + 0.5f), y + (h - g.lineHeight(scale)) * 0.5f, scale,
               i == selected ? kWhite : kInkSoft, Align::Center);
    }
}

int segmentedHit(const Input& in, float x, float y, float w, float h, int count)
{
    if (!in.tappedIn(x, y, w, h)) return -1;
    int i = (int)((in.x - x) / (w / count));
    return (i >= 0 && i < count) ? i : -1;
}

void drawToggle(Gfx& g, float x, float y, bool on, u32 accent, bool focusStop)
{
    const float w = 40, h = 22, r = h * 0.5f;
    if (focusStop) focus::add(x, y, w, h);
    g.roundRect(x, y, w, h, r, on ? accent : inkA(0x2A));
    const float kx = on ? x + w - r : x + r;
    g.circle(kx, y + r + 1, r - 2, kShadow);
    g.circle(kx, y + r, r - 2.5f, kWhite);
}

void drawChip(Gfx& g, float x, float y, float w, float h, const char* label,
              bool active, bool pressed, u32 accent)
{
    focus::add(x, y, w, h);
    const float r = h * 0.5f;
    if (active) {
        g.roundRectV(x, y, w, h, r, lerp(accent, kWhite, 0.2f), accent);
    } else {
        g.roundRect(x, y + 1, w, h, r, kShadow);
        g.roundRect(x, y, w, h, r, pressed ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    }
    const float scale = 0.45f;
    g.text(label, x + w * 0.5f, y + (h - g.lineHeight(scale)) * 0.5f, scale,
           active ? kWhite : kInk, Align::Center);
}

void drawIconChip(Gfx& g, float x, float y, float w, float h, IconId icon,
                  bool active, bool pressed, u32 accent)
{
    focus::add(x, y, w, h);
    const float r = h * 0.5f;
    u32 bg;
    if (active) {
        const u32 top = lerp(accent, kWhite, 0.2f);
        g.roundRectV(x, y, w, h, r, pressed ? lerp(top, kInk, 0.2f) : top, pressed ? lerp(accent, kInk, 0.2f) : accent);
        bg = accent;
    } else {
        bg = pressed ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8));
        g.roundRect(x, y + 1, w, h, r, kShadow);
        g.roundRect(x, y, w, h, r, bg);
    }
    drawIcon(g, icon, x + w * 0.5f, y + h * 0.5f, 32, active ? kWhite : kInk, bg);
}

void drawEmptyState(Gfx& g, float cx, float cy, const char* title, const char* hint)
{
    g.text(title, cx, cy - 16, 0.6f, kInkSoft, Align::Center);
    if (hint) g.text(hint, cx, cy + 6, 0.45f, fade(kInkSoft, 0.8f), Align::Center);
}

void drawHints(Gfx& g, const char* hints)
{
    const float scale = 0.42f;
    g.text(hints, g.width() - 8, g.height() - g.lineHeight(scale) - 3, scale, kInkSoft, Align::Right);
}

namespace {
// Keys with no system-font symbol (START, SELECT) are spelled out on a small key cap.
bool isWordKey(const char* button) { return button[0] && (unsigned char)button[0] < 0x80; }
}

float promptWidth(Gfx& g, const char* button, const char* label, float scale)
{
    const float bw = isWordKey(button) ? g.textWidth(button, scale * 0.72f) + 8 : g.textWidth(button, scale * 1.3f);
    return bw + 4 + g.textWidth(label, scale);
}

float drawPrompt(Gfx& g, float x, float y, const char* button, const char* label, u32 color, float scale)
{
    float bw;
    if (isWordKey(button)) {
        const float ks = scale * 0.72f, h = g.lineHeight(scale);
        bw = g.textWidth(button, ks) + 8;
        g.roundRect(x, y + 1, bw, h - 2, 4, fade(color, 0.18f));
        g.text(button, x + 4, y + (h - g.lineHeight(ks)) * 0.5f, ks, color);
    } else {
        const float bs = scale * 1.3f;
        bw = g.textWidth(button, bs);
        // Center the bigger symbol on the label's line.
        g.text(button, x, std::round(y - (g.lineHeight(bs) - g.lineHeight(scale)) * 0.5f), bs, color);
    }
    g.text(label, x + bw + 4, y, scale, color);
    return bw + 4 + g.textWidth(label, scale);
}

bool BackButton::update(const Input& in)
{
    held = in.holdingIn(x, y, w, h);
    return in.tappedIn(x, y, w, h);
}

void BackButton::draw(Gfx& g) const
{
    focus::add(x, y, w, h);
    const float r = h * 0.5f;
    g.roundRect(x, y + 1, w, h, r, kShadow);
    const u32 face = held ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8));
    g.roundRect(x, y, w, h, r, face);
    drawIcon(g, IconId::Back, x + w * 0.5f, y + h * 0.5f, 16, kInk, face | 0xFF000000u);   // cut-outs match the face
}
