#pragma once
// Colors and shared visual constants. Colors are packed RGBA in citro2d's
// byte order (R in the low byte, A in the high byte).

#include <3ds/types.h>

namespace theme {

constexpr u32 rgba(u8 r, u8 g, u8 b, u8 a = 0xFF)
{
    return (u32)r | ((u32)g << 8) | ((u32)b << 16) | ((u32)a << 24);
}

// 0xRRGGBB plus optional alpha, so colors read like CSS hex codes.
constexpr u32 hex(u32 rgb, u8 a = 0xFF)
{
    return rgba((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, a);
}

constexpr u8 alphaOf(u32 c) { return (u8)(c >> 24); }

constexpr u32 withAlpha(u32 c, u8 a) { return (c & 0x00FFFFFFu) | ((u32)a << 24); }

// Multiplies the color's existing alpha by f (0..1).
inline u32 fade(u32 c, float f)
{
    if (f <= 0.0f) return c & 0x00FFFFFFu;
    if (f >= 1.0f) return c;
    return withAlpha(c, (u8)(alphaOf(c) * f));
}

inline u32 lerp(u32 a, u32 b, float t)
{
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    u32 out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        float ca = (float)((a >> shift) & 0xFF);
        float cb = (float)((b >> shift) & 0xFF);
        out |= ((u32)(ca + (cb - ca) * t + 0.5f) & 0xFF) << shift;
    }
    return out;
}

// --- Palette ----------------------------------------------------------------
// Light (default; modeled on the 3DS system menu) or dark. These are switched
// at runtime by applyTheme(), so never copy them into static constants.
inline bool g_dark = false;

inline u32 kBgTop0     = hex(0xF7FAFD);
inline u32 kBgTop1     = hex(0xD6E2EC);
inline u32 kBgBottom0  = hex(0xEEF3F8);
inline u32 kBgBottom1  = hex(0xD0DCE7);
inline u32 kGrid       = hex(0x4F7392, 0x16);

inline u32 kPanel      = hex(0xFFFFFF, 0xB8);
inline u32 kPanelEdge  = hex(0xFFFFFF, 0xF0);
inline u32 kShadow     = hex(0x0E2233, 0x22);

inline u32 kInk        = hex(0x24303C);
inline u32 kInkSoft    = hex(0x657789);
inline u32 kInkGhost   = hex(0x24303C, 0x14);   // unlit LCD segments
constexpr u32 kWhite   = hex(0xFFFFFF);          // always white (text on accents)

constexpr u32 kAccent     = hex(0x1CB5D8);
constexpr u32 kAccentDeep = hex(0x0A87AE);
constexpr u32 kDanger     = hex(0xE5484D);
constexpr u32 kGood       = hex(0x2EAA5C);

// A light neutral surface color (cards, keys, pressed states) written for the
// light theme. In dark mode it maps to a matching dark surface: white becomes
// the dark card color and slightly grey "pressed" tints become a bit lighter.
inline u32 ui(u32 c)
{
    if (!g_dark) return c;
    static const int kBase[3] = {0x26, 0x31, 0x3D};
    u32 out = c & 0xFF000000u;
    for (int i = 0; i < 3; i++) {
        int ch = (int)((c >> (i * 8)) & 0xFF);
        int v = kBase[i] + (255 - ch) * 9 / 10;
        out |= (u32)(v > 255 ? 255 : v) << (i * 8);
    }
    return out;
}

// Ink with a given alpha (hairlines, outlines, unlit dots).
inline u32 inkA(u8 a) { return withAlpha(kInk, a); }

inline void applyTheme(int which)
{
    g_dark = which == 1;
    if (g_dark) {
        kBgTop0 = hex(0x1E2833);   kBgTop1 = hex(0x10161D);
        kBgBottom0 = hex(0x1A232D); kBgBottom1 = hex(0x0D1218);
        kGrid = hex(0x7FA6C8, 0x12);
        kPanel = hex(0x2A3643, 0xD0); kPanelEdge = hex(0x3A4858, 0xF0);
        kShadow = hex(0x000000, 0x50);
        kInk = hex(0xE4ECF3); kInkSoft = hex(0x93A4B4); kInkGhost = hex(0xE4ECF3, 0x10);
    } else {
        kBgTop0 = hex(0xF7FAFD);   kBgTop1 = hex(0xD6E2EC);
        kBgBottom0 = hex(0xEEF3F8); kBgBottom1 = hex(0xD0DCE7);
        kGrid = hex(0x4F7392, 0x16);
        kPanel = hex(0xFFFFFF, 0xB8); kPanelEdge = hex(0xFFFFFF, 0xF0);
        kShadow = hex(0x0E2233, 0x22);
        kInk = hex(0x24303C); kInkSoft = hex(0x657789); kInkGhost = hex(0x24303C, 0x14);
    }
}

// Layout
constexpr float kStatusBarH = 20.0f;

// Stereo depths in pixels of eye separation at full 3D slider.
// Positive values float out of the screen, negative sink behind it. The
// frontmost layer (big clocks, the status bar) sits at the screen itself and
// everything else recedes behind it, which is easier on the eyes than
// popping things out.
namespace depth {
constexpr float kBackground = -8.0f;
constexpr float kPanel      = -3.0f;
constexpr float kContent    = -1.5f;
constexpr float kHero       =  0.0f;
}

} // namespace theme
