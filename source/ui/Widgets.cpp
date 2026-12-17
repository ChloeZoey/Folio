#include "ui/Widgets.hpp"

#include <cmath>

#include "core/Clock.hpp"
#include "core/SystemStatus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

void drawPanel(Gfx& g, float x, float y, float w, float h, float r)
{
    g.roundRect(x, y + 2, w, h, r, kShadow);
    g.roundRect(x, y, w, h, r, kPanelEdge);
    g.roundRectV(x + 1, y + 1.5f, w - 2, h - 2.5f, r - 1, hex(0xFFFFFF, 0xC8), hex(0xF2F6FA, 0xB0));
}

void drawButton(Gfx& g, float x, float y, float w, float h, const char* label,
                bool pressed, u32 accent)
{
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
    const float r = h * 0.35f;
    const float lift = pressed ? 0.0f : 1.5f;
    const float top = y + 1.5f - lift;
    g.roundRect(x, y + 1.5f, w, h, r, kShadow);
    g.roundRectV(x, top, w, h, r,
                 pressed ? hex(0xDDE7F0) : hex(0xFFFFFF, 0xF0),
                 pressed ? hex(0xCBD8E4) : hex(0xE8EFF5, 0xF0));
    const float iconSize = h * 0.62f;
    const float scale = 0.5f;
    const float textW = g.textWidth(label, scale);
    const float total = iconSize + 4 + textW;
    const float left = x + (w - total) * 0.5f;
    drawIcon(g, icon, left + iconSize * 0.5f, top + h * 0.5f, iconSize, accent, hex(0xF4F8FB));
    g.text(label, left + iconSize + 4, top + (h - g.lineHeight(scale)) * 0.5f, scale, kInk);
}

namespace {

void drawWifi(Gfx& g, float x, float y, const SystemStatus& st)
{
    // Three bars of increasing height, bottom-aligned at y + 12.
    for (int i = 0; i < 3; i++) {
        float h = 4.0f + i * 3.5f;
        bool lit = st.wifiConnected() && i < st.wifiBars();
        g.rect(x + i * 4.5f, y + 12 - h, 3, h, lit ? kInk : hex(0x24303C, 0x30));
    }
}

void drawBattery(Gfx& g, float x, float y, const SystemStatus& st)
{
    const float w = 22, h = 11;
    const int level = st.batteryLevel();
    u32 fill = st.charging() ? kGood : (level <= 1 ? kDanger : kInk);
    g.roundRect(x, y, w, h, 2.5f, hex(0x24303C, 0xB0));
    g.roundRect(x + 1.2f, y + 1.2f, w - 2.4f, h - 2.4f, 1.6f, hex(0xF4F8FB));
    g.rect(x + w, y + 3, 2, h - 6, hex(0x24303C, 0xB0));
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
    g.rectV(0, 0, W, H, hex(0xFFFFFF, 0xE0), hex(0xF0F5F9, 0xC8));
    g.rect(0, H - 1, W, 1, hex(0x9FB4C6, 0x80));
    g.rect(0, H, W, 1, hex(0xFFFFFF, 0x90));

    const float scale = 0.5f;
    const float ty = (H - g.lineHeight(scale)) * 0.5f;
    g.circle(9, H * 0.5f, 3.2f, kAccent);
    g.text(title, 17, ty, scale, kInk);

    char buf[32];
    LocalTime now = rtc::now();
    rtc::formatTime(buf, sizeof buf, now, false);
    g.text(buf, W * 0.5f, ty, scale, kInk, Align::Center);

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
    const float cell = 24.0f;
    const float drift = fmodf(timeSec * 4.0f, cell);
    const u32 grid = fade(kGrid, alpha);
    for (float x = -cell + drift; x < W; x += cell) g.rect(x, 0, 1, H, grid);
    for (float y = -cell + drift * 0.5f; y < H; y += cell) g.rect(0, y, W, 1, grid);

    // Soft light bloom in the upper corner.
    g.circle(W * 0.82f, H * 0.08f, 90, fade(hex(0xFFFFFF, 0x50), alpha));
}
