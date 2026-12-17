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
