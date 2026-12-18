#include "games/SudokuScene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "games/DigitInk.hpp"
#include "games/GameList.hpp"
#include "hw/HandwritingStore.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;
using namespace sudoku;

namespace {
const char* kFile = "games/sudoku.json";
const u32 kAccentSudoku = hex(0x5A63D8);

// Grid on the left of the touch screen; the pad on the right.
constexpr float kGX = 6, kGY = 10, kCell = 24, kGridPx = kCell * 9;
constexpr float kPadX = 228;
constexpr float kInkIdle = 0.6f;   // seconds after the pen lifts before reading

struct Rect { float x, y, w, h; };
enum Btn { kDigit0 = 0, kPencil = 9, kErase, kUndo, kHint, kWrite, kMenu, kBtns };
Rect btnRect(int b)
{
    if (b < 9) return {kPadX + (b % 3) * 30.0f, 38 + (b / 3) * 30.0f, 28, 28};
    switch (b) {
    case kPencil: return {kPadX, 132, 43, 30};
    case kErase: return {kPadX + 45, 132, 43, 30};
    case kUndo: return {kPadX, 166, 43, 30};
    case kHint: return {kPadX + 45, 166, 43, 30};
    case kWrite: return {kPadX, 200, 88, 32};
    default: return {kPadX + 34, 6, 54, 26};   // Menu
    }
}
bool tapped(const Input& in, const Rect& r) { return in.tappedIn(r.x, r.y, r.w, r.h); }
bool holding(const Input& in, const Rect& r) { return in.holdingIn(r.x, r.y, r.w, r.h); }

// The number picker (A): 3x3 keys over the grid, near the selected cell.
constexpr float kPickKey = 36, kPickPad = 6, kPickW = kPickKey * 3 + kPickPad * 2;
Rect pickerRect(int sel)
{
    const float cx = kGX + (colOf(sel) + 0.5f) * kCell, cy = kGY + (rowOf(sel) + 0.5f) * kCell;
    float x = cx - kPickW * 0.5f, y = cy - kPickW * 0.5f;
    x = std::clamp(x, kGX, kGX + kGridPx - kPickW);
    y = std::clamp(y, kGY, kGY + kGridPx - kPickW);
    return {x, y, kPickW, kPickW};
}

// User digits: the accent, deep in light mode and light in dark mode.
u32 entryInk() { return g_dark ? hex(0xA9B0FF) : hex(0x3640B0); }

void fmtTime(char* out, size_t n, double secs)
{
    const long s = (long)secs;
    if (s >= 3600) snprintf(out, n, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
    else snprintf(out, n, "%ld:%02ld", s / 60, s % 60);
}

uint64_t freshSeed() { return (uint64_t)rtc::nowMs() * 2654435761ull ^ svcGetSystemTick(); }

const char kDigits[10][2] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
} // namespace

SudokuScene::SudokuScene()
{
    back_.x = kPadX;
    back_.y = 6;
    demo_ = debugDemo() || debugFlag("/write");
    load();
    if (demo_) {
        // Screenshots: a Medium game partly done, with pencil marks, one
        // mistake and a cell selected that has marks.
        game_.start(generate(Medium, 2024));
        Rng r(7);
        for (int i = 0; i < 81; i++)
            if (!game_.values[i] && r.below(100) < 35) game_.values[i] = game_.solution[i];
        for (int i = 0; i < 81; i++)
            if (!game_.values[i] && r.below(100) < 55) {
                const uint16_t c = candidates(game_.values, i);
                for (int d = 1; d <= 9; d++)
                    if ((c & (1 << d)) && (d == game_.solution[i] || r.below(100) < 75)) game_.notes[i] |= (uint16_t)(1 << d);
            }
        for (int i = 0; i < 81; i++)   // one wrong entry
            if (!game_.values[i] && !game_.notes[i]) { game_.values[i] = (uint8_t)(game_.solution[i] % 9 + 1); break; }
        game_.mistakes = 1;
        game_.seconds = 312;
        sel_ = 0;
        for (int i = 0; i < 81; i++)   // the cell with the most marks
            if (__builtin_popcount(game_.notes[i]) > __builtin_popcount(game_.notes[sel_])) sel_ = i;
        haveGame_ = true;
        solved_ = false;
        if (debugFlag("/write")) {
            write_ = true;
            // A 7 being written over the grid, left unread.
            const hw::Recognizer& rec = hwstore::recognizer();
            for (const auto& shape : rec.builtinShapes()) {
                if (shape.ch != "7") continue;
                for (const hw::Stroke& s : shape.strokes) {
                    hw::Stroke t;
                    for (const hw::P& p : s) t.push_back({70 + p.x * 70, 190 + p.y * 90});
                    ink_.push_back(t);
                }
                break;
            }
        }
    }
    aptHook(&hook_, aptHookCb, this);
}

SudokuScene::~SudokuScene()
{
    aptUnhook(&hook_);
    save();
}

void SudokuScene::aptHookCb(APT_HookType hook, void* self)
{
    if (hook != APTHOOK_ONSUSPEND && hook != APTHOOK_ONSLEEP && hook != APTHOOK_ONEXIT) return;
    SudokuScene* s = (SudokuScene*)self;
    s->save();
    storage::flushFor(1000);
}

// --- saving -------------------------------------------------------------------

void SudokuScene::load()
{
    json::Ref root = json::load(storage::path(kFile));
    if (!root) return;
    json_t* r = root.get();
    for (int d = 0; d < kDifficulties; d++) {
        char key[16];
        snprintf(key, sizeof key, "best%d", d);
        best_[d] = std::max(0.0, json::real(r, key, 0));
        snprintf(key, sizeof key, "won%d", d);
        won_[d] = (int)std::max(0LL, json::integer(r, key, 0));
    }
    nextDifficulty_ = std::clamp((int)json::integer(r, "difficulty", Easy), 0, kDifficulties - 1);
    showConflicts_ = json::boolean(r, "conflicts", true);
    showMistakes_ = json::boolean(r, "mistakes", true);
    pencil_ = json::boolean(r, "pencil", false);
    write_ = json::boolean(r, "write", false);
    sel_ = std::clamp((int)json::integer(r, "selected", 40), 0, 80);
    const std::string text = json::str(r, "game");
    if (!text.empty() && game_.load(text)) {
        haveGame_ = true;
        solved_ = game_.solved();
    }
}

void SudokuScene::save()
{
    saveIn_ = -1;
    if (demo_) return;
    storage::makeDir(storage::path("games"));
    json::Ref root(json_object());
    json_t* r = root.get();
    json::set(r, "version", 1);
    if (haveGame_) json::set(r, "game", game_.save());
    json::set(r, "difficulty", nextDifficulty_);
    json::set(r, "conflicts", showConflicts_);
    json::set(r, "mistakes", showMistakes_);
    json::set(r, "pencil", pencil_);
    json::set(r, "write", write_);
    json::set(r, "selected", sel_);
    for (int d = 0; d < kDifficulties; d++) {
        char key[16];
        snprintf(key, sizeof key, "best%d", d);
        json::set(r, key, best_[d]);
        snprintf(key, sizeof key, "won%d", d);
        json::set(r, key, won_[d]);
    }
    games::setHub(r, hubSummary(unfinished() ? &game_ : nullptr, best_, won_));   // for the Games list
    json::save(storage::path(kFile), r);
}

// --- actions --------------------------------------------------------------------

bool SudokuScene::unfinished() const
{
    return haveGame_ && !solved_ && game_.values != game_.givens;
}

void SudokuScene::flash(const char* msg, bool error)
{
    msg_ = msg;
    msgError_ = error;
    msgTime_ = 2.2f;
}

void SudokuScene::newGame(App& app, int difficulty)
{
    Puzzle p;
    const uint64_t seed = freshSeed();
    // Usually instant; a Hard one can take a moment on an Old 3DS.
    app.runBusy("Making a puzzle", [&](const Progress&) { p = generate(difficulty, seed); });
    game_.start(p);
    haveGame_ = true;
    solved_ = false;
    newBest_ = false;
    nextDifficulty_ = difficulty;
    picker_ = false;
    ink_.clear();
    sel_ = 40;
    save();
}

void SudokuScene::askNewGame(App& app, int difficulty)
{
    if (!unfinished()) { newGame(app, difficulty); return; }
    app.push(std::make_unique<DialogScene>(
        "Start a new puzzle?", "The one you're playing will be lost.", "New puzzle", "Keep playing",
        [this, difficulty](App& a, bool ok) { if (ok) newGame(a, difficulty); }, true));
}

void SudokuScene::openMenu(App& app)
{
    sound::play(Sfx::Open);
    std::vector<std::string> opts = {"New Easy puzzle", "New Medium puzzle", "New Hard puzzle", "Restart this puzzle",
                                     std::string("Show conflicts: ") + (showConflicts_ ? "On" : "Off"),
                                     std::string("Show mistakes: ") + (showMistakes_ ? "On" : "Off")};
    app.push(std::make_unique<ActionSheetScene>("Sudoku", opts, [this](App& a, int c) {
        if (c >= 0 && c < 3) askNewGame(a, c);
        else if (c == 3 && haveGame_) {
            if (game_.values == game_.givens && !solved_) return;
            a.push(std::make_unique<DialogScene>("Restart this puzzle?", "Your entries and pencil marks are cleared.",
                                                 "Restart", "Cancel", [this](App&, bool ok) {
                                                     if (!ok) return;
                                                     game_.restart();
                                                     solved_ = false;
                                                     newBest_ = false;
                                                     save();
                                                 }, true));
        } else if (c == 4) { showConflicts_ = !showConflicts_; dirty(); }
        else if (c == 5) { showMistakes_ = !showMistakes_; dirty(); }
    }));
}

void SudokuScene::input(int d)
{
    if (solved_ || d < 1 || d > 9) return;
    if (game_.isGiven(sel_)) { flash("That number is part of the puzzle", true); sound::play(Sfx::Error); return; }
    if (pencil_) {
        if (!game_.empty(sel_)) { flash("Erase the number first to add pencil marks", true); sound::play(Sfx::Error); return; }
        game_.toggleNote(sel_, d);
        sound::play(Sfx::Tap);
        dirty();
        return;
    }
    switch (game_.place(sel_, d)) {
    case Game::Move::Wrong: sound::play(showMistakes_ ? Sfx::Error : Sfx::Tap); break;
    case Game::Move::Solved: solvedNow(); return;
    case Game::Move::Placed: sound::play(Sfx::Tap); break;
    case Game::Move::None: break;
    }
    dirty();
}

void SudokuScene::erase()
{
    if (solved_) return;
    if (game_.erase(sel_)) { sound::play(Sfx::Close); dirty(); }
    else sound::play(Sfx::Error);
}

void SudokuScene::undo()
{
    if (solved_) return;
    if (game_.undo()) { sound::play(Sfx::Close); dirty(); }
    else { flash("Nothing to undo"); sound::play(Sfx::Error); }
}

void SudokuScene::hint()
{
    if (solved_) return;
    const int at = game_.hint(sel_);
    if (at < 0) return;
    sel_ = at;
    if (game_.solved()) { solvedNow(); return; }
    flash("Hint: this number fits here");
    sound::play(Sfx::Chime);
    dirty();
}

void SudokuScene::togglePencil()
{
    pencil_ = !pencil_;
    sound::play(Sfx::Toggle);
    dirty();
}

void SudokuScene::toggleWrite()
{
    write_ = !write_;
    ink_.clear();
    inking_ = false;
    if (write_) {
        flash("Write a number on the grid; tap to pick a cell");
        hwstore::recognizer();   // ready before the first digit
    }
    sound::play(Sfx::Toggle);
    dirty();
}

void SudokuScene::readInk()
{
    const int d = digitink::read(hwstore::recognizer(), ink_);
    ink_.clear();
    if (!d) { flash("Couldn't read that: write a number from 1 to 9", true); sound::play(Sfx::Error); return; }
    read_ = d;
    readFlash_ = 0.8f;
    input(d);
}

void SudokuScene::solvedNow()
{
    solved_ = true;
    picker_ = false;
    ink_.clear();
    const int d = game_.difficulty;
    won_[d]++;
    newBest_ = false;
    if (game_.hints == 0 && (best_[d] <= 0 || game_.seconds < best_[d])) {
        newBest_ = best_[d] > 0;
        best_[d] = game_.seconds;
    }
    sound::play(Sfx::Success);
    save();
}

// --- update ---------------------------------------------------------------------

void SudokuScene::update(App& app, const Input& in, float dt)
{
    if (!haveGame_) { newGame(app, nextDifficulty_); return; }
    if (!solved_) game_.seconds += dt;
    if (msgTime_ > 0 && (msgTime_ -= dt) <= 0) msg_ = nullptr;
    if (readFlash_ > 0) readFlash_ -= dt;
    if (saveIn_ > 0 && (saveIn_ -= dt) <= 0) save();

    if (back_.update(in) || (in.pressed(KEY_B) && !picker_)) {
        sound::play(Sfx::Close);
        save();   // now, so the Games list shows it
        app.pop();
        return;
    }

    pressed_ = -1;
    for (int b = 0; b < kBtns; b++)
        if (holding(in, btnRect(b))) pressed_ = b;

    if (in.pressed(KEY_SELECT) || tapped(in, btnRect(kMenu))) { openMenu(app); return; }

    // Solved: A or a tap on the panel's button starts the next one.
    if (solved_) {
        if (in.pressed(KEY_A) || in.tappedIn(kGX + 38, kGY + 128, kGridPx - 76, 34)) {
            sound::play(Sfx::Open);
            std::vector<std::string> opts = {"Easy", "Medium", "Hard"};
            app.push(std::make_unique<ActionSheetScene>("New puzzle", opts, nextDifficulty_,
                                                        [this](App& a, int c) { if (c >= 0) newGame(a, c); }));
        }
        return;
    }

    // The number picker.
    if (picker_) {
        if (in.pressed(KEY_B)) { picker_ = false; sound::play(Sfx::Close); return; }
        if (in.repeated(KEY_DLEFT | KEY_CPAD_LEFT) && pick_ % 3 > 0) pick_--;
        if (in.repeated(KEY_DRIGHT | KEY_CPAD_RIGHT) && pick_ % 3 < 2) pick_++;
        if (in.repeated(KEY_DUP | KEY_CPAD_UP) && pick_ >= 3) pick_ -= 3;
        if (in.repeated(KEY_DDOWN | KEY_CPAD_DOWN) && pick_ < 6) pick_ += 3;
        if (in.pressed(KEY_Y)) togglePencil();
        const Rect pr = pickerRect(sel_);
        int chosen = in.pressed(KEY_A) ? pick_ : -1;
        if (in.touchDown && !in.touchIn(pr.x, pr.y, pr.w, pr.h)) {
            picker_ = false;   // touching anywhere else closes it (and does what it does)
        } else if (in.tap && in.touchIn(pr.x, pr.y, pr.w, pr.h)) {
            const int c = (int)((in.x - pr.x - kPickPad) / kPickKey), r = (int)((in.y - pr.y - kPickPad) / kPickKey);
            if (c >= 0 && c < 3 && r >= 0 && r < 3) chosen = r * 3 + c;
        }
        if (chosen >= 0) {
            picker_ = false;
            input(chosen + 1);
            return;
        }
        if (picker_) return;
    }

    // Moving the selection.
    int r = rowOf(sel_), c = colOf(sel_);
    if (in.repeated(KEY_DLEFT | KEY_CPAD_LEFT)) c = (c + 8) % 9;
    if (in.repeated(KEY_DRIGHT | KEY_CPAD_RIGHT)) c = (c + 1) % 9;
    if (in.repeated(KEY_DUP | KEY_CPAD_UP)) r = (r + 8) % 9;
    if (in.repeated(KEY_DDOWN | KEY_CPAD_DOWN)) r = (r + 1) % 9;
    if (r * 9 + c != sel_) { sel_ = r * 9 + c; dirty(); }

    if (!picker_ && in.pressed(KEY_A)) {
        if (game_.isGiven(sel_)) { sound::play(Sfx::Error); flash("That number is part of the puzzle", true); }
        else {
            picker_ = true;
            pick_ = game_.values[sel_] ? game_.values[sel_] - 1 : 4;
            sound::play(Sfx::Open);
        }
        return;
    }
    if (in.pressed(KEY_Y)) togglePencil();
    if (in.pressed(KEY_X)) erase();
    if (in.pressed(KEY_L)) undo();
    if (in.pressed(KEY_R)) hint();
    if (solved_) return;

    // The grid: select cells, or write on it.
    const bool inGrid = in.touchIn(kGX, kGY, kGridPx, kGridPx);
    auto cellAt = [&](int x, int y) {
        const int cc = std::clamp((int)((x - kGX) / kCell), 0, 8), rr = std::clamp((int)((y - kGY) / kCell), 0, 8);
        return rr * 9 + cc;
    };
    if (write_) {
        if (in.touchDown && inGrid) {
            inking_ = true;
            ink_.push_back(hw::Stroke{{(float)in.x, (float)in.y}});
        } else if (inking_ && in.touching) {
            hw::Stroke& s = ink_.back();
            const float dx = in.x - s.back().x, dy = in.y - s.back().y;
            if (dx * dx + dy * dy >= 2.0f) s.push_back({(float)in.x, (float)in.y});
        }
        if (inking_ && in.touchUp) {
            inking_ = false;
            if (!in.dragged) {   // a tap picks a cell
                ink_.pop_back();
                sel_ = cellAt(in.startX, in.startY);
                sound::play(Sfx::Tap);
                dirty();
            }
            inkIdle_ = 0;
        }
        if (!inking_ && !ink_.empty() && !debugFlag("/write")) {
            inkIdle_ += dt;
            if (inkIdle_ >= kInkIdle) readInk();
        }
    } else if (in.touchDown && inGrid) {
        const int at = cellAt(in.x, in.y);
        if (at != sel_) { sel_ = at; dirty(); }
    }

    // Pad buttons.
    for (int d = 0; d < 9; d++)
        if (tapped(in, btnRect(kDigit0 + d))) input(d + 1);
    if (tapped(in, btnRect(kPencil))) togglePencil();
    if (tapped(in, btnRect(kErase))) erase();
    if (tapped(in, btnRect(kUndo))) undo();
    if (tapped(in, btnRect(kHint))) hint();
    if (tapped(in, btnRect(kWrite))) toggleWrite();
}

// --- bottom screen ----------------------------------------------------------------

void SudokuScene::drawGrid(Gfx& g)
{
    const int sd = game_.values[sel_];
    const int sr = rowOf(sel_), sc = colOf(sel_), sb = boxOf(sel_);
    g.roundRect(kGX - 3, kGY - 3 + 2, kGridPx + 6, kGridPx + 6, 6, kShadow);
    g.roundRect(kGX - 3, kGY - 3, kGridPx + 6, kGridPx + 6, 6, g_dark ? hex(0x9AA8B8) : hex(0x3A4756));
    g.rect(kGX, kGY, kGridPx, kGridPx, ui(hex(0xFFFFFF)));
    const u32 house = fade(kAccentSudoku, g_dark ? 0.22f : 0.12f);
    const u32 same = fade(kAccentSudoku, g_dark ? 0.42f : 0.28f);
    const u32 selCol = fade(kAccentSudoku, g_dark ? 0.7f : 0.5f);
    for (int i = 0; i < 81; i++) {
        const float x = kGX + colOf(i) * kCell, y = kGY + rowOf(i) * kCell;
        u32 bg = 0;
        if (i == sel_) bg = selCol;
        else if (sd && game_.values[i] == sd && !solved_) bg = same;
        else if (!solved_ && (rowOf(i) == sr || colOf(i) == sc || boxOf(i) == sb)) bg = house;
        if (game_.isGiven(i)) g.rect(x, y, kCell, kCell, inkA(0x08));
        if (bg) g.rect(x, y, kCell, kCell, bg);
    }
    // Lines: thin between cells, thick between boxes.
    for (int k = 1; k < 9; k++) {
        if (k % 3 == 0) continue;
        g.rect(kGX + k * kCell - 0.5f, kGY, 1, kGridPx, inkA(0x30));
        g.rect(kGX, kGY + k * kCell - 0.5f, kGridPx, 1, inkA(0x30));
    }
    const u32 heavy = g_dark ? hex(0x9AA8B8) : hex(0x3A4756);
    for (int k = 3; k < 9; k += 3) {
        g.rect(kGX + k * kCell - 1, kGY, 2, kGridPx, heavy);
        g.rect(kGX, kGY + k * kCell - 1, kGridPx, 2, heavy);
    }
    // Digits and pencil marks.
    const float ds = 0.66f, dh = g.lineHeight(ds);
    const float ns = 0.32f, nh = g.lineHeight(ns), sub = kCell / 3.0f;
    for (int i = 0; i < 81; i++) {
        const float x = kGX + colOf(i) * kCell, y = kGY + rowOf(i) * kCell;
        const int v = game_.values[i];
        if (v) {
            const bool bad = (showConflicts_ && game_.conflict(i) && !game_.isGiven(i)) || (showMistakes_ && game_.wrong(i));
            const u32 col = bad ? kDanger : game_.isGiven(i) ? kInk : entryInk();
            g.text(kDigits[v], x + kCell * 0.5f, y + (kCell - dh) * 0.5f + 0.5f, ds, col, Align::Center);
        } else if (game_.notes[i]) {
            for (int d = 1; d <= 9; d++) {
                if (!(game_.notes[i] & (1 << d))) continue;
                const float nx = x + ((d - 1) % 3 + 0.5f) * sub, ny = y + ((d - 1) / 3 + 0.5f) * sub;
                g.text(kDigits[d], nx, ny - nh * 0.5f, ns, sd == d ? entryInk() : kInkSoft, Align::Center);
            }
        }
    }
    // The selected cell's outline (in pencil mode, dashed corners).
    const float x = kGX + sc * kCell, y = kGY + sr * kCell;
    if (!solved_) {
        const u32 edge = pencil_ ? hex(0xF0A020) : kAccentSudoku;
        g.rect(x, y, kCell, 2, edge); g.rect(x, y + kCell - 2, kCell, 2, edge);
        g.rect(x, y, 2, kCell, edge); g.rect(x + kCell - 2, y, 2, kCell, edge);
    }
}

void SudokuScene::drawPad(Gfx& g)
{
    back_.draw(g);
    {
        const Rect m = btnRect(kMenu);
        drawChip(g, m.x, m.y, m.w, m.h, "Menu", false, pressed_ == kMenu, kAccentSudoku);
    }
    for (int d = 0; d < 9; d++) {
        const Rect r = btnRect(d);
        const bool done = game_.count(d + 1) >= 9;
        const bool down = pressed_ == d;
        const u32 face = down ? ui(hex(0xD5DEEA)) : ui(hex(0xFFFFFF, 0xF0));
        g.roundRect(r.x, r.y + 1.5f, r.w, r.h, 7, kShadow);
        g.roundRect(r.x, r.y + (down ? 1 : 0), r.w, r.h, 7, face);
        if (pencil_) {   // small, like a pencil mark
            const float s = 0.42f;
            g.text(kDigits[d + 1], r.x + 4 + ((d % 3) * 7.0f), r.y + 2 + (d / 3) * 6.0f, s,
                   done ? inkA(0x50) : hex(0xC07800), Align::Left);
        } else {
            const float s = 0.66f;
            g.text(kDigits[d + 1], r.x + r.w * 0.5f, r.y + (r.h - g.lineHeight(s)) * 0.5f + (down ? 1 : 0), s,
                   done ? inkA(0x50) : entryInk(), Align::Center);
        }
    }
    const u32 pencilColor = hex(0xE08A10);
    struct { int b; const char* label; bool active; u32 accent; } tools[] = {
        {kPencil, "Pencil", pencil_, pencilColor},
        {kErase, "Erase", false, kAccentSudoku},
        {kUndo, "Undo", false, kAccentSudoku},
        {kHint, "Hint", false, kAccentSudoku},
        {kWrite, write_ ? "Writing" : "Write", write_, kAccentSudoku},
    };
    for (auto& t : tools) {
        const Rect r = btnRect(t.b);
        drawChip(g, r.x, r.y, r.w, r.h, t.label, t.active, pressed_ == t.b, t.accent);
    }
}

void SudokuScene::drawPicker(Gfx& g)
{
    const Rect r = pickerRect(sel_);
    g.rect(kGX, kGY, kGridPx, kGridPx, hex(0x000000, 0x30));
    drawPanel(g, r.x, r.y, r.w, r.h, 10);
    g.roundRect(r.x, r.y, r.w, r.h, 10, ui(hex(0xFFFFFF, 0xC0)));
    for (int k = 0; k < 9; k++) {
        const float x = r.x + kPickPad + (k % 3) * kPickKey, y = r.y + kPickPad + (k / 3) * kPickKey;
        const bool on = k == pick_;
        if (on) g.roundRect(x + 1, y + 1, kPickKey - 2, kPickKey - 2, 8, pencil_ ? hex(0xE08A10) : kAccentSudoku);
        const float s = pencil_ ? 0.55f : 0.72f;
        g.text(kDigits[k + 1], x + kPickKey * 0.5f, y + (kPickKey - g.lineHeight(s)) * 0.5f, s, on ? kWhite : kInk, Align::Center);
    }
}

void SudokuScene::drawSolved(Gfx& g)
{
    g.rect(kGX, kGY, kGridPx, kGridPx, hex(0x000000, 0x28));
    const float x = kGX + 18, y = kGY + 54, w = kGridPx - 36, h = 116;
    drawPanel(g, x, y, w, h, 12);
    g.roundRect(x, y, w, h, 12, ui(hex(0xFFFFFF, 0xD0)));
    g.text("Solved!", x + w * 0.5f, y + 8, 0.8f, kGood, Align::Center);
    char t[48], line[64];
    fmtTime(t, sizeof t, game_.seconds);
    snprintf(line, sizeof line, "%s in %s", difficultyName(game_.difficulty), t);
    g.text(line, x + w * 0.5f, y + 40, 0.5f, kInk, Align::Center);
    const char* sub = newBest_ ? "A new best time!" : game_.hints ? "Hints used: not a best time" : "";
    g.text(sub, x + w * 0.5f, y + 58, 0.42f, newBest_ ? kGood : kInkSoft, Align::Center);
    drawButton(g, kGX + 38, kGY + 128, kGridPx - 76, 34, "\uE000 New puzzle", false, kAccentSudoku);
}

void SudokuScene::drawBottom(Gfx& g)
{
    if (!haveGame_) return;
    drawGrid(g);
    drawPad(g);
    if (write_ && !solved_) {
        g.roundRect(kGX - 3, kGY - 3, kGridPx + 6, 3, 1, kAccentSudoku);   // "writing" edge
        for (const hw::Stroke& s : ink_) {
            if (s.size() == 1) g.circle(s[0].x, s[0].y, 2, kInk);
            for (size_t k = 1; k < s.size(); k++) {
                g.line(s[k - 1].x, s[k - 1].y, s[k].x, s[k].y, 3.5f, fade(kInk, 0.85f));
                g.circle(s[k].x, s[k].y, 1.75f, fade(kInk, 0.85f));
            }
        }
    }
    if (picker_) drawPicker(g);
    if (solved_) drawSolved(g);
}

// --- top screen ---------------------------------------------------------------------

void SudokuScene::drawTop(Gfx& g)
{
    if (!haveGame_) return;
    char buf[64];
    const int d = game_.difficulty;

    // Left: the game.
    g.setDepth(depth::kPanel);
    drawPanel(g, 12, 28, 184, 150);
    drawPanel(g, 204, 28, 184, 150);
    g.setDepth(depth::kContent);
    snprintf(buf, sizeof buf, "%s puzzle", difficultyName(d));
    g.text(buf, 104, 34, 0.48f, kInkSoft, Align::Center);
    fmtTime(buf, sizeof buf, game_.seconds);
    g.setDepth(depth::kHero);
    g.text(buf, 104, 50, 1.25f, solved_ ? kGood : kInk, Align::Center);
    g.setDepth(depth::kContent);
    struct Row { const char* label; char value[24]; u32 color; } rows[4];
    int n = 0;
    if (showMistakes_) {
        rows[n] = {"Mistakes", "", game_.mistakes ? kDanger : kInk};
        snprintf(rows[n].value, sizeof rows[n].value, "%d", game_.mistakes);
        n++;
    }
    rows[n] = {"Hints", "", kInk};
    snprintf(rows[n].value, sizeof rows[n].value, "%d", game_.hints);
    n++;
    rows[n] = {"Filled", "", kInk};
    snprintf(rows[n].value, sizeof rows[n].value, "%d / 81", game_.filled());
    n++;
    rows[n] = {"Best", "", kInk};
    if (best_[d] > 0) fmtTime(rows[n].value, sizeof rows[n].value, best_[d]);
    else snprintf(rows[n].value, sizeof rows[n].value, "\u2014");
    n++;
    for (int k = 0; k < n; k++) {
        const float y = 88 + k * 18.0f;
        g.text(rows[k].label, 26, y, 0.46f, kInkSoft);
        g.text(rows[k].value, 182, y, 0.46f, rows[k].color, Align::Right);
    }
    static const char* const kLower[kDifficulties] = {"easy", "medium", "hard"};
    if (won_[d] == 1) snprintf(buf, sizeof buf, "1 %s puzzle solved", kLower[d]);
    else snprintf(buf, sizeof buf, "%d %s puzzles solved", won_[d], kLower[d]);
    g.text(buf, 104, 160, 0.38f, kInkSoft, Align::Center);

    // Right: the selected cell.
    const float cx = 296;
    if (solved_) {
        g.text("Solved!", cx, 44, 1.1f, kGood, Align::Center);
        g.text(newBest_ ? "A new best time" : "Well done", cx, 88, 0.5f, kInk, Align::Center);
        g.text("\uE000 New puzzle", cx, 130, 0.5f, kInkSoft, Align::Center);
    } else {
        snprintf(buf, sizeof buf, "Row %d, column %d", rowOf(sel_) + 1, colOf(sel_) + 1);
        g.text(buf, cx, 34, 0.46f, kInkSoft, Align::Center);
        const int v = game_.values[sel_];
        if (v) {
            const bool wrong = showMistakes_ && game_.wrong(sel_);
            const bool clash = showConflicts_ && game_.conflict(sel_) && !game_.isGiven(sel_);
            g.setDepth(depth::kHero);
            g.text(kDigits[v], cx, 56, 1.6f, wrong || clash ? kDanger : game_.isGiven(sel_) ? kInk : entryInk(), Align::Center);
            g.setDepth(depth::kContent);
            const char* what = game_.isGiven(sel_) ? "Part of the puzzle" : wrong ? "Not right here" : clash ? "Already in its row, column or box" : "Your number";
            g.textFit(what, cx, 140, 172, 0.44f, wrong || clash ? kDanger : kInkSoft, Align::Center);
        } else {
            // Its pencil marks, big: marked digits in colour, the rest faint.
            const float k = 30, x0 = cx - k * 1.5f, y0 = 54;
            for (int dd = 1; dd <= 9; dd++) {
                const bool on = game_.notes[sel_] & (1 << dd);
                const float x = x0 + ((dd - 1) % 3 + 0.5f) * k, y = y0 + ((dd - 1) / 3) * k;
                g.text(kDigits[dd], x, y, 0.62f, on ? hex(0xD07A00) : inkA(0x20), Align::Center);
            }
            g.text(game_.notes[sel_] ? "Pencil marks" : "Empty", cx, 148, 0.44f, kInkSoft, Align::Center);
        }
    }

    // How many of each digit are left to place.
    for (int k = 0; k < 9; k++) {
        const float w = 38, x = 200 - 9 * 41 * 0.5f + k * 41, y = 186;
        const int left = 9 - game_.count(k + 1);
        const bool done = left <= 0;
        g.setDepth(depth::kPanel);
        g.roundRect(x, y, w, 30, 8, done ? fade(kGood, 0.25f) : ui(hex(0xFFFFFF, 0xC8)));
        g.setDepth(depth::kContent);
        g.text(kDigits[k + 1], x + w * 0.5f, y + 1, 0.56f, done ? kGood : kInk, Align::Center);
        // One dot per copy still to place.
        for (int j = 0; j < left; j++) g.circle(x + w * 0.5f + (j - (left - 1) * 0.5f) * 3.8f, y + 25, 1.3f, inkA(0x90));
    }

    if (msg_) g.text(msg_, 200, 221, 0.44f, msgError_ ? kDanger : kInk, Align::Center);
    else if (readFlash_ > 0 && read_) {
        snprintf(buf, sizeof buf, "Read: %d", read_);
        g.text(buf, 200, 221, 0.44f, kInk, Align::Center);
    } else if (write_ && !solved_)
        drawHints(g, "Write a number on the grid   \uE003 Pencil   \uE004 Undo   SELECT Menu");
    else
        drawHints(g, "\uE006 Move  \uE000 Number  \uE003 Pencil  \uE002 Erase  \uE004 Undo  \uE005 Hint  SELECT Menu");
}
