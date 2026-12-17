#include "ui/Icons.hpp"

#include <cmath>

#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

namespace {
constexpr float kPi = 3.14159265f;
}

void drawIcon(Gfx& g, IconId id, float cx, float cy, float size, u32 fg, u32 bg)
{
    const float u = size / 40.0f;   // one design unit

    switch (id) {
    case IconId::Clock:
        g.ring(cx, cy, 10.5f * u, 14.0f * u, fg);
        g.line(cx, cy + 1 * u, cx, cy - 8.5f * u, 2.6f * u, fg);
        g.line(cx - 1 * u, cy, cx + 6.5f * u, cy, 2.6f * u, fg);
        g.circle(cx, cy, 2.0f * u, fg);
        break;

    case IconId::Timer: {   // hourglass: sand mostly fallen
        const float w = 9.5f * u, h = 12.0f * u;
        g.rect(cx - 11 * u, cy - 15 * u, 22 * u, 3 * u, fg);
        g.rect(cx - 11 * u, cy + 12 * u, 22 * u, 3 * u, fg);
        g.tri(cx - w, cy - h, cx + w, cy - h, cx, cy, theme::fade(fg, 0.45f));
        g.tri(cx - w * 0.45f, cy - h * 0.45f, cx + w * 0.45f, cy - h * 0.45f, cx, cy, fg);
        g.tri(cx - w, cy + h, cx + w, cy + h, cx, cy, fg);
        break;
    }

    case IconId::Stopwatch:
        g.rect(cx - 3 * u, cy - 17 * u, 6 * u, 4 * u, fg);
        g.line(cx + 10 * u, cy - 9 * u, cx + 13 * u, cy - 12 * u, 3 * u, fg);
        g.ring(cx, cy + 2 * u, 10 * u, 13.5f * u, fg);
        g.line(cx, cy + 2 * u, cx + 5 * u, cy - 4 * u, 2.6f * u, fg);
        g.circle(cx, cy + 2 * u, 2.0f * u, fg);
        break;

    case IconId::Calculator: {
        g.roundRect(cx - 11 * u, cy - 15 * u, 22 * u, 30 * u, 3 * u, fg);
        g.rect(cx - 8 * u, cy - 12 * u, 16 * u, 6 * u, bg);
        const float k = 3.6f * u;
        for (int row = 0; row < 3; row++)
            for (int col = 0; col < 3; col++)
                g.rect(cx - 7.8f * u + col * 6 * u, cy - 2.5f * u + row * 5.6f * u, k, k, bg);
        break;
    }

    case IconId::Contacts:
        g.circle(cx, cy - 6 * u, 6.5f * u, fg);
        g.pie(cx, cy + 14 * u, 11.5f * u, kPi, 2 * kPi, fg);
        break;

    case IconId::Notes:
        g.roundRect(cx - 11 * u, cy - 14 * u, 22 * u, 28 * u, 2.5f * u, fg);
        for (int i = 0; i < 4; i++) {
            float w = (i == 3) ? 9 * u : 15 * u;
            g.rect(cx - 7.5f * u, cy - 8 * u + i * 5 * u, w, 1.8f * u, bg);
        }
        break;

    case IconId::Calendar:
        g.roundRect(cx - 13 * u, cy - 11 * u, 26 * u, 25 * u, 3 * u, fg);
        g.rect(cx - 13 * u, cy - 6 * u, 26 * u, 2 * u, bg);
        g.rect(cx - 8 * u, cy - 15 * u, 3 * u, 7 * u, fg);
        g.rect(cx + 5 * u, cy - 15 * u, 3 * u, 7 * u, fg);
        for (int row = 0; row < 2; row++)
            for (int col = 0; col < 3; col++)
                g.rect(cx - 8.5f * u + col * 6.5f * u, cy - 0.5f * u + row * 6 * u, 4 * u, 4 * u, bg);
        break;

    case IconId::Todo:
        for (int i = 0; i < 3; i++) {
            float y = cy - 10 * u + i * 10 * u;
            float bx = cx - 14 * u;
            g.roundRect(bx, y - 3.5f * u, 7 * u, 7 * u, 1.5f * u, fg);
            if (i == 0) {
                g.line(bx + 1.5f * u, y, bx + 3 * u, y + 2 * u, 1.6f * u, bg);
                g.line(bx + 3 * u, y + 2 * u, bx + 5.5f * u, y - 2 * u, 1.6f * u, bg);
            } else {
                g.rect(bx + 1.6f * u, y - 1.9f * u, 3.8f * u, 3.8f * u, bg);
            }
            g.rect(cx - 4 * u, y - 1.3f * u, (i == 0 ? 12 : 17) * u, 2.6f * u,
                   i == 0 ? theme::fade(fg, 0.55f) : fg);
        }
        break;

    case IconId::Settings:
        for (int i = 0; i < 4; i++) {
            float a = i * kPi / 4;
            float dx = cosf(a) * 14 * u, dy = sinf(a) * 14 * u;
            g.line(cx - dx, cy - dy, cx + dx, cy + dy, 5 * u, fg);
        }
        g.circle(cx, cy, 10.5f * u, fg);
        g.circle(cx, cy, 4.5f * u, bg);
        break;

    case IconId::Find:
        g.ring(cx - 3 * u, cy - 3 * u, 6.5f * u, 10 * u, fg);
        g.line(cx + 4 * u, cy + 4 * u, cx + 12 * u, cy + 12 * u, 4.5f * u, fg);
        break;

    case IconId::Lock:
        g.ring(cx, cy - 5 * u, 5.5f * u, 9 * u, fg);
        g.roundRect(cx - 11 * u, cy - 3 * u, 22 * u, 17 * u, 2.5f * u, fg);
        g.circle(cx, cy + 4 * u, 2.6f * u, bg);
        g.rect(cx - 1.1f * u, cy + 4 * u, 2.2f * u, 5 * u, bg);
        break;

    case IconId::Back:
        g.line(cx - 10 * u, cy, cx + 11 * u, cy, 4 * u, fg);
        g.line(cx - 11 * u, cy + 1.2f * u, cx - 1 * u, cy - 9 * u, 4 * u, fg);
        g.line(cx - 11 * u, cy - 1.2f * u, cx - 1 * u, cy + 9 * u, 4 * u, fg);
        break;
    }
}

void drawAppTile(Gfx& g, IconId id, float x, float y, float size, u32 colorTop, u32 colorBottom)
{
    const float r = size * 0.24f;
    g.roundRect(x, y + size * 0.06f, size, size, r, theme::kShadow);
    g.roundRectV(x, y, size, size, r, colorTop, colorBottom);
    // Gloss highlight across the top half, like the 3DS menu icons.
    g.roundRectV(x + 2, y + 2, size - 4, size * 0.48f, r - 2,
                 theme::hex(0xFFFFFF, 0x66), theme::hex(0xFFFFFF, 0x08));
    drawIcon(g, id, x + size * 0.5f, y + size * 0.5f, size * 0.78f,
             theme::kWhite, theme::lerp(colorTop, colorBottom, 0.5f));
}
