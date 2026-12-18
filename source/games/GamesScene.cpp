#include "games/GamesScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "core/App.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "games/BricksLogic.hpp"
#include "games/GameList.hpp"
#include "games/MinesLogic.hpp"
#include "games/SudokuLogic.hpp"
#include "games/WordGuessLogic.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
constexpr float kListY = 38, kListH = 180, kRowH = 36;
int g_lastSelected = 0;   // the list comes back where it was

// Debug "games/demo": each game's own summary of a sample state, nothing read.
games::Hub demoHub(const char* id)
{
    if (strcmp(id, "sudoku") == 0) {
        sudoku::Game g;
        g.difficulty = sudoku::Medium;
        for (int i = 0; i < 50; i++) g.values[i] = (uint8_t)(i % 9 + 1);
        g.seconds = 312;
        const double best[sudoku::kDifficulties] = {251, 498, 0};
        const int solved[sudoku::kDifficulties] = {9, 4, 1};
        return sudoku::hubSummary(&g, best, solved);
    }
    if (strcmp(id, "mines") == 0) {
        const double best[mines::kSizes] = {42, 0, 0};
        const int won[mines::kSizes] = {3, 0, 0}, played[mines::kSizes] = {7, 2, 0};
        return mines::hubSummary(nullptr, best, won, played);
    }
    if (strcmp(id, "wordguess") == 0) {
        using namespace wordguess;
        const int today = date::today();
        Save s;
        s.daily.start(dailyWord(today), today);
        for (int k = 1; k <= 3; k++) s.daily.guesses.push_back(dailyWord(date::addDays(today, -k)));
        s.dailyStats.played = 21;
        s.dailyStats.wins = 18;
        s.dailyStats.streak = 4;
        s.dailyStats.best = 9;
        s.dailyStats.lastDate = date::addDays(today, -1);
        s.practiceStats.played = 8;
        s.practiceStats.wins = 5;
        return hubSummary(s, today);
    }
    if (strcmp(id, "bricks") == 0) {
        bricks::Game g;
        g.levelIndex = 7;
        g.score = 1240;
        return bricks::hubSummary(&g, 18420, 12, 23);
    }
    // Solitaire builds its summary in its scene: the same wording.
    return {"In progress, 42 moves", {"Won 12 of 31 games", "Best time 3:48", "Best score 4860", "Game in progress: 6:15, 42 moves"}};
}
}

GamesScene::GamesScene()
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(kRowH);
    list_.setSelectFirst(true);
    list_.setCount(games::count());
    list_.setSelected(std::clamp(g_lastSelected, 0, games::count() - 1));
    if (debugDemo())   // "games/demo/<id>": that game selected
        for (int i = 0; i < games::count(); i++)
            if (debugFlag((std::string("/") + games::get(i).id).c_str())) list_.setSelected(i);
    readStatus();
}

void GamesScene::onResume(App&) { readStatus(); }

// Each game's own summary, from its save's "hub" object (see GameList.hpp).
void GamesScene::readStatus()
{
    status_.assign(games::count(), Status{});
    const int today = date::today();
    for (int i = 0; i < games::count(); i++) {
        const games::GameInfo& gi = games::get(i);
        if (!gi.factory) continue;
        if (debugDemo()) {
            games::Hub h = demoHub(gi.id);
            status_[i].line = h.status;
            status_[i].lines = h.lines;
            continue;
        }
        json::Ref root = json::load(games::savePath(gi.id));
        json_t* hub = root ? json_object_get(root.get(), "hub") : nullptr;
        if (!hub) continue;
        // A summary written for another day: what it says for later days.
        json_t* later = json_object_get(hub, "later");
        if (json_is_object(later) && json::integer(hub, "date") != today) hub = later;
        status_[i].line = json::str(hub, "status");
        json_t* lines = json_object_get(hub, "lines");
        for (size_t k = 0; k < json_array_size(lines) && k < 4; k++)
            if (json_is_string(json_array_get(lines, k))) status_[i].lines.push_back(json_string_value(json_array_get(lines, k)));
    }
}

void GamesScene::open(App& app, int index)
{
    if (index < 0 || index >= games::count()) return;
    const games::GameInfo& gi = games::get(index);
    list_.setSelected(index);
    g_lastSelected = index;
    if (!gi.factory) {
        sound::play(Sfx::Error);
        char buf[64];
        snprintf(buf, sizeof buf, "%s is coming soon", gi.title);
        app.toast(buf);
        return;
    }
    sound::play(Sfx::Open);
    app.push(gi.factory());
}

void GamesScene::update(App& app, const Input& in, float dt)
{
    if (back_.update(in) || in.pressed(KEY_B)) {
        sound::play(Sfx::Close);
        app.pop();
        return;
    }
    const int picked = list_.update(in, dt);
    g_lastSelected = list_.selected();
    if (picked >= 0) open(app, picked);
}

void GamesScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text("Games", kBackRight + 8, 10, 0.6f, kInk);
    g.text("\uE000 Play", 314, 13, 0.42f, kInkSoft, Align::Right);
    const int pressed = list_.pressedRow();
    list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        const games::GameInfo& gi = games::get(i);
        const bool soon = !gi.factory;
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 9,
                    sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90))));
        games::drawBadge(g, i, x + 7, y + 5, h - 10, soon);
        const float tx = x + h + 4;
        g.text(gi.title, tx, y + 3, 0.5f, soon ? kInkSoft : kInk);
        const std::string& st = status_[i].line;
        const char* sub = soon ? "Coming soon" : st.empty() ? gi.description : st.c_str();
        g.textFit(sub, tx, y + 19, w - (tx - x) - 14, 0.38f, soon ? fade(kInkSoft, 0.8f) : kInkSoft);
    });
}

void GamesScene::drawTop(Gfx& g)
{
    const int i = std::clamp(list_.selected(), 0, games::count() - 1);
    const games::GameInfo& gi = games::get(i);
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    g.rect(14, 40, 4, 180, gi.color);

    g.setDepth(depth::kHero);
    games::drawBadge(g, i, 34, 44, 64, !gi.factory);
    g.setDepth(depth::kContent);
    g.text(gi.title, 114, 46, 0.9f, kInk);
    g.textWrapped(gi.description, 114, 80, 0.48f, kInkSoft, 256);

    g.rect(34, 126, 332, 1, inkA(0x20));
    if (!gi.factory) {
        g.text("Coming soon", 34, 138, 0.55f, kInkSoft);
        g.text("This game isn't in this version of Folio yet.", 34, 162, 0.45f, kInkSoft);
        return;
    }
    const Status& st = status_[i];
    if (st.lines.empty()) {
        g.text("Not played yet", 34, 138, 0.55f, kInkSoft);
    } else {
        for (size_t k = 0; k < st.lines.size(); k++)
            g.textFit(st.lines[k].c_str(), 34, 136 + k * 20.0f, 332, 0.5f, k == 0 ? kInk : kInkSoft);
    }
    g.text("\uE000 Play   \uE001 Back", 366, 212, 0.42f, kInkSoft, Align::Right);
}
