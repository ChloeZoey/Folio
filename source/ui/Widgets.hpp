#pragma once
// Shared UI building blocks.

#include <3ds/types.h>

#include "ui/Icons.hpp"

class Gfx;
class SystemStatus;

// Frosted translucent panel with a soft shadow and a bright top edge.
void drawPanel(Gfx& g, float x, float y, float w, float h, float r = 10.0f);

// Rounded push button. `pressed` gives the held-down look.
void drawButton(Gfx& g, float x, float y, float w, float h, const char* label,
                bool pressed, u32 accent);
void drawIconButton(Gfx& g, float x, float y, float w, float h, IconId icon, const char* label,
                    bool pressed, u32 accent);

// Top-screen status bar: scene title, time, Wi-Fi and battery.
void drawStatusBar(Gfx& g, const char* title, const SystemStatus& status);

// Animated backdrop shared by both screens. alpha < 1 draws it as an overlay
// (used to fade scenes in and out during transitions).
void drawBackdrop(Gfx& g, float timeSec, float alpha = 1.0f);

struct Input;

// Segmented control ("Alarms | World"). Returns nothing; use segmentedHit.
void drawSegmented(Gfx& g, float x, float y, float w, float h,
                   const char* const* labels, int count, int selected, u32 accent);
int segmentedHit(const Input& in, float x, float y, float w, float h, int count);   // tapped index or -1

// iOS-style switch, 40x22, top-left at (x, y). It is a focus stop of its own
// unless `focusStop` is false: pass false when the switch sits in a row that
// is itself the control (and already a focus stop), so the D-pad doesn't
// visit the row and then the switch inside it.
void drawToggle(Gfx& g, float x, float y, bool on, u32 accent, bool focusStop = true);

// Small rounded label button (presets, filters).
void drawChip(Gfx& g, float x, float y, float w, float h, const char* label,
              bool active, bool pressed, u32 accent);

// The same chip with an icon (drawn at its 32 px design size) instead of a label.
void drawIconChip(Gfx& g, float x, float y, float w, float h, IconId icon,
                  bool active, bool pressed, u32 accent);

// Centered message for empty lists.
void drawEmptyState(Gfx& g, float cx, float cy, const char* title, const char* hint);

// Bottom hint line, e.g. " Select   Back" (button glyphs from the system font).
void drawHints(Gfx& g, const char* hints);

// One button prompt: a system-font button symbol (e.g. "\uE000") drawn a
// size up so it reads at a glance, then its label. Returns the width used.
float drawPrompt(Gfx& g, float x, float y, const char* button, const char* label, u32 color, float scale = 0.46f);
// Width drawPrompt will use. A button spelled in letters (START, SELECT: no
// system-font symbol) is drawn as a small key cap.
float promptWidth(Gfx& g, const char* button, const char* label, float scale = 0.46f);

// Touch "back" button for the top-left of the bottom screen (the touch twin
// of the B button). Call update() each frame; it returns true when tapped.
struct BackButton {
    float x = 6, y = 6, w = 30, h = 26;
    bool held = false;
    bool update(const Input& in);
    void draw(Gfx& g) const;
};
constexpr float kBackRight = 40;   // first free x to the right of a BackButton
