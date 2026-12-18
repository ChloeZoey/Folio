#pragma once
// The games in the Games app, in menu order. Each game is a Scene with a
// no-argument constructor and keeps its own save, sdmc:/3ds/Folio/games/<id>.json.
//
// The hub shows a status for each game read from that save, if the game
// writes one: a top-level "hub" object,
//   "hub": {"status": "In progress", "lines": ["Won 3 of 7", "Best time 4:12"]}
// where "status" is the short line under the game's name in the list and
// "lines" (up to four) are shown on the top screen.

#include <3ds/types.h>
#include <memory>
#include <string>

class Gfx;
class Scene;

namespace games {

struct GameInfo {
    const char* id;            // save file name and debug scene name ("solitaire")
    const char* title;
    const char* description;   // one line
    u32 color;                 // badge and accent
    std::unique_ptr<Scene> (*factory)();   // nullptr: coming soon
};

template <typename T> std::unique_ptr<Scene> make() { return std::make_unique<T>(); }

int count();
const GameInfo& get(int index);
int find(const char* id);   // -1 if none

// The game's badge: a rounded square in its colour with its glyph.
void drawBadge(Gfx& g, int index, float x, float y, float size, bool dim = false);

// Full path of sdmc:/3ds/Folio/games/<id>.json; makes the folder the first time.
std::string savePath(const char* id);

} // namespace games
