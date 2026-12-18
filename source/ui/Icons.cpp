#include "ui/Icons.hpp"

#include <algorithm>
#include <cmath>

#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

namespace {
constexpr float kPi = 3.14159265f;
}

void drawIcon(Gfx& g, IconId id, float cx, float cy, float size, u32 fg, u32 bg)
{
    // Icons are designed on a 32x32 pixel grid; the launcher draws them at
    // exactly 32 px. Rectangles snap to whole pixels (sizes rounded on their
    // own, so equal parts stay equal), keeping bars and boxes crisp and
    // consistent at any size.
    const float u = size / 32.0f;
    const float ox = std::round(cx - 16 * u), oy = std::round(cy - 16 * u);
    auto X = [&](float v) { return ox + v * u; };
    auto Y = [&](float v) { return oy + v * u; };
    auto R = [&](float x, float y, float w, float h, u32 c) {
        g.rect(std::round(X(x)), std::round(Y(y)), std::max(1.0f, std::round(w * u)), std::max(1.0f, std::round(h * u)), c);
    };

    switch (id) {
    case IconId::Clock:
        g.ring(X(16), Y(16), 9 * u, 11.5f * u, fg);
        R(15, 9, 2, 8, fg);    // hour hand
        R(15, 15, 7, 2, fg);   // minute hand
        break;

    case IconId::Timer:   // hourglass, sand mostly fallen
        R(7, 4, 18, 3, fg);
        R(7, 25, 18, 3, fg);
        g.tri(X(8.5f), Y(7), X(23.5f), Y(7), X(16), Y(16), theme::fade(fg, 0.45f));
        g.tri(X(12.5f), Y(11), X(19.5f), Y(11), X(16), Y(16), fg);
        g.tri(X(8.5f), Y(25), X(23.5f), Y(25), X(16), Y(16), fg);
        break;

    case IconId::Stopwatch:
        R(14, 2, 4, 4, fg);    // crown
        g.line(X(24), Y(9), X(26.5f), Y(6.5f), 3 * u, fg);
        g.ring(X(16), Y(18), 8.5f * u, 11.5f * u, fg);
        g.line(X(16), Y(18), X(20), Y(13), 2.2f * u, fg);
        g.circle(X(16), Y(18), 1.8f * u, fg);
        break;

    case IconId::Calculator:
        // 3 px margin above the display and below the last key row.
        g.roundRect(std::round(X(6)), std::round(Y(2)), std::round(20 * u), std::round(28 * u), 2.5f * u, fg);
        R(9, 5, 14, 5, bg);   // display
        for (int row = 0; row < 3; row++)
            for (int col = 0; col < 3; col++) R(9 + col * 5, 13 + row * 5, 4, 4, bg);
        break;

    case IconId::Contacts:
        g.circle(X(16), Y(10), 5.5f * u, fg);
        g.pie(X(16), Y(28), 10 * u, kPi, 2 * kPi, fg);
        break;

    case IconId::Notes:
        g.roundRect(std::round(X(7)), std::round(Y(3)), std::round(18 * u), std::round(26 * u), 2 * u, fg);
        for (int i = 0; i < 4; i++) R(10, 8 + i * 5, i == 3 ? 7 : 12, 2, bg);
        break;

    case IconId::Calendar:
        g.roundRect(std::round(X(5)), std::round(Y(6)), std::round(22 * u), std::round(22 * u), 2.5f * u, fg);
        R(5, 10, 22, 2, bg);   // under the header
        R(9, 3, 3, 6, fg);     // binder rings
        R(20, 3, 3, 6, fg);
        for (int row = 0; row < 2; row++)
            for (int col = 0; col < 3; col++) R(8 + col * 6, 15 + row * 6, 4, 4, bg);
        break;

    case IconId::Todo:
        for (int i = 0; i < 3; i++) {
            const float y = 6 + i * 8;   // rows of 6 px: 6-12, 14-20, 22-28
            if (i == 0) {
                R(4, y, 6, 6, fg);
                g.line(X(5.2f), Y(y + 3), X(6.6f), Y(y + 4.6f), 1.4f * u, bg);
                g.line(X(6.6f), Y(y + 4.6f), X(8.9f), Y(y + 1.3f), 1.4f * u, bg);
                R(13, y + 2, 11, 2, theme::fade(fg, 0.55f));
            } else {
                R(4, y, 6, 1, fg);   // box outline, 1 px all round
                R(4, y + 5, 6, 1, fg);
                R(4, y, 1, 6, fg);
                R(9, y, 1, 6, fg);
                R(13, y + 2, 15, 2, fg);
            }
        }
        break;

    case IconId::Settings:
        for (int i = 0; i < 4; i++) {
            const float a = i * kPi / 4;
            const float dx = cosf(a) * 11.5f * u, dy = sinf(a) * 11.5f * u;
            g.line(X(16) - dx, Y(16) - dy, X(16) + dx, Y(16) + dy, 4 * u, fg);
        }
        g.circle(X(16), Y(16), 8.5f * u, fg);
        g.circle(X(16), Y(16), 3.5f * u, bg);
        break;

    case IconId::Find:
        g.ring(X(13.5f), Y(13.5f), 5.5f * u, 8.5f * u, fg);
        g.line(X(19.5f), Y(19.5f), X(26), Y(26), 3.6f * u, fg);
        break;

    case IconId::Lock:
        g.ring(X(16), Y(12), 4.5f * u, 7 * u, fg);
        g.roundRect(std::round(X(7)), std::round(Y(14)), std::round(18 * u), std::round(14 * u), 2 * u, fg);
        g.circle(X(16), Y(20), 2 * u, bg);
        R(15, 20, 2, 4, bg);
        break;

    case IconId::Back:
        g.line(X(8), Y(16), X(25), Y(16), 3.2f * u, fg);
        g.line(X(7), Y(17), X(15), Y(8.8f), 3.2f * u, fg);
        g.line(X(7), Y(15), X(15), Y(23.2f), 3.2f * u, fg);
        break;

    case IconId::Close:
        g.line(X(9), Y(9), X(23), Y(23), 3.2f * u, fg);
        g.line(X(9), Y(23), X(23), Y(9), 3.2f * u, fg);
        break;

    case IconId::Check:
        g.line(X(7), Y(16.5f), X(12.5f), Y(22), 3.4f * u, fg);
        g.line(X(12.5f), Y(22), X(25.5f), Y(9), 3.4f * u, fg);
        // Mitred corner: a square the width of the strokes, on the joint.
        g.tri(X(10.1f), Y(22), X(12.5f), Y(19.6f), X(14.9f), Y(22), fg);
        g.tri(X(10.1f), Y(22), X(14.9f), Y(22), X(12.5f), Y(24.4f), fg);
        break;

    case IconId::Keyboard:   // body 24x19 with two rows of four keys and a space bar
        g.roundRect(std::round(X(4)), std::round(Y(7)), std::round(24 * u), std::round(19 * u), 2.5f * u, fg);
        for (int row = 0; row < 2; row++)
            for (int col = 0; col < 4; col++) R(7 + col * 5, 10 + row * 5, 3, 3, bg);
        R(11, 20, 10, 3, bg);
        break;

    case IconId::Pen:   // a pencil writing a line
        g.line(X(11.5f), Y(20.5f), X(19.4f), Y(12.6f), 5 * u, fg);
        g.line(X(20.6f), Y(11.4f), X(24), Y(8), 5 * u, fg);   // eraser band
        g.tri(X(9.7f), Y(18.7f), X(13.3f), Y(22.3f), X(7), Y(25), fg);
        R(14, 24, 12, 2, fg);
        break;

    case IconId::Level:   // spirit level: a bar with a vial window and its bubble
        g.roundRect(std::round(X(2)), std::round(Y(9)), std::round(28 * u), std::round(14 * u), 2.5f * u, fg);
        g.roundRect(std::round(X(8)), std::round(Y(12)), std::round(16 * u), std::round(8 * u), 4 * u, bg);
        R(11, 12, 1, 8, fg);   // marks either side of the bubble
        R(20, 12, 1, 8, fg);
        g.circle(X(16), Y(16), 2.6f * u, fg);
        g.circle(X(5), Y(16), 1.2f * u, bg);   // end screws
        g.circle(X(27), Y(16), 1.2f * u, bg);
        break;

    case IconId::Countdowns:   // a chequered finish flag: the day you're counting to
        R(6, 3, 3, 26, fg);    // pole
        R(4, 27, 7, 2, fg);    // foot
        R(9, 4, 18, 15, fg);
        for (int row = 0; row < 3; row++)
            for (int col = 0; col < 3; col++)
                if ((row + col) % 2) R(9 + col * 6, 4 + row * 5, 6, 5, bg);
        break;

    case IconId::Habits:   // a flame (keep the streak going) with a check cut out
        g.circle(X(16), Y(20), 9 * u, fg);
        g.tri(X(7.2f), Y(18.5f), X(24.8f), Y(18.5f), X(15), Y(2), fg);
        g.tri(X(19), Y(12), X(25), Y(19), X(24.5f), Y(7), fg);   // a side flicker
        g.line(X(11.5f), Y(20.5f), X(14.8f), Y(23.8f), 2.6f * u, bg);
        g.line(X(14.8f), Y(23.8f), X(21), Y(16.5f), 2.6f * u, bg);
        break;

    case IconId::Mic: {   // capsule on a U-shaped holder, stem and foot
        g.roundRect(std::round(X(11)), std::round(Y(3)), std::round(10 * u), std::round(17 * u), 5 * u, fg);
        const float r = 8.5f;
        float px = 16 + r, py = 14;
        for (int i = 1; i <= 10; i++) {   // lower half circle around the capsule
            const float a = kPi * i / 10;
            const float nx = 16 + cosf(a) * r, ny = 14 + sinf(a) * r;
            g.line(X(px), Y(py), X(nx), Y(ny), 2.4f * u, fg);
            px = nx;
            py = ny;
        }
        R(15, 23, 2, 4, fg);
        R(10, 27, 12, 2, fg);
        break;
    }

    case IconId::Play:
        g.tri(X(10), Y(6.5f), X(10), Y(25.5f), X(25.5f), Y(16), fg);
        break;

    case IconId::Pause:
        R(9, 7, 5, 18, fg);
        R(18, 7, 5, 18, fg);
        break;

    case IconId::Stop:
        g.roundRect(std::round(X(8)), std::round(Y(8)), std::round(16 * u), std::round(16 * u), 2 * u, fg);
        break;

    case IconId::Journal:   // a bound book: the spine and a bookmark ribbon from the top edge
        g.roundRect(std::round(X(6)), std::round(Y(3)), std::round(20 * u), std::round(26 * u), 2.5f * u, fg);
        R(10, 3, 2, 26, bg);    // where the spine meets the cover
        R(18, 3, 4, 13, bg);    // ribbon, with a notched end
        g.tri(X(18), Y(16.2f), X(22), Y(16.2f), X(20), Y(13.2f), fg);
        R(14, 21, 8, 2, bg);    // title label
        break;
    case IconId::Lists:   // a clipboard: two ticked lines and one still to do
        g.roundRect(std::round(X(6)), std::round(Y(5)), std::round(20 * u), std::round(25 * u), 2.5f * u, fg);
        R(11, 2, 10, 6, fg);   // the clip, with a gap below it
        R(13, 3, 6, 2, bg);
        R(10, 8, 12, 1, bg);
        for (int i = 0; i < 3; i++) {
            const float y = 12 + i * 6;   // rows at 12, 18, 24
            if (i < 2) {
                g.line(X(9), Y(y + 1), X(10.6f), Y(y + 2.6f), 1.5f * u, bg);
                g.line(X(10.6f), Y(y + 2.6f), X(13.4f), Y(y - 0.4f), 1.5f * u, bg);
            } else {
                R(9, y - 1, 4, 4, bg);   // an empty box
                R(10, y, 2, 2, fg);
            }
            R(15, y, i == 1 ? 6 : 8, 2, bg);
        }
        break;
    case IconId::Expenses:   // a wallet with a coin going in
        g.circle(X(17), Y(7.5f), 5.5f * u, fg);
        R(16, 4.5f, 2, 6, bg);   // the coin's mark
        g.roundRect(std::round(X(3)), std::round(Y(14)), std::round(24 * u), std::round(15 * u), 3 * u, fg);
        g.roundRect(std::round(X(19)), std::round(Y(18)), std::round(11 * u), std::round(7 * u), 2 * u, fg);   // clasp tab
        g.circle(X(24), Y(21.5f), 1.7f * u, bg);
        break;

    case IconId::Transfer: {   // Wi-Fi: a dot and two arcs fanning up from it (no cut-outs)
        auto arc = [&](float r) {
            const int n = 10;
            const float a0 = -kPi * 0.76f, a1 = -kPi * 0.24f;
            for (int i = 0; i < n; i++) {
                const float t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
                g.line(X(16 + r * std::cos(t0)), Y(25 + r * std::sin(t0)), X(16 + r * std::cos(t1)),
                       Y(25 + r * std::sin(t1)), 3.4f * u, fg);
                g.circle(X(16 + r * std::cos(t1)), Y(25 + r * std::sin(t1)), 1.7f * u, fg);   // round joins and end
            }
            g.circle(X(16 + r * std::cos(a0)), Y(25 + r * std::sin(a0)), 1.7f * u, fg);
        };
        arc(8.5f);
        arc(15.5f);
        g.circle(X(16), Y(25), 3 * u, fg);
        break;
    }

    case IconId::Key:   // a key lying diagonally: round bow with a hole, shaft, two teeth
        g.ring(X(10), Y(22), 3 * u, 7.5f * u, fg);
        g.line(X(15), Y(17), X(27), Y(5), 4 * u, fg);
        g.line(X(22.5f), Y(9.5f), X(26.5f), Y(13.5f), 3.6f * u, fg);
        g.line(X(18.5f), Y(13.5f), X(21.5f), Y(16.5f), 3.6f * u, fg);
        break;

    case IconId::Shield: {   // a shield (flat top, pointed bottom) with a check cut out
        g.roundRect(std::round(X(6)), std::round(Y(3)), std::round(20 * u), std::round(14 * u), 2.5f * u, fg);
        g.tri(X(6), Y(15), X(26), Y(15), X(16), Y(30), fg);
        g.tri(X(6), Y(14), X(6), Y(19), X(11), Y(23), fg);     // round out the sides toward the point
        g.tri(X(26), Y(14), X(26), Y(19), X(21), Y(23), fg);
        g.line(X(11), Y(15.5f), X(14.8f), Y(19.5f), 3 * u, bg);
        g.line(X(14), Y(19.5f), X(21.5f), Y(10.5f), 3 * u, bg);
        break;
    }

    case IconId::Beam: {   // a handheld (screen cut out) with waves going out to the right
        g.roundRect(X(3), Y(7), 11 * u, 18 * u, 2.5f * u, fg);
        g.rect(X(5.5f), Y(9.5f), 6 * u, 6 * u, bg);
        g.circle(X(8.5f), Y(20.5f), 1.6f * u, bg);
        auto arc = [&](float r) {
            const int n = 8;
            const float a0 = -kPi * 0.27f, a1 = kPi * 0.27f;
            for (int i = 0; i < n; i++) {
                const float t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
                g.line(X(14 + r * std::cos(t0)), Y(16 + r * std::sin(t0)), X(14 + r * std::cos(t1)),
                       Y(16 + r * std::sin(t1)), 2.8f * u, fg);
                g.circle(X(14 + r * std::cos(t1)), Y(16 + r * std::sin(t1)), 1.4f * u, fg);
            }
            g.circle(X(14 + r * std::cos(a0)), Y(16 + r * std::sin(a0)), 1.4f * u, fg);
        };
        arc(5.5f);
        arc(10.5f);
        arc(15.5f);
        break;
    }
    case IconId::Qr: {   // a QR code: three finder squares and a few data modules
        for (int i = 0; i < 3; i++) {
            const float fx = i == 1 ? 19 : 4, fy = i == 2 ? 19 : 4;
            R(fx, fy, 9, 9, fg);
            R(fx + 2, fy + 2, 5, 5, bg);
            R(fx + 3, fy + 3, 3, 3, fg);
        }
        R(19, 19, 3, 3, fg);
        R(25, 19, 3, 3, fg);
        R(22, 22, 3, 3, fg);
        R(19, 25, 3, 3, fg);
        R(25, 25, 3, 3, fg);
        R(15, 4, 3, 3, fg);
        R(15, 10, 3, 3, fg);
        R(4, 15, 3, 3, fg);
        R(10, 15, 3, 3, fg);
        break;
    }
    case IconId::Tuner: {   // a tuning fork: two prongs on a U, and its stem
        g.roundRect(X(9), Y(10), 14 * u, 12 * u, 7 * u, fg);   // the U's rounded bottom
        R(9, 3, 4, 13, fg);                                    // prongs
        R(19, 3, 4, 13, fg);
        R(13, 2, 6, 14, bg);                                   // the gap between them
        g.circle(X(16), Y(15.5f), 3 * u, bg);
        R(14.5f, 21, 3, 9, fg);                                // stem
        break;
    }
    case IconId::Games: {   // a game controller: rounded body, grips, a D-pad and two buttons
        g.roundRect(std::round(X(2)), std::round(Y(9)), std::round(28 * u), std::round(14 * u), 6 * u, fg);
        g.circle(X(8), Y(21), 5.5f * u, fg);    // grips
        g.circle(X(24), Y(21), 5.5f * u, fg);
        R(6, 14, 7, 2, bg);                      // D-pad
        R(8.5f, 11.5f, 2, 7, bg);
        g.circle(X(21.5f), Y(17), 1.9f * u, bg);  // buttons
        g.circle(X(25.5f), Y(13.5f), 1.9f * u, bg);
        break;
    }
    }
}

void drawAppTile(Gfx& g, IconId id, float x, float y, float size, u32 colorTop, u32 colorBottom)
{
    const float r = size * 0.24f;
    g.roundRect(x, y + size * 0.06f, size, size, r, theme::kShadow);
    g.roundRectV(x, y, size, size, r, colorTop, colorBottom);
    // Gloss highlight across the top half, like the 3DS menu icons.
    g.roundRectV(x + 2, y + 2, size - 4, size * 0.48f, r - 2,
                 theme::hex(0xFFFFFF, 0x66), theme::hex(0xFFFFFF, 0x08));
    // 32 px on a 42 px launcher tile: one design unit per pixel.
    drawIcon(g, id, x + size * 0.5f, y + size * 0.5f, std::round(size * 0.76f),
             theme::kWhite, theme::lerp(colorTop, colorBottom, 0.5f));
}
