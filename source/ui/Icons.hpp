#pragma once
// Procedural vector icons, drawn from primitives so they stay crisp at any
// size and need no texture assets.

#include <3ds/types.h>

class Gfx;

enum class IconId {
    Clock, Timer, Stopwatch, Calculator, Contacts, Notes, Calendar, Todo, Settings,
    Find, Lock, Back,
    Close, Check, Keyboard, Pen,   // text editor toolbar
    Level,
    Countdowns, Habits,
    Mic, Play, Pause, Stop,        // Voice Memos (Stop is the transport square)
    Journal,
    Lists,                         // a clipboard checklist
    Expenses,
    Transfer,                      // Wi-Fi waves: share with a browser
    Key,                           // Passwords
    Shield,                        // 2FA Codes: a shield with a check
    Beam,                          // a handheld sending waves to the right
    Qr,                            // QR Scanner: three finder squares and dots
    Tuner,                         // a tuning fork
    Games,                         // a game controller
};

// Glyph centered on (cx, cy), designed on a 32-unit grid scaled to `size`.
// fg is the glyph color; bg is used for cut-outs (pass the surface color).
void drawIcon(Gfx& g, IconId id, float cx, float cy, float size, u32 fg, u32 bg);

// A glossy rounded app tile with its glyph, top-left at (x, y).
void drawAppTile(Gfx& g, IconId id, float x, float y, float size, u32 colorTop, u32 colorBottom);
