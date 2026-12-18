#include "ui/Gfx.hpp"

#include <3ds.h>
#include <algorithm>
#include <string>
#include <cmath>
#include <cstring>

#include "core/Utf8.hpp"
#include "ui/Theme.hpp"

namespace {
constexpr float kPi = 3.14159265f;
constexpr size_t kTextBufGlyphs = 12288;   // a frame's text: both eyes of the top screen, then the bottom
constexpr size_t kMeasureGlyphs = 4096;    // one measured run at a time (up to a whole note)
// Longest text drawn in one call: far more than fits on either screen, but a
// whole long note passed by mistake can't use up the frame's glyph buffer
// (everything drawn after it would vanish) or take ages to lay out.
constexpr size_t kMaxLineBytes = 1024;      // text(): one line, or a few
constexpr size_t kMaxWrappedBytes = 3072;   // textWrapped(): a screenful

// `s` cut to at most `max` bytes on a character boundary, in `buf`; or `s`
// itself when it is short enough.
const char* capped(const char* s, size_t max, std::string& buf)
{
    const size_t n = strnlen(s, max + 1);
    if (n <= max) return s;
    size_t len = max;
    while (len > 0 && ((unsigned char)s[len] & 0xC0) == 0x80) len--;
    buf.assign(s, len);
    return buf.c_str();
}
}

void Gfx::init()
{
    buf_ = C2D_TextBufNew(kTextBufGlyphs);
    measureBuf_ = C2D_TextBufNew(kMeasureGlyphs);
    if (R_SUCCEEDED(fontEnsureMapped())) {
        lineFeed_ = (float)fontGetInfo(nullptr)->lineFeed;
        sysMissing_ = fontGetInfo(nullptr)->alterCharIndex;
        const TGLP_s* g = fontGetGlyphInfo(nullptr);
        if (g && g->cellHeight) sysBaseline_ = (float)g->baselinePos / g->cellHeight;
    }
    // Calibrate glyph-table widths against citro2d's own measurement.
    const std::string probe = "The quick brown fox, 0123456789!";
    float raw = 0;
    for (size_t i = 0; i < probe.size(); i++) {
        raw += fontGetCharWidthInfo(nullptr, fontGlyphIndexFromCodePoint(nullptr, (u8)probe[i]))->charWidth;
    }
    C2D_Text t;
    C2D_TextParse(&t, buf_, probe.c_str());
    float real = 0, h = 0;
    C2D_TextGetDimensions(&t, 1.0f, 1.0f, &real, &h);
    if (raw > 0 && real > 0) widthScale_ = real / raw;

    // Bundled font, smallest size first.
    // ui-27 and ui-40 hold ASCII and a few symbols only, for big text.
    static const char* const kFiles[kFaces] = {"romfs:/font/ui-7.bcfnt", "romfs:/font/ui-10.bcfnt", "romfs:/font/ui-18.bcfnt",
                                               "romfs:/font/ui-27.bcfnt", "romfs:/font/ui-40.bcfnt"};
    for (int k = 0; k < kFaces; k++) {
        const char* file = kFiles[k];
        Face f;
        f.limited = k >= 3;
        f.font = C2D_FontLoad(file);
        if (!f.font) continue;
        f.cellH = (float)C2D_FontGetInfo(f.font)->tglp->cellHeight;
        f.baseline = (float)C2D_FontGetInfo(f.font)->tglp->baselinePos / f.cellH;
        f.missing = C2D_FontGetInfo(f.font)->alterCharIndex;
        for (u32 cp = 0x20; cp < 0x7F; cp++)
            if (C2D_FontGlyphIndexFromCodePoint(f.font, cp) == f.missing) { f.missingCp = cp; break; }
        float fraw = 0;
        for (char c : probe) fraw += C2D_FontGetCharWidthInfo(f.font, C2D_FontGlyphIndexFromCodePoint(f.font, (u8)c))->charWidth;
        C2D_TextFontParse(&t, f.font, buf_, probe.c_str());
        float freal = 0;
        C2D_TextGetDimensions(&t, 1.0f, 1.0f, &freal, &h);
        if (fraw > 0 && freal > 0) f.widthScale = freal / fraw;
        f.probeW = freal;
        faces_[faceCount_++] = f;
    }
    // mkbcfnt sizes each sheet's cell from the characters in it, so letters
    // fill ui-27/ui-40's cells more than ui-18's. citro2d draws every face in
    // a 30 px cell at scale 1, so scale the big faces to make the same text
    // as wide as from the largest full face.
    const Face* ref = nullptr;
    for (int i = 0; i < faceCount_; i++)
        if (!faces_[i].limited) ref = &faces_[i];
    if (ref && ref->probeW > 0)
        for (int i = 0; i < faceCount_; i++)
            if (faces_[i].limited && faces_[i].probeW > 0)
                faces_[i].sizeFix = ref->probeW / faces_[i].probeW;   // citro2d draws every face in a 30 px cell

    C2D_TextBufClear(buf_);
}

const Gfx::Face* Gfx::faceFor(float scale) const
{
    // The smallest face at least as big as the text: drawn at or slightly
    // below its native size, which keeps glyphs sharp.
    if (faceCount_ == 0) return nullptr;
    const float px = 30.0f * scale * kSizeAdjust;   // on-screen cell height
    for (int i = 0; i < faceCount_; i++)
        if (faces_[i].cellH >= px * faces_[i].sizeFix * 0.97f) return &faces_[i];
    return &faces_[faceCount_ - 1];
}

const Gfx::Face* Gfx::faceFor(float scale, const char* s, size_t len) const
{
    const Face* f = faceFor(scale);
    if (!f || !f->limited) return f;
    // ASCII is always in the big faces; check the rest.
    const std::string str(s, len);
    for (size_t i = 0; i < len;) {
        if ((unsigned char)s[i] < 0x80) { i++; continue; }
        size_t n = 1;
        const u32 cp = utf8::decode(str, i, &n);
        i += n;
        if (!hasGlyph(*f, cp)) {
            const Face* full = fullFaceWith(f, cp);
            if (full != f) return full;
        }
    }
    return f;
}

const Gfx::Face* Gfx::fullFaceWith(const Face* f, u32 cp) const
{
    // The largest full face, if it has cp; otherwise cp is a system-font
    // symbol, which f hands over just the same.
    for (int k = faceCount_ - 1; k >= 0; k--)
        if (!faces_[k].limited) return hasGlyph(faces_[k], cp) ? &faces_[k] : f;
    return f;
}

bool Gfx::hasGlyph(const Face& f, u32 cp) const
{
    if (cp == '\n' || cp == ' ') return true;
    return cp == f.missingCp || C2D_FontGlyphIndexFromCodePoint(f.font, cp) != f.missing;
}

template <typename F> void Gfx::forRuns(const char* s, const Face* face, F&& fn) const
{
    // Plain ASCII (other than '?' when it doubles as the missing glyph) is
    // always in our font: skip the glyph lookups.
    size_t len = 0;
    bool ascii = true;
    for (; s[len]; len++) ascii = ascii && (unsigned char)s[len] < 0x80;
    if (face && ascii) {
        if (len) fn(s, len, true);
        return;
    }
    const std::string str(s, len);
    size_t start = 0;
    bool cur = true;
    for (size_t i = 0; i < len;) {
        size_t n = 1;
        const u32 cp = utf8::decode(str, i, &n);
        const bool mine = face && hasGlyph(*face, cp);
        if (i == 0) cur = mine;
        else if (mine != cur) {
            fn(s + start, i - start, cur);
            start = i;
            cur = mine;
        }
        i += n;
    }
    if (start < len) fn(s + start, len - start, cur);
}

float Gfx::charWidth(u32 cp, float scale) const
{
    if (cp == '\n') return 0;
    const Face* f = faceFor(scale);
    if (f && f->limited && cp >= 0x80 && !hasGlyph(*f, cp)) f = fullFaceWith(f, cp);
    if (f && hasGlyph(*f, cp))
        return C2D_FontGetCharWidthInfo(f->font, C2D_FontGlyphIndexFromCodePoint(f->font, cp))->charWidth * f->widthScale *
               faceScale(*f, scale);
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
    for (int i = 0; i < faceCount_; i++) C2D_FontFree(faces_[i].font);
    faceCount_ = 0;
    if (buf_) C2D_TextBufDelete(buf_);
    buf_ = nullptr;
    if (measureBuf_) C2D_TextBufDelete(measureBuf_);
    measureBuf_ = nullptr;
}

void Gfx::beginFrame()
{
    textUsed_ = std::max(textUsed_, C2D_TextBufGetNumGlyphs(buf_));
    C2D_TextBufClear(buf_);
}

void Gfx::scrubText()
{
    // Parse dots over every slot used since the last scrub (parsing stops
    // at the buffer's end anyway), so each holds a '.'.
    const std::string dots(256, '.');
    textUsed_ = std::max(textUsed_, buf_ ? C2D_TextBufGetNumGlyphs(buf_) : 0);
    const struct { C2D_TextBuf buf; size_t& used; } bufs[] = {{buf_, textUsed_}, {measureBuf_, measureUsed_}};
    for (const auto& b : bufs) {
        if (!b.buf) continue;
        C2D_TextBufClear(b.buf);
        for (size_t before = (size_t)-1; C2D_TextBufGetNumGlyphs(b.buf) < b.used && C2D_TextBufGetNumGlyphs(b.buf) != before;) {
            before = C2D_TextBufGetNumGlyphs(b.buf);
            C2D_Text t;
            C2D_TextParse(&t, b.buf, dots.c_str());
        }
        C2D_TextBufClear(b.buf);
        b.used = 0;
    }
}

void Gfx::beginScreen(C3D_RenderTarget* target, bool top, float eye, u32 clearColor)
{
    C2D_TargetClear(target, clearColor);
    C2D_SceneBegin(target);
    C2D_ViewReset();
    top_ = top;
    eye_ = eye;
    setDepth(0.0f);
    resetClip();   // nothing carries over from the last screen
}

void Gfx::beginOffscreen(C3D_RenderTarget* target)
{
    C2D_SceneBegin(target);
    C2D_ViewReset();
    top_ = false;
    eye_ = 0.0f;
    setDepth(0.0f);
    resetClip();
}

void Gfx::image(const C2D_Image& img, float x, float y, float sx, float sy)
{
    C2D_DrawImageAt(img, x + ox_, y, 0.0f, nullptr, sx, sy);
}

void Gfx::applyClip(const ClipRect& r)
{
    // The 3DS framebuffers are rotated 90 degrees: screen x runs along the
    // framebuffer's height, and screen y runs (reversed) along its width.
    C2D_Flush();
    const float W = width();
    auto clampU = [](float v, float hi) { return (u32)std::clamp(v, 0.0f, hi); };
    C3D_SetScissor(GPU_SCISSOR_NORMAL,
                   clampU(kH - r.y1, kH), clampU(W - r.x1, W),
                   clampU(kH - r.y0, kH), clampU(W - r.x0, W));
}

void Gfx::clip(float x, float y, float w, float h)
{
    ClipRect r{x + ox_, y, x + ox_ + w, y + h};
    if (clipDepth_ > 0) {   // inside an outer clip: only the overlap
        const ClipRect& o = clips_[std::min(clipDepth_, kMaxClips) - 1];
        r.x0 = std::max(r.x0, o.x0); r.y0 = std::max(r.y0, o.y0);
        r.x1 = std::min(r.x1, o.x1); r.y1 = std::min(r.y1, o.y1);
        if (r.x1 < r.x0) r.x1 = r.x0;
        if (r.y1 < r.y0) r.y1 = r.y0;
    }
    if (clipDepth_ < kMaxClips) clips_[clipDepth_] = r;
    clipDepth_++;
    applyClip(r);
}

void Gfx::resetClip()
{
    clipDepth_ = 0;
    C2D_Flush();
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
}

void Gfx::unclip()
{
    if (clipDepth_ > 0) clipDepth_--;
    if (clipDepth_ > 0) {
        applyClip(clips_[std::min(clipDepth_, kMaxClips) - 1]);
        return;
    }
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

float Gfx::runWidth(const char* s, size_t len, const Face* face, float scale)
{
    const std::string run(s, len);
    C2D_Text t;
    float w = 0, h = 0;
    // Measured in a scratch buffer emptied every time: measuring (textFit,
    // wrapping, centring) would otherwise use up the frame's glyph buffer,
    // and text drawn after that silently disappears.
    C2D_TextBufClear(measureBuf_);
    if (face) {
        C2D_TextFontParse(&t, face->font, measureBuf_, run.c_str());
        const float fs = faceScale(*face, scale);
        C2D_TextGetDimensions(&t, fs, fs, &w, &h);
    } else {
        C2D_TextParse(&t, measureBuf_, run.c_str());
        C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    }
    measureUsed_ = std::max(measureUsed_, C2D_TextBufGetNumGlyphs(measureBuf_));
    return w;
}

void Gfx::drawRun(const char* s, size_t len, const Face* face, float x, float y, float scale, u32 color)
{
    const std::string run(s, len);
    C2D_Text t;
    if (face) {
        C2D_TextFontParse(&t, face->font, buf_, run.c_str());
        C2D_TextOptimize(&t);
        const float fs = faceScale(*face, scale);
        C2D_DrawText(&t, C2D_WithColor, x + ox_, y, 0.0f, fs, fs, color);
    } else {
        C2D_TextParse(&t, buf_, run.c_str());
        C2D_TextOptimize(&t);
        C2D_DrawText(&t, C2D_WithColor, x + ox_, y, 0.0f, scale, scale, color);
    }
}

float Gfx::text(const char* s, float x, float y, float scale, u32 color, Align align)
{
    std::string shortened;
    s = capped(s, kMaxLineBytes, shortened);
    const Face* face = faceFor(scale, s, strlen(s));
    // Common case: all in one font. Parse once, let citro2d align.
    bool single = true, first = true, mine0 = true;
    forRuns(s, face, [&](const char*, size_t, bool mine) {
        if (!first) single = false;
        first = false;
        mine0 = mine;
    });
    if (single) {
        C2D_Text t;
        const Face* f = mine0 ? face : nullptr;
        if (f) C2D_TextFontParse(&t, f->font, buf_, s);
        else C2D_TextParse(&t, buf_, s);
        C2D_TextOptimize(&t);
        const float fs = f ? faceScale(*f, scale) : scale;
        u32 flags = C2D_WithColor;
        if (align == Align::Center) flags |= C2D_AlignCenter;
        else if (align == Align::Right) flags |= C2D_AlignRight;
        C2D_DrawText(&t, flags, x + ox_, y, 0.0f, fs, fs, color);
        float w = 0, h = 0;
        C2D_TextGetDimensions(&t, fs, fs, &w, &h);
        return w;
    }
    const float w = textWidth(s, scale);
    float cx = align == Align::Center ? x - w * 0.5f : align == Align::Right ? x - w : x;
    // System-font runs (button icons) moved so their baseline meets ours.
    const float sysDy = face ? 30.0f * (faceScale(*face, scale) * face->baseline - scale * sysBaseline_) : 0.0f;
    forRuns(s, face, [&](const char* run, size_t len, bool mine) {
        const Face* f = mine ? face : nullptr;
        drawRun(run, len, f, cx, mine ? y : y + sysDy, scale, color);
        cx += runWidth(run, len, f, scale);
    });
    return w;
}

void Gfx::textWrapped(const char* s, float x, float y, float scale, u32 color, float maxWidth)
{
    std::string shortened;
    s = capped(s, kMaxWrappedBytes, shortened);
    // citro2d wraps one font at a time: use ours unless a character needs the system font.
    const Face* face = faceFor(scale, s, strlen(s));
    bool all = face != nullptr;
    if (all) forRuns(s, face, [&](const char*, size_t, bool mine) { all = all && mine; });
    if (all) {
        C2D_Text t;
        C2D_TextFontParse(&t, face->font, buf_, s);
        C2D_TextOptimize(&t);
        const float fs = faceScale(*face, scale);
        C2D_DrawText(&t, C2D_WithColor | C2D_WordWrap, x + ox_, y, 0.0f, fs, fs, color, maxWidth);
        return;
    }
    // Mixed fonts (e.g. a button symbol from the system font in a sentence):
    // citro2d would set the whole paragraph in the system font, so wrap here
    // by words and draw each line with text(), which mixes fonts per run.
    const float lh = lineHeight(scale);
    std::string line, word;
    float lineW = 0;
    const float spaceW = textWidth(" ", scale);
    auto flushLine = [&]() {
        text(line.c_str(), x, y, scale, color);
        y += lh;
        line.clear();
        lineW = 0;
    };
    auto addWord = [&]() {
        if (word.empty()) return;
        const float ww = textWidth(word.c_str(), scale);
        if (!line.empty() && lineW + spaceW + ww > maxWidth) flushLine();
        if (!line.empty()) { line += ' '; lineW += spaceW; }
        line += word;
        lineW += ww;
        word.clear();
    };
    for (const char* p = s;; p++) {
        if (*p == ' ' || *p == '\n' || *p == '\0') {
            addWord();
            if (*p == '\n') flushLine();
            if (*p == '\0') break;
        } else {
            word += *p;
        }
    }
    if (!line.empty()) flushLine();
}

float Gfx::textWidth(const char* s, float scale)
{
    const Face* face = faceFor(scale, s, strlen(s));
    float w = 0;
    forRuns(s, face, [&](const char* run, size_t len, bool mine) { w += runWidth(run, len, mine ? face : nullptr, scale); });
    return w;
}

float Gfx::textFit(const char* s, float x, float y, float maxWidth, float scale, u32 color, Align align)
{
    // Long text: first cut it near the width with the glyph table (cheap),
    // so the exact trimming below only drops a few characters.
    std::string t;
    const size_t n = strnlen(s, kMaxLineBytes + 1);
    if (n > 64) {
        const std::string head(s, std::min(n, kMaxLineBytes));
        const float limit = maxWidth * 1.15f + 12;
        float w = 0;
        size_t i = 0;
        while (i < head.size() && w <= limit) {
            size_t len = 1;
            w += charWidth(utf8::decode(head, i, &len), scale);
            i += len;
        }
        if (i < n) {
            t = head.substr(0, i);
            s = t.c_str();
        }
    }
    if (t.empty() && textWidth(s, scale) <= maxWidth) return text(s, x, y, scale, color, align);
    static const char kEllipsis[] = "\u2026";
    if (t.empty()) t = s;
    while (!t.empty()) {
        // Drop one UTF-8 character (and trailing spaces) from the end.
        size_t end = t.size() - 1;
        while (end > 0 && ((unsigned char)t[end] & 0xC0) == 0x80) end--;
        t.erase(end);
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (textWidth((t + kEllipsis).c_str(), scale) <= maxWidth) break;
    }
    return text((t + kEllipsis).c_str(), x, y, scale, color, align);
}
