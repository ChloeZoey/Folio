#pragma once
// Games: the list of games (games/GameList), each with its badge, a line
// about it and how it's going (read from the game's save); the top screen
// describes the selected one with its statistics. A or a double tap plays.

#include <string>
#include <vector>

#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/Widgets.hpp"

class GamesScene : public Scene {
public:
    GamesScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Games"; }
    void onResume(App& app) override;

    // Opens a game by its index in games::GameList (quick actions).
    void open(App& app, int index);

private:
    void readStatus();

    struct Status {
        std::string line;                 // under the name in the list
        std::vector<std::string> lines;   // on the top screen
    };
    std::vector<Status> status_;
    ListView list_;
    BackButton back_;
};
