#include "games/CardArt.hpp"

#include <algorithm>

#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace cards {

const u32 kRed = hex(0xD7313E);

namespace {
// Unit circle in 12 steps (an octant table would do; 12 keeps blobs round).
constexpr int kSeg = 12;
const float kCos[kSeg + 1] = {1, 0.866025f, 0.5f, 0, -0.5f, -0.866025f, -1, -0.866025f, -0.5f, 0, 0.5f, 0.866025f, 1};
const float kSin[kSeg + 1] = {0, 0.5f, 0.866025f, 1, 0.866025f, 0.5f, 0, -0.5f, -0.866025f, -1, -0.866025f, -0.5f, 0};

void blob(Gfx& g, float cx, float cy, float r, u32 c)
{
    const int step = r < 4 ? 2 : 1;   // small lobes: 6 sides are plenty
    for (int i = 0; i < kSeg; i += step)
        g.tri(cx, cy, cx + kCos[i] * r, cy + kSin[i] * r, cx + kCos[i + step] * r, cy + kSin[i + step] * r, c);
}

// A rounded rectangle with 3-step corners, from rects and triangles.
void shape(Gfx& g, float x, float y, float w, float h, float r, u32 c)
{
    g.rect(x + r, y, w - 2 * r, h, c);
    g.rect(x, y + r, r, h - 2 * r, c);
    g.rect(x + w - r, y + r, r, h - 2 * r, c);
    const float cx[4] = {x + r, x + w - r, x + w - r, x + r}, cy[4] = {y + r, y + r, y + h - r, y + h - r};
    for (int k = 0; k < 4; k++) {
        const int q = (k == 0 ? 6 : k == 1 ? 9 : k == 2 ? 0 : 3);   // the quarter, as a start step
        for (int i = 0; i < 3; i++) {
            const int a = q + i, b = q + i + 1;
            g.tri(cx[k], cy[k], cx[k] + kCos[a] * r, cy[k] + kSin[a] * r, cx[k] + kCos[b] * r, cy[k] + kSin[b] * r, c);
        }
    }
}

u32 faceColor() { return g_dark ? hex(0xDDE4EB) : hex(0xFFFFFF); }
u32 edgeColor() { return g_dark ? hex(0x0B1117) : hex(0xA9B6C3); }
const u32 kBlack = hex(0x1E2A36);
} // namespace

const char* rankName(int rank)
{
    static const char* const k[13] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    return k[rank];
}

void suit(Gfx& g, int s, float cx, float cy, float size, u32 c)
{
    const float u = size;
    switch (s) {
    case 0:   // spade: a point up, two lobes, a stem
        g.tri(cx - 0.47f * u, cy + 0.06f * u, cx + 0.47f * u, cy + 0.06f * u, cx, cy - 0.5f * u, c);
        g.tri(cx - 0.47f * u, cy + 0.06f * u, cx - 0.36f * u, cy - 0.14f * u, cx, cy - 0.5f * u, c);
        g.tri(cx + 0.47f * u, cy + 0.06f * u, cx + 0.36f * u, cy - 0.14f * u, cx, cy - 0.5f * u, c);
        blob(g, cx - 0.23f * u, cy + 0.1f * u, 0.25f * u, c);
        blob(g, cx + 0.23f * u, cy + 0.1f * u, 0.25f * u, c);
        g.tri(cx, cy + 0.05f * u, cx - 0.17f * u, cy + 0.5f * u, cx + 0.17f * u, cy + 0.5f * u, c);
        break;
    case 1:   // heart: two lobes and a point down
        blob(g, cx - 0.23f * u, cy - 0.16f * u, 0.26f * u, c);
        blob(g, cx + 0.23f * u, cy - 0.16f * u, 0.26f * u, c);
        g.tri(cx - 0.485f * u, cy - 0.08f * u, cx + 0.485f * u, cy - 0.08f * u, cx, cy + 0.46f * u, c);
        break;
    case 2:   // diamond
        g.tri(cx - 0.38f * u, cy, cx + 0.38f * u, cy, cx, cy - 0.5f * u, c);
        g.tri(cx - 0.38f * u, cy, cx + 0.38f * u, cy, cx, cy + 0.5f * u, c);
        break;
    default:   // club: three lobes and a stem
        blob(g, cx, cy - 0.24f * u, 0.22f * u, c);
        blob(g, cx - 0.24f * u, cy + 0.07f * u, 0.22f * u, c);
        blob(g, cx + 0.24f * u, cy + 0.07f * u, 0.22f * u, c);
        g.rect(cx - 0.12f * u, cy - 0.1f * u, 0.24f * u, 0.24f * u, c);
        g.tri(cx, cy, cx - 0.18f * u, cy + 0.5f * u, cx + 0.18f * u, cy + 0.5f * u, c);
        break;
    }
}

void face(Gfx& g, int card, float x, float y, float w, float h, float shown)
{
    const int s = card / 13, r = card % 13;
    const u32 ink = (s == 1 || s == 2) ? kRed : kBlack;
    const float k = h / 54.0f;   // 1 at table size
    const float rad = std::min(3.5f * k, 6.0f);
    shape(g, x, y, w, h, rad, edgeColor());
    shape(g, x + 1, y + 1, w - 2, h - 2, rad - 1, faceColor());

    // Corner: rank, and the suit beside it.
    // In a squeezed column only a sliver shows: a smaller rank, nudged up.
    const bool sliver = shown < 13 * k;
    const float ts = (sliver ? 0.44f : 0.5f) * k * (r == 9 ? 0.92f : 1.0f);
    const char* name = rankName(r);
    g.text(name, x + 3 * k, y + (sliver ? -1.0f : 0.5f) * k, ts, ink);
    suit(g, s, x + w - 8.5f * k, y + 8 * k, 9.5f * k, ink);
    if (shown < h * 0.45f) return;

    // The middle: one big suit, or for court cards their letter in a frame.
    const float mx = x + w * 0.5f, my = y + h * 0.62f;
    if (r >= 10) {
        g.rect(x + 6 * k, y + 19 * k, w - 12 * k, h - 24 * k, fade(ink, 0.12f));
        g.text(name, mx, my - g.lineHeight(0.8f * k) * 0.5f, 0.8f * k, ink, Align::Center);
        suit(g, s, x + 11 * k, y + h - 10 * k, 7 * k, ink);
    } else {
        suit(g, s, mx, my, w * 0.5f, ink);
    }
}

void back(Gfx& g, float x, float y, float w, float h, float shown, u32 color)
{
    const float k = h / 54.0f;
    const float rad = std::min(3.5f * k, 6.0f);
    shape(g, x, y, w, h, rad, g_dark ? hex(0x0B1117) : lerp(color, hex(0x000000), 0.35f));
    shape(g, x + 1, y + 1, w - 2, h - 2, rad - 1, color);
    // A light frame and, when it shows, a diamond in the middle.
    const u32 hi = lerp(color, kWhite, 0.35f);
    g.rect(x + 3, y + 3, w - 6, 1, hi);
    if (shown < h * 0.45f) return;
    g.rect(x + 3, y + h - 4, w - 6, 1, hi);
    g.rect(x + 3, y + 3, 1, h - 6, hi);
    g.rect(x + w - 4, y + 3, 1, h - 6, hi);
    const float cx = x + w * 0.5f, cy = y + h * 0.5f, d = w * 0.22f;
    g.tri(cx - d, cy, cx + d, cy, cx, cy - d * 1.4f, hi);
    g.tri(cx - d, cy, cx + d, cy, cx, cy + d * 1.4f, hi);
}

void slot(Gfx& g, float x, float y, float w, float h)
{
    shape(g, x, y, w, h, 4, inkA(0x16));
    shape(g, x + 1.5f, y + 1.5f, w - 3, h - 3, 3, ui(hex(0xFFFFFF, 0x40)));
}

} // namespace cards
