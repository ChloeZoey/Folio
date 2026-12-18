#include "games/GameList.hpp"

#include <cmath>
#include <cstring>

#include "core/Json.hpp"
#include "core/Storage.hpp"
#include "games/BricksScene.hpp"
#include "games/MinesScene.hpp"
#include "games/SolitaireScene.hpp"
#include "games/SudokuScene.hpp"
#include "games/WordGuessScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace games {

namespace {
// Adding a game is one line here (and its scene's header above).
const GameInfo kGames[] = {
    {"solitaire", "Solitaire", "Klondike: build four suits from ace to king.", hex(0x1F8A5B), &make<SolitaireScene>},
    {"sudoku", "Sudoku", "Fill the grid so every row, column and box has 1-9.", hex(0x3E6FD8), &make<SudokuScene>},
    {"mines", "Mines", "Clear the field without digging up a mine.", hex(0xD9573A), &make<MinesScene>},
    {"wordguess", "Word guess", "Find the five-letter word in six tries.", hex(0xC9932B), &make<WordGuessScene>},
    {"bricks", "Bricks", "Bounce the ball and clear every brick: 15 levels and power-ups.", hex(0x9A4FD0), &make<BricksScene>},
};

constexpr float kPi = 3.14159265f;

// The glyphs, on a 32-unit grid like the app icons, in white.
void glyph(Gfx& g, const char* id, float cx, float cy, float size, u32 fg, u32 bg)
{
    const float u = size / 32.0f;
    auto X = [&](float v) { return cx + (v - 16) * u; };
    auto Y = [&](float v) { return cy + (v - 16) * u; };
    if (strcmp(id, "solitaire") == 0) {   // a spade
        g.circle(X(11), Y(17), 6 * u, fg);
        g.circle(X(21), Y(17), 6 * u, fg);
        g.tri(X(5.3f), Y(15), X(26.7f), Y(15), X(16), Y(3), fg);
        g.tri(X(16), Y(17), X(11), Y(28), X(21), Y(28), fg);
    } else if (strcmp(id, "sudoku") == 0) {   // a 3x3 grid with two filled cells
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) {
                const bool on = (r == 0 && c == 0) || (r == 1 && c == 2) || (r == 2 && c == 1);
                g.rect(std::round(X(5 + c * 8)), std::round(Y(5 + r * 8)), std::round(7 * u), std::round(7 * u),
                       on ? fg : fade(fg, 0.45f));
            }
    } else if (strcmp(id, "mines") == 0) {   // a mine: a ball with spikes and a shine
        for (int i = 0; i < 4; i++) {
            const float a = i * kPi / 4;
            g.line(X(16 - 12 * std::cos(a)), Y(17 - 12 * std::sin(a)), X(16 + 12 * std::cos(a)),
                   Y(17 + 12 * std::sin(a)), 2.6f * u, fg);
        }
        g.circle(X(16), Y(17), 8 * u, fg);
        g.circle(X(13), Y(14), 2.2f * u, bg);
    } else if (strcmp(id, "wordguess") == 0) {   // three letter tiles, the middle one lit
        for (int i = 0; i < 3; i++) {
            const float x = 3 + i * 9.5f;
            if (i == 1) g.roundRect(X(x), Y(10), 8 * u, 12 * u, 1.5f * u, fg);
            else {
                g.roundRect(X(x), Y(10), 8 * u, 12 * u, 1.5f * u, fg);
                g.roundRect(X(x + 1.4f), Y(11.4f), 5.2f * u, 9.2f * u, 1 * u, bg);
            }
        }
    } else if (strcmp(id, "bricks") == 0) {   // two rows of bricks, a ball and a paddle
        for (int r = 0; r < 2; r++)
            for (int c = 0; c < 3; c++)
                g.rect(std::round(X(4 + c * 8.5f + (r ? 0 : 0))), std::round(Y(5 + r * 5)), std::round(7.5f * u),
                       std::round(4 * u), r ? fade(fg, 0.7f) : fg);
        g.circle(X(19), Y(19.5f), 2.6f * u, fg);
        g.roundRect(X(8), Y(25), 16 * u, 3.5f * u, 1.7f * u, fg);
    } else {
        const char s[2] = {id[0] ? (char)(id[0] & ~0x20) : '?', 0};
        g.text(s, cx, cy - g.lineHeight(size / 40.0f) * 0.5f, size / 40.0f, fg, Align::Center);
    }
}
} // namespace

int count() { return (int)(sizeof kGames / sizeof kGames[0]); }
const GameInfo& get(int index) { return kGames[index]; }

int find(const char* id)
{
    for (int i = 0; i < count(); i++)
        if (strcmp(kGames[i].id, id) == 0) return i;
    return -1;
}

void drawBadge(Gfx& g, int index, float x, float y, float size, bool dim)
{
    const GameInfo& gi = kGames[index];
    const u32 c = dim ? lerp(gi.color, ui(hex(0xC8D2DC)), 0.6f) : gi.color;
    g.roundRectV(x, y, size, size, size * 0.26f, lerp(c, kWhite, 0.22f), c);
    glyph(g, gi.id, x + size * 0.5f, y + size * 0.5f, size * 0.78f, kWhite, c);
}

std::string savePath(const char* id)
{
    static bool made = false;
    if (!made) {
        storage::makeDir(storage::path("games"));
        made = true;
    }
    return storage::path(std::string("games/") + id + ".json");
}

void setHub(json_t* root, const Hub& h)
{
    json_t* hub = json_object();
    json::set(hub, "status", h.status);
    json_t* lines = json_array();
    for (size_t i = 0; i < h.lines.size() && (int)i < kHubLines; i++) json_array_append_new(lines, json_string(h.lines[i].c_str()));
    json_object_set_new(hub, "lines", lines);
    json_object_set_new(root, "hub", hub);
}

} // namespace games
