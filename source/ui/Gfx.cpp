#include "ui/Gfx.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>

#include "core/Utf8.hpp"
#include "ui/Theme.hpp"

namespace {
constexpr float kPi = 3.14159265f;
constexpr size_t kTextBufGlyphs = 4096;
}

void Gfx::init()
{
    buf_ = C2D_TextBufNew(kTextBufGlyphs);
    if (R_SUCCEEDED(fontEnsureMapped())) {
        lineFeed_ = (float)fontGetInfo(nullptr)->lineFeed;
    }
    // Calibrate glyph-table widths against citro2d's own measurement.
    const std::string probe = "The quick brown fox, 0123456789!";
    float raw = 0;
    for (size_t i = 0; i < probe.size(); i++) {
        raw += fontGetCharWidthInfo(nullptr, fontGlyphIndexFromCodePoint(nullptr, (u8)probe[i]))->charWidth;
    }
    const float real = textWidth(probe.c_str(), 1.0f);
    if (raw > 0 && real > 0) widthScale_ = real / raw;
    C2D_TextBufClear(buf_);
}

float Gfx::charWidth(u32 cp, float scale) const
{
    if (cp == '\n') return 0;
    return fontGetCharWidthInfo(nullptr, fontGlyphIndexFromCodePoint(nullptr, cp))->charWidth * widthScale_ * scale;
}

float Gfx::measure(const std::string& s, size_t from, size_t to, float scale) const
{
    float w = 0;
    for (size_t i = from; i < to && i < s.size();) {
        size_t n = 1;
        w += charWidth(utf8::decode(s, i, &n), scale);
        i += n;
    }
    return w;
}

void Gfx::fini()
{
    if (buf_) C2D_TextBufDelete(buf_);
    buf_ = nullptr;
}

void Gfx::beginFrame()
{
    C2D_TextBufClear(buf_);
}

void Gfx::beginScreen(C3D_RenderTarget* target, bool top, float eye, u32 clearColor)
{
    C2D_TargetClear(target, clearColor);
    C2D_SceneBegin(target);
    C2D_ViewReset();
    top_ = top;
    eye_ = eye;
    setDepth(0.0f);
    unclip();
}

void Gfx::beginOffscreen(C3D_RenderTarget* target)
{
    C2D_SceneBegin(target);
    C2D_ViewReset();
    top_ = false;
    eye_ = 0.0f;
    setDepth(0.0f);
}

void Gfx::image(const C2D_Image& img, float x, float y, float sx, float sy)
{
    C2D_DrawImageAt(img, x + ox_, y, 0.0f, nullptr, sx, sy);
}

void Gfx::clip(float x, float y, float w, float h)
{
    // The 3DS framebuffers are rotated 90 degrees: screen x runs along the
    // framebuffer's height, and screen y runs (reversed) along its width.
    C2D_Flush();
    x += ox_;
    const float W = width();
    auto clampU = [](float v, float hi) { return (u32)std::clamp(v, 0.0f, hi); };
    C3D_SetScissor(GPU_SCISSOR_NORMAL,
                   clampU(kH - (y + h), kH), clampU(W - (x + w), W),
                   clampU(kH - y, kH), clampU(W - x, W));
}

void Gfx::unclip()
{
    C2D_Flush();
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
}

// --- shapes ---------------------------------------------------------------

void Gfx::rect(float x, float y, float w, float h, u32 color)
{
    C2D_DrawRectSolid(x + ox_, y, 0.0f, w, h, color);
}

void Gfx::rectV(float x, float y, float w, float h, u32 top, u32 bottom)
{
    C2D_DrawRectangle(x + ox_, y, 0.0f, w, h, top, top, bottom, bottom);
}

void Gfx::roundRect(float x, float y, float w, float h, float r, u32 color)
{
    roundRectV(x, y, w, h, r, color, color);
}

void Gfx::roundRectV(float x, float y, float w, float h, float r, u32 top, u32 bottom)
{
    r = std::min(r, std::min(w, h) * 0.5f);
    if (r < 0.5f) {
        rectV(x, y, w, h, top, bottom);
        return;
    }

    // Built from non-overlapping pieces so translucent colors blend evenly:
    // a full-height center column, two side columns, and four corner fans.
    auto colorAt = [&](float py) { return theme::lerp(top, bottom, (py - y) / h); };
    const float X = x + ox_;
    const u32 cMidTop = colorAt(y + r);
    const u32 cMidBot = colorAt(y + h - r);

    C2D_DrawRectangle(X + r, y, 0.0f, w - 2 * r, h, top, top, bottom, bottom);
    C2D_DrawRectangle(X, y + r, 0.0f, r, h - 2 * r, cMidTop, cMidTop, cMidBot, cMidBot);
    C2D_DrawRectangle(X + w - r, y + r, 0.0f, r, h - 2 * r, cMidTop, cMidTop, cMidBot, cMidBot);

    const int seg = std::clamp((int)(r / 2.0f) + 2, 3, 10);
    auto corner = [&](float cx, float cy, float a0) {
        const u32 cc = colorAt(cy);
        for (int i = 0; i < seg; i++) {
            float t0 = a0 + (kPi * 0.5f) * i / seg;
            float t1 = a0 + (kPi * 0.5f) * (i + 1) / seg;
            float x0 = cx + cosf(t0) * r, y0 = cy + sinf(t0) * r;
            float x1 = cx + cosf(t1) * r, y1 = cy + sinf(t1) * r;
            C2D_DrawTriangle(cx, cy, cc, x0, y0, colorAt(y0), x1, y1, colorAt(y1), 0.0f);
        }
    };
    corner(X + r, y + r, kPi);                 // top-left
    corner(X + w - r, y + r, kPi * 1.5f);      // top-right
    corner(X + w - r, y + h - r, 0.0f);        // bottom-right
    corner(X + r, y + h - r, kPi * 0.5f);      // bottom-left
}

void Gfx::circle(float cx, float cy, float r, u32 color)
{
    C2D_DrawCircleSolid(cx + ox_, cy, 0.0f, r, color);
}

void Gfx::ring(float cx, float cy, float rInner, float rOuter, u32 color, int segments)
{
    const float X = cx + ox_;
    for (int i = 0; i < segments; i++) {
        float a0 = 2 * kPi * i / segments;
        float a1 = 2 * kPi * (i + 1) / segments;
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        float ox0 = X + c0 * rOuter, oy0 = cy + s0 * rOuter;
        float ox1 = X + c1 * rOuter, oy1 = cy + s1 * rOuter;
        float ix0 = X + c0 * rInner, iy0 = cy + s0 * rInner;
        float ix1 = X + c1 * rInner, iy1 = cy + s1 * rInner;
        C2D_DrawTriangle(ox0, oy0, color, ox1, oy1, color, ix0, iy0, color, 0.0f);
        C2D_DrawTriangle(ix0, iy0, color, ox1, oy1, color, ix1, iy1, color, 0.0f);
    }
}

void Gfx::pie(float cx, float cy, float r, float a0, float a1, u32 color, int segments)
{
    const float X = cx + ox_;
    for (int i = 0; i < segments; i++) {
        float t0 = a0 + (a1 - a0) * i / segments;
        float t1 = a0 + (a1 - a0) * (i + 1) / segments;
        C2D_DrawTriangle(X, cy, color,
                         X + cosf(t0) * r, cy + sinf(t0) * r, color,
                         X + cosf(t1) * r, cy + sinf(t1) * r, color, 0.0f);
    }
}

void Gfx::line(float x0, float y0, float x1, float y1, float thickness, u32 color)
{
    C2D_DrawLine(x0 + ox_, y0, color, x1 + ox_, y1, color, thickness, 0.0f);
}

void Gfx::tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 color)
{
    C2D_DrawTriangle(x0 + ox_, y0, color, x1 + ox_, y1, color, x2 + ox_, y2, color, 0.0f);
}

// --- text -----------------------------------------------------------------

float Gfx::text(const char* s, float x, float y, float scale, u32 color, Align align)
{
    C2D_Text t;
    C2D_TextParse(&t, buf_, s);
    C2D_TextOptimize(&t);
    u32 flags = C2D_WithColor;
    if (align == Align::Center) flags |= C2D_AlignCenter;
    else if (align == Align::Right) flags |= C2D_AlignRight;
    C2D_DrawText(&t, flags, x + ox_, y, 0.0f, scale, scale, color);
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    return w;
}

void Gfx::textWrapped(const char* s, float x, float y, float scale, u32 color, float maxWidth)
{
    C2D_Text t;
    C2D_TextParse(&t, buf_, s);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | C2D_WordWrap, x + ox_, y, 0.0f, scale, scale, color, maxWidth);
}

float Gfx::textWidth(const char* s, float scale)
{
    C2D_Text t;
    C2D_TextParse(&t, buf_, s);
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    return w;
}
