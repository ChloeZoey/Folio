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

// --- Light theme (default; modeled on the 3DS system menu) -----------------
constexpr u32 kBgTop0     = hex(0xF7FAFD);
constexpr u32 kBgTop1     = hex(0xD6E2EC);
constexpr u32 kBgBottom0  = hex(0xEEF3F8);
constexpr u32 kBgBottom1  = hex(0xD0DCE7);
constexpr u32 kGrid       = hex(0x4F7392, 0x16);

constexpr u32 kPanel      = hex(0xFFFFFF, 0xB8);
constexpr u32 kPanelEdge  = hex(0xFFFFFF, 0xF0);
constexpr u32 kShadow     = hex(0x0E2233, 0x22);

constexpr u32 kInk        = hex(0x24303C);
constexpr u32 kInkSoft    = hex(0x657789);
constexpr u32 kInkGhost   = hex(0x24303C, 0x14);   // unlit LCD segments
constexpr u32 kWhite      = hex(0xFFFFFF);

constexpr u32 kAccent     = hex(0x1CB5D8);
constexpr u32 kAccentDeep = hex(0x0A87AE);
constexpr u32 kDanger     = hex(0xE5484D);
constexpr u32 kGood       = hex(0x2EAA5C);

// Layout
constexpr float kStatusBarH = 20.0f;

// Stereo depths in pixels of eye separation at full 3D slider.
// Positive values float out of the screen, negative sink behind it.
namespace depth {
constexpr float kBackground = -4.0f;
constexpr float kPanel      =  1.5f;
constexpr float kContent    =  3.0f;
constexpr float kHero       =  6.0f;
}

} // namespace theme
