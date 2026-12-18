#pragma once
// Drawing context for one screen (or one eye of the top screen).
//
// All shape and text calls apply the current stereo depth: setDepth(d)
// shifts subsequent drawing horizontally per eye so it appears d "pixels"
// in front of (positive) or behind (negative) the screen at full 3D slider.

#include <3ds/types.h>
#include <citro2d.h>
#include <string>

enum class Align { Left, Center, Right };

class Gfx {
public:
    static constexpr float kTopW = 400.0f;
    static constexpr float kBottomW = 320.0f;
    static constexpr float kH = 240.0f;

    void init();
    void fini();

    // Once per frame, before any screen is drawn.
    void beginFrame();
    // Overwrites every glyph slot of the text buffers. They hold glyph
    // indices and positions, not characters, but those map back to the
    // characters drawn: after a password was on screen (see
    // secmem::requestScrub), between frames.
    void scrubText();
    // eye: +slider for the left eye, -slider for the right, 0 for mono/bottom.
    void beginScreen(C3D_RenderTarget* target, bool top, float eye, u32 clearColor);

    // Draw into an offscreen render target (no clear, no stereo offset).
    void beginOffscreen(C3D_RenderTarget* target);

    bool isTop() const { return top_; }
    float width() const { return top_ ? kTopW : kBottomW; }
    float height() const { return kH; }

    void setDepth(float depth) { depth_ = depth; ox_ = eye_ * depth; }

    // Restrict drawing to a screen rect (in screen coordinates). Clips nest:
    // an inner clip is intersected with the outer one, and unclip() goes
    // back to the outer one (a list row clipping itself stays inside its list).
    void clip(float x, float y, float w, float h);
    void unclip();
    void resetClip();   // drop every clip (after a scene has drawn)
    float depth() const { return depth_; }

    // --- shapes ----------------------------------------------------------
    void rect(float x, float y, float w, float h, u32 color);
    void rectV(float x, float y, float w, float h, u32 top, u32 bottom);   // vertical gradient
    void roundRect(float x, float y, float w, float h, float r, u32 color);
    void roundRectV(float x, float y, float w, float h, float r, u32 top, u32 bottom);
    void circle(float cx, float cy, float r, u32 color);
    void ring(float cx, float cy, float rInner, float rOuter, u32 color, int segments = 32);
    // Filled wedge from angle a0 to a1 (radians; 0 = +x, increasing clockwise on screen).
    void pie(float cx, float cy, float r, float a0, float a1, u32 color, int segments = 16);
    void line(float x0, float y0, float x1, float y1, float thickness, u32 color);
    void image(const C2D_Image& img, float x, float y, float sx = 1.0f, float sy = 1.0f);
    void tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 color);

    // --- text (system font) ---------------------------------------------
    // Draws with y at the top of the line; returns the drawn width.
    float text(const char* s, float x, float y, float scale, u32 color, Align align = Align::Left);
    void textWrapped(const char* s, float x, float y, float scale, u32 color, float maxWidth);
    float textWidth(const char* s, float scale);
    // Text that must fit in maxWidth: trimmed with "\u2026" when too long.
    // Returns the drawn width.
    float textFit(const char* s, float x, float y, float maxWidth, float scale, u32 color, Align align = Align::Left);
    float lineHeight(float scale) const { return lineFeed_ * scale; }

    // Fast width of one character / a byte range, from the font's glyph
    // table (no text buffer used), calibrated to match text().
    float charWidth(u32 codepoint, float scale) const;
    float measure(const std::string& s, size_t from, size_t to, float scale) const;

private:
    // Bundled UI font (Noto Sans) in a few pixel sizes; characters it lacks
    // (the button icons) come from the system font. citro2d draws every font
    // with a 30 px glyph cell at scale 1, so scales mean the same for both;
    // the face is chosen by size only for sharpness.
    struct Face {
        C2D_Font font = nullptr;
        float cellH = 0;        // glyph cell height in pixels at its native size
        float widthScale = 1;   // glyph-table width -> drawn width
        u16 missing = 0;        // glyph index used for characters it lacks...
        u32 missingCp = 0;      // ...which is itself the glyph of this character (usually '?')
        float baseline = 0;     // baseline within the cell, as a fraction of its height
        bool limited = false;   // a big size with only ASCII and a few symbols (see faceFor)
        float probeW = 0;       // width of the calibration text at scale 1
        float sizeFix = 1;      // so text is the same size from every face (see Gfx())
    };
    static constexpr int kFaces = 5;
    Face faces_[kFaces];
    int faceCount_ = 0;
    u16 sysMissing_ = 0;
    float sysBaseline_ = 0.8f;   // system font baseline, fraction of its cell

    const Face* faceFor(float scale) const;
    // The face for drawing s: a limited (big) face only if it has every
    // character of s that the full faces have; otherwise the largest full face.
    const Face* faceFor(float scale, const char* s, size_t len) const;
    const Face* fullFaceWith(const Face* f, u32 cp) const;
    float faceScale(const Face& f, float scale) const { return scale * kSizeAdjust * f.sizeFix; }
    bool hasGlyph(const Face& f, u32 cp) const;
    // Splits s into runs drawn with the face (true) or the system font (false).
    template <typename F> void forRuns(const char* s, const Face* face, F&& fn) const;
    float runWidth(const char* s, size_t len, const Face* face, float scale);
    void drawRun(const char* s, size_t len, const Face* face, float x, float y, float scale, u32 color);
    static constexpr float kSizeAdjust = 1.1f;   // Noto's letters are smaller than the 3DS font's at the same cell size

    C2D_TextBuf buf_ = nullptr;
    C2D_TextBuf measureBuf_ = nullptr;   // for textWidth: cleared on every measurement
    size_t textUsed_ = 0, measureUsed_ = 0;   // glyph slots used since the last scrubText
    float lineFeed_ = 30.0f;
    float widthScale_ = 1.0f;   // charWidth units -> text() pixels at scale 1
    bool top_ = true;
    float eye_ = 0.0f;
    float depth_ = 0.0f;
    float ox_ = 0.0f;
    struct ClipRect { float x0, y0, x1, y1; };
    static constexpr int kMaxClips = 8;
    ClipRect clips_[kMaxClips];
    int clipDepth_ = 0;
    void applyClip(const ClipRect& r);
};
