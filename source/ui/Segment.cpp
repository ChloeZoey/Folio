#include "ui/Segment.hpp"

#include "ui/Gfx.hpp"

namespace {

// Bit order: a(top) b(upper right) c(lower right) d(bottom) e(lower left) f(upper left) g(middle)
enum : u8 { A = 1, B = 2, C = 4, D = 8, E = 16, F = 32, G = 64 };
constexpr u8 kDigits[10] = {
    A | B | C | D | E | F,         // 0
    B | C,                         // 1
    A | B | D | E | G,             // 2
    A | B | C | D | G,             // 3
    B | C | F | G,                 // 4
    A | C | D | F | G,             // 5
    A | C | D | E | F | G,         // 6
    A | B | C,                     // 7
    A | B | C | D | E | F | G,     // 8
    A | B | C | D | F | G,         // 9
};

u8 maskFor(char c)
{
    if (c >= '0' && c <= '9') return kDigits[c - '0'];
    if (c == '-') return G;
    return 0;
}

float colonWidth(const SegmentStyle& st) { return st.thickness * 1.6f; }

// Hexagonal segment between (x0,y0) and (x1,y1), axis-aligned.
void segment(Gfx& g, float x0, float y0, float x1, float y1, float t, u32 color)
{
    const float h = t * 0.5f;
    if (y0 == y1) {   // horizontal
        g.tri(x0, y0, x0 + h, y0 - h, x0 + h, y0 + h, color);
        g.rect(x0 + h, y0 - h, (x1 - x0) - t, t, color);
        g.tri(x1, y1, x1 - h, y1 - h, x1 - h, y1 + h, color);
    } else {          // vertical
        g.tri(x0, y0, x0 - h, y0 + h, x0 + h, y0 + h, color);
        g.rect(x0 - h, y0 + h, t, (y1 - y0) - t, color);
        g.tri(x1, y1, x1 - h, y1 - h, x1 + h, y1 - h, color);
    }
}

void digit(Gfx& g, u8 mask, float x, float y, const SegmentStyle& st)
{
    const float t = st.thickness;
    const float gap = t * 0.18f;
    // Segment centerlines are inset by half a thickness so the digit fits its box.
    const float l = x + t * 0.5f, r = x + st.digitW - t * 0.5f;
    const float top = y + t * 0.5f, mid = y + st.digitH * 0.5f, bot = y + st.digitH - t * 0.5f;

    auto pick = [&](u8 bit) { return (mask & bit) ? st.on : st.off; };
    segment(g, l + gap, top, r - gap, top, t, pick(A));
    segment(g, r, top + gap, r, mid - gap, t, pick(B));
    segment(g, r, mid + gap, r, bot - gap, t, pick(C));
    segment(g, l + gap, bot, r - gap, bot, t, pick(D));
    segment(g, l, mid + gap, l, bot - gap, t, pick(E));
    segment(g, l, top + gap, l, mid - gap, t, pick(F));
    segment(g, l + gap, mid, r - gap, mid, t, pick(G));
}

} // namespace

float segmentWidth(const char* s, const SegmentStyle& st)
{
    float w = 0;
    bool first = true;
    for (; *s; ++s) {
        if (!first) w += st.spacing;
        w += (*s == ':') ? colonWidth(st) : st.digitW;
        first = false;
    }
    return w;
}

float segmentDraw(Gfx& g, const char* s, float x, float y, const SegmentStyle& st, bool colonLit)
{
    const float startX = x;
    bool first = true;
    for (; *s; ++s) {
        if (!first) x += st.spacing;
        first = false;
        if (*s == ':') {
            const float cw = colonWidth(st);
            const float dot = st.thickness * 1.1f;
            const u32 c = colonLit ? st.on : st.off;
            g.rect(x + (cw - dot) * 0.5f, y + st.digitH * 0.30f - dot * 0.5f, dot, dot, c);
            g.rect(x + (cw - dot) * 0.5f, y + st.digitH * 0.70f - dot * 0.5f, dot, dot, c);
            x += cw;
        } else {
            digit(g, maskFor(*s), x, y, st);
            x += st.digitW;
        }
    }
    return x - startX;
}
