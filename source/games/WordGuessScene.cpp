#include "games/WordGuessScene.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "hw/HandwritingStore.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;
using namespace wordguess;

namespace {

const u32 kAccentWord = hex(0x2E9E6B);
const char* const kSaveName = "games/wordguess.json";

// Tile colours. The marks drawn on the tiles (a bar for the right place, a
// corner notch for elsewhere) tell them apart without colour; high contrast
// swaps to orange / blue, which stay distinct for every kind of colour
// blindness.
struct Palette { u32 correct, present, absent; };
Palette palette(bool highContrast)
{
    const u32 absent = g_dark ? hex(0x525E6B) : hex(0x8793A0);
    if (highContrast) return {hex(0xE46A1E), hex(0x2A78D0), absent};
    return {g_dark ? hex(0x2A8A5E) : hex(0x2E9E6B), g_dark ? hex(0xB98516) : hex(0xC98A12), absent};
}

// ---- top screen: the board
constexpr float kTile = 30, kTileGap = 4;
constexpr float kBoardW = kLen * kTile + (kLen - 1) * kTileGap;     // 166
constexpr float kBoardX = (400 - kBoardW) / 2, kBoardY = 30;
constexpr float kLetterScale = 0.8f;
constexpr float kRevealStep = 0.12f, kRevealFlip = 0.28f;
constexpr float kRevealTime = kRevealStep * (kLen - 1) + kRevealFlip;

// ---- bottom screen
constexpr float kSegX = 42, kSegY = 6, kSegW = 128, kSegH = 26;
constexpr float kWriteX = 174, kWriteW = 50;
constexpr float kStatsX = 228, kStatsW = 50;
constexpr float kMoreX = 282, kMoreW = 32;
constexpr float kChipY = 6, kChipH = 26;
constexpr float kPanelX = 6, kPanelY = 38, kPanelW = 308, kPanelH = 76;
constexpr float kNewX = 206, kNewY = 82, kNewW = 100, kNewH = 26;   // "New word" (Practice, game over)

// Keyboard: ids 0-9 top row, 10-18 middle, 19 Enter, 20-26 bottom letters, 27 Del.
constexpr int kKeys = 28, kEnterKey = 19, kDelKey = 27;
constexpr float kKeyW = 29, kKeyGap = 3, kKeyH = 36, kKeyTop = 118, kRowStep = 40, kWideW = 44;
const char kLayout[] = "qwertyuiopasdfghjkl zxcvbnm ";   // index = key id; ' ' for Enter / Del

struct Rect { float x, y, w, h; };
Rect keyRect(int k)
{
    if (k < 10) return {(320 - (10 * kKeyW + 9 * kKeyGap)) / 2 + k * (kKeyW + kKeyGap), kKeyTop, kKeyW, kKeyH};
    if (k < 19) return {(320 - (9 * kKeyW + 8 * kKeyGap)) / 2 + (k - 10) * (kKeyW + kKeyGap), kKeyTop + kRowStep, kKeyW, kKeyH};
    const float x0 = (320 - (2 * kWideW + 7 * kKeyW + 8 * kKeyGap)) / 2, y = kKeyTop + 2 * kRowStep;
    if (k == kEnterKey) return {x0, y, kWideW, kKeyH};
    if (k == kDelKey) return {x0 + kWideW + kKeyGap + 7 * (kKeyW + kKeyGap), y, kWideW, kKeyH};
    return {x0 + kWideW + kKeyGap + (k - 20) * (kKeyW + kKeyGap), y, kKeyW, kKeyH};
}
int keyRow(int k) { return k < 10 ? 0 : k < 19 ? 1 : 2; }

// ---- handwriting pad (in place of the keyboard)
constexpr float kPadX = 4, kPadY = 118, kPadW = 250, kPadH = 118;
constexpr float kPadBase = 204, kPadXHeight = 30;   // guide lines; pixels per line unit
constexpr float kSideX = 258, kSideW = 58, kSideH = 36;   // Del / Enter / Keys
constexpr float kReadDelay = 0.75f;                 // pause (s) before the ink is read
enum { kBtnWrite = 100, kBtnStats, kBtnMore, kBtnNew, kBtnPadDel, kBtnPadEnter, kBtnPadKeys };

void drawMark(Gfx& g, float x, float y, float w, float h, Mark m, u32 color)
{
    if (m == Correct) {
        const float bw = std::round(w * 0.42f);
        g.roundRect(x + (w - bw) * 0.5f, y + h - 6, bw, 3, 1.5f, color);
    } else if (m == Present) {
        const float s = std::round(std::min(w, h) * 0.3f);
        g.tri(x + w - 3 - s, y + 3, x + w - 3, y + 3, x + w - 3, y + 3 + s, color);
    }
}

void countdown(char* out, size_t n)
{
    const LocalTime t = rtc::now();
    const int left = 24 * 3600 - (t.hour * 3600 + t.minute * 60 + t.second);
    snprintf(out, n, "%d:%02d:%02d", left / 3600, left / 60 % 60, left % 60);
}

u32 randomSeed() { return (u32)svcGetSystemTick() ^ (u32)rtc::nowMs(); }
} // namespace

// ================================================================ life cycle

WordGuessScene::WordGuessScene()
{
    load();
    seedDebug();
    refreshDay(true);
    if (!game().active()) newPractice();
    game().letterMarks(keyMarks_);
    aptHook(&hook_, aptHookCb, this);
}

WordGuessScene::~WordGuessScene()
{
    aptUnhook(&hook_);
    save();
}

void WordGuessScene::aptHookCb(APT_HookType hook, void* self)
{
    // HOME, sleep and closing: the row being typed is kept too. Runs on the
    // main thread before App's own hook flushes the writes to the card.
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONEXIT)
        ((WordGuessScene*)self)->save();
}

void WordGuessScene::onResume(App&)
{
    refreshDay();
}

void WordGuessScene::load()
{
    std::string text;
    if (storage::readText(storage::path(kSaveName), text)) fromJson(text, save_);
    if (text.find("\"hub\"") == std::string::npos) dirty_ = true;   // an older save: add the Games list's summary
}

void WordGuessScene::save()
{
    if (!dirty_ || noSave_) return;
    storage::makeDir(storage::path("games"));
    if (storage::writeTextAtomic(storage::path(kSaveName), toJson(save_, hubJson(save_, today_, date::addDays(today_, 1))))) dirty_ = false;
}

void WordGuessScene::refreshDay(bool opening)
{
    today_ = date::today();
    Game& d = save_.daily;
    // A new day brings a new word. A game still being played at midnight can
    // be finished first; an unfinished one from an earlier day found when
    // opening is dropped (the streak then ends).
    if (d.date != today_ && (opening || !d.active() || d.over())) {
        d.start(dailyWord(today_), today_);
        dirty_ = true;
        if (save_.mode == 0) {
            game().letterMarks(keyMarks_);
            revealRow_ = -1;
            showStats_ = false;
        }
    }
}

void WordGuessScene::newPractice()
{
    save_.practice.start(practiceWord(randomSeed(), save_.practice.answer));
    dirty_ = true;
    if (save_.mode == 1) {
        game().letterMarks(keyMarks_);
        revealRow_ = -1;
        showStats_ = false;
        justWon_ = 0;
    }
}

void WordGuessScene::setMode(int mode)
{
    if (mode == save_.mode) return;
    save_.mode = mode;
    dirty_ = true;
    if (mode == 0) refreshDay();
    if (!game().active()) newPractice();
    game().letterMarks(keyMarks_);
    revealRow_ = -1;
    statsIn_ = -1;
    shakeT_ = 0;
    justWon_ = 0;
    message_.clear();
    showStats_ = false;
    sound::play(Sfx::Toggle);
    save();
}

// Screenshots (debug builds): "/demo" three guesses in, "/stats" a won game
// and statistics, "/write" the handwriting pad with ink, plus "/contrast" for
// the high-contrast colours. Nothing is saved.
void WordGuessScene::seedDebug()
{
    const bool stats = debugFlag("/stats"), write = debugFlag("/write");
    if (!debugDemo() && !stats && !write) return;
    noSave_ = true;
    save_ = Save();
    save_.highContrast = debugFlag("/contrast");
    today_ = date::today();
    Game& d = save_.daily;
    d.start(dailyWord(today_), today_);
    // Three guesses that each found something (so every kind of mark shows).
    for (int i = 0, n = 0; i < answerCount() && n < 3; i++) {
        const std::string w = answerAt(i);
        Mark m[kLen];
        score(w.c_str(), d.answer.c_str(), m);
        int found = 0;
        for (Mark x : m) found += x == Correct || x == Present;
        if (w == d.answer || found < 1 + (n == 2) || found > 2) continue;
        for (char c : w) d.type(c);
        d.submit();
        n++;
    }
    if (stats) {
        for (char c : d.answer) d.type(c);
        d.submit();
        Stats& s = save_.dailyStats;
        const int dist[kRows] = {0, 2, 6, 9, 4, 1};
        for (int i = 0; i < kRows; i++) s.dist[i] = dist[i];
        s.played = 24; s.wins = 22; s.streak = 6; s.best = 9;
        s.lastDate = today_;
        showStats_ = true;
        justWon_ = (int)d.guesses.size();
    } else if (write) {
        save_.write = true;
        d.type(d.answer[0]);
        debugInk(d.answer.substr(1, 2).c_str());
    } else {
        d.type(d.answer[0] == 'p' ? 'm' : 'p');
        d.type('o');
        focus_ = 13;   // "f"
    }
}

// ================================================================ playing

void WordGuessScene::typeLetter(char c)
{
    if (game().type(c)) {
        dirty_ = true;
        sound::play(Sfx::Tap);
    }
}

void WordGuessScene::eraseLetter()
{
    if (game().erase()) {
        dirty_ = true;
        sound::play(Sfx::Tap);
    }
}

void WordGuessScene::enter(App& app)
{
    Game& g = game();
    if (g.over()) return;
    const Game::Submit r = g.submit();
    if (r == Game::TooShort || r == Game::NotWord) {
        shakeT_ = 0.4f;
        message_ = r == Game::TooShort ? "Five letters, please" : "Not in the word list";
        messageT_ = 1.8f;
        sound::play(Sfx::Error);
        return;
    }
    if (r != Game::Added) return;
    dirty_ = true;
    message_.clear();
    revealRow_ = (int)g.guesses.size() - 1;
    revealT_ = 0;
    if (g.over()) finished(app);
    else sound::play(Sfx::Tap);
    save();
}

void WordGuessScene::finished(App&)
{
    Game& g = game();
    stats().record(g.won(), (int)g.guesses.size(), save_.mode == 0 ? g.date : 0);
    justWon_ = g.won() ? (int)g.guesses.size() : 0;
    statsIn_ = kRevealTime + 0.9f;   // the stats come up once the row has turned over
    dirty_ = true;
}

void WordGuessScene::pressKey(App& app, int key)
{
    if (key == kEnterKey) enter(app);
    else if (key == kDelKey) eraseLetter();
    else if (key >= 0 && key < kKeys) typeLetter(kLayout[key]);
}

void WordGuessScene::openMenu(App& app)
{
    std::vector<std::string> opts = {"How to play", save_.highContrast ? "High-contrast colours: on" : "High-contrast colours: off"};
    const bool canGiveUp = save_.mode == 1 && !game().over();
    if (canGiveUp) opts.push_back("!Give up this word");
    app.push(std::make_unique<ActionSheetScene>("Word guess", opts, [this, canGiveUp](App& a, int choice) {
        if (choice == 0) {
            a.push(std::make_unique<DialogScene>(
                "How to play",
                "Find the hidden five-letter word in six tries. Each guess must be a word. Then every letter is "
                "marked: a bar under it means the right place, a corner notch means it is in the word somewhere "
                "else, grey means it is not in the word (or there are no more of it).",
                "OK", nullptr, [](App&, bool) {}));
        } else if (choice == 1) {
            save_.highContrast = !save_.highContrast;
            dirty_ = true;
            save();
            sound::play(Sfx::Toggle);
        } else if (choice == 2 && canGiveUp) {
            char msg[64];
            snprintf(msg, sizeof msg, "The word was %s", save_.practice.answer.c_str());
            for (char* c = msg + 13; *c; c++) *c = (char)toupper((unsigned char)*c);
            a.toast(msg);
            save_.practiceStats.record(false, kRows);
            newPractice();
            save();
        }
    }));
}

void WordGuessScene::update(App& app, const Input& in, float dt)
{
    time_ += dt;
    Game& g = game();

    // Animations and timers.
    if (revealRow_ >= 0) {
        revealT_ += dt;
        if (revealT_ >= kRevealTime) {
            revealRow_ = -1;
            g.letterMarks(keyMarks_);
            if (g.won()) sound::play(Sfx::Success);
        }
    }
    if (shakeT_ > 0) shakeT_ = std::max(0.0f, shakeT_ - dt);
    if (messageT_ > 0 && (messageT_ -= dt) <= 0) message_.clear();
    if (statsIn_ >= 0 && (statsIn_ -= dt) < 0) showStats_ = true;
    clockCheck_ += dt;
    if (clockCheck_ > 1.0f) {
        clockCheck_ = 0;
        if (date::today() != today_ && !noSave_) {
            const int before = save_.daily.date;
            refreshDay();
            if (save_.daily.date != before && save_.mode == 0) message_.clear();
        }
    }

    // Leaving.
    if (back_.update(in) || in.pressed(KEY_B)) {
        sound::play(Sfx::Close);
        save();
        app.pop();
        return;
    }

    // Top row: mode, Write, Stats, menu.
    const int seg = segmentedHit(in, kSegX, kSegY, kSegW, kSegH, 2);
    if (seg >= 0) setMode(seg);
    if (in.pressed(KEY_L)) setMode(0);
    if (in.pressed(KEY_R)) setMode(1);
    if (in.tappedIn(kWriteX, kChipY, kWriteW, kChipH)) {
        save_.write = !save_.write;
        ink_.clear();
        drawing_ = readNext_ = false;
        dirty_ = true;
        sound::play(Sfx::Toggle);
        if (save_.write) hwstore::preload();
    }
    if (in.tappedIn(kStatsX, kChipY, kStatsW, kChipH) || in.pressed(KEY_SELECT)) {
        showStats_ = !showStats_;
        statsIn_ = -1;
        sound::play(Sfx::Toggle);
    }
    if (in.tappedIn(kMoreX, kChipY, kMoreW, kChipH)) {
        openMenu(app);
        return;
    }

    held_ = -1;
    if (in.holdingIn(kWriteX, kChipY, kWriteW, kChipH)) held_ = kBtnWrite;
    if (in.holdingIn(kStatsX, kChipY, kStatsW, kChipH)) held_ = kBtnStats;
    if (in.holdingIn(kMoreX, kChipY, kMoreW, kChipH)) held_ = kBtnMore;

    // Practice: a new word once this one is done.
    if (save_.mode == 1 && g.over()) {
        if (in.holdingIn(kNewX, kNewY, kNewW, kNewH)) held_ = kBtnNew;
        if (in.tappedIn(kNewX, kNewY, kNewW, kNewH) || in.pressed(KEY_A | KEY_X | KEY_START)) {
            newPractice();
            sound::play(Sfx::Open);
            save();
            return;
        }
    }

    // Buttons that work with either input.
    if (in.pressed(KEY_X | KEY_START)) {
        if (save_.write && !ink_.empty()) readInk(app);   // ink not read yet goes in first
        enter(app);
    }
    if (in.repeated(KEY_Y)) {
        if (save_.write && !ink_.empty()) { ink_.pop_back(); drawing_ = false; idle_ = 0; sound::play(Sfx::Tap); }
        else eraseLetter();
    }

    if (save_.write) {
        // ---- handwriting pad
        if (readNext_) readInk(app);
        if (in.touchDown && in.startedIn(kPadX, kPadY, kPadW, kPadH) && !g.over()) {
            drawing_ = true;
            ink_.push_back({{(float)in.x, (float)in.y}});
        }
        if (drawing_ && in.touching && !ink_.empty()) {
            const float x = std::clamp((float)in.x, kPadX, kPadX + kPadW), y = std::clamp((float)in.y, kPadY, kPadY + kPadH);
            const hw::P& p = ink_.back().back();
            if (std::fabs(p.x - x) + std::fabs(p.y - y) >= 1.0f) ink_.back().push_back({x, y});
        }
        if (drawing_ && in.touchUp) {
            drawing_ = false;
            idle_ = 0;
            if (ink_.back().size() == 1) ink_.back().push_back({ink_.back()[0].x + 0.6f, ink_.back()[0].y + 0.6f});   // a dot
        }
        if (!drawing_ && !ink_.empty() && !readNext_) {
            idle_ += dt;
            if (debugFlag("/write")) idle_ = 0;   // screenshots: the ink stays unread
            if (idle_ >= kReadDelay) readNext_ = true;   // next frame, after "Reading" shows
        }
        const float y0 = kPadY, y1 = kPadY + kSideH + 4, y2 = kPadY + 2 * (kSideH + 4);
        if (in.holdingIn(kSideX, y0, kSideW, kSideH)) held_ = kBtnPadDel;
        if (in.holdingIn(kSideX, y1, kSideW, kSideH)) held_ = kBtnPadEnter;
        if (in.holdingIn(kSideX, y2, kSideW, kSideH)) held_ = kBtnPadKeys;
        if (in.tappedIn(kSideX, y0, kSideW, kSideH)) {
            if (!ink_.empty()) { ink_.pop_back(); idle_ = 0; sound::play(Sfx::Tap); }
            else eraseLetter();
        }
        if (in.tappedIn(kSideX, y1, kSideW, kSideH)) {
            if (!ink_.empty()) readInk(app);
            enter(app);
        }
        if (in.tappedIn(kSideX, y2, kSideW, kSideH)) {
            save_.write = false;
            ink_.clear();
            dirty_ = true;
            sound::play(Sfx::Toggle);
        }
        return;
    }

    // ---- keyboard
    for (int k = 0; k < kKeys; k++) {
        const Rect r = keyRect(k);
        if (in.holdingIn(r.x, r.y, r.w, r.h)) held_ = k;
        if (in.tappedIn(r.x, r.y, r.w, r.h)) {
            focus_ = -1;
            pressKey(app, k);
        }
    }
    const u32 dirs = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
    if (in.repeated(dirs)) {
        if (focus_ < 0) focus_ = 0;
        else if (in.repeated(KEY_LEFT | KEY_RIGHT)) {
            const int row = keyRow(focus_);
            const int first = row == 0 ? 0 : row == 1 ? 10 : 19, last = row == 0 ? 9 : row == 1 ? 18 : 27;
            focus_ += in.repeated(KEY_RIGHT) ? 1 : -1;
            if (focus_ > last) focus_ = first;
            if (focus_ < first) focus_ = last;
        } else {
            const int row = keyRow(focus_) + (in.repeated(KEY_DOWN) ? 1 : -1);
            const int to = (row + 3) % 3;
            const Rect cur = keyRect(focus_);
            const float cx = cur.x + cur.w * 0.5f;
            int best = focus_;
            float bestD = 1e9f;
            for (int k = 0; k < kKeys; k++) {
                if (keyRow(k) != to) continue;
                const Rect r = keyRect(k);
                const float d = std::fabs(r.x + r.w * 0.5f - cx);
                if (d < bestD) { bestD = d; best = k; }
            }
            focus_ = best;
        }
        sound::play(Sfx::Tap);
    }
    if (in.pressed(KEY_A)) {
        if (focus_ < 0) focus_ = 0;
        else pressKey(app, focus_);
    }
}

// ================================================================ handwriting

void WordGuessScene::readInk(App&)
{
    readNext_ = false;
    drawing_ = false;
    if (ink_.empty()) return;
    std::vector<hw::Stroke> strokes;
    for (const auto& s : ink_) {
        hw::Stroke st;
        for (const hw::P& p : s) st.push_back({(p.x - kPadX) / kPadXHeight, (p.y - kPadBase) / kPadXHeight});
        strokes.push_back(std::move(st));
    }
    ink_.clear();
    const hw::Result r = hwstore::recognizer().recognize(strokes, false);

    // Letters only: where the best reading of a character isn't a letter
    // ("0", "1"), its best letter candidate is used instead.
    auto letterOf = [](const std::string& ch) -> char {
        return ch.size() == 1 && isalpha((unsigned char)ch[0]) ? (char)tolower((unsigned char)ch[0]) : 0;
    };
    std::string letters;
    for (size_t i = 0; i < r.groups.size(); i++) {
        char c = i < r.chars.size() ? letterOf(r.chars[i]) : 0;
        for (size_t k = 0; !c && k < r.groups[i].cands.size(); k++) c = letterOf(r.groups[i].cands[k].ch);
        if (c) letters += c;
    }
    // A whole word written at once: a reading that is in the list wins.
    if (game().typing.empty() && (int)letters.size() == kLen && !isWord(letters)) {
        for (const std::string& alt : r.alternatives) {
            std::string w;
            for (char c : alt) if (isalpha((unsigned char)c)) w += (char)tolower((unsigned char)c);
            if (isWord(w)) { letters = w; break; }
        }
    }
    bool any = false;
    for (char c : letters) any |= game().type(c);
    if (any) {
        dirty_ = true;
        sound::play(Sfx::Tap);
    } else if (letters.empty()) {
        message_ = "Couldn't read that: try again";
        messageT_ = 1.6f;
    }
}

// Screenshots: "write" letters with the recognizer's built-in shapes (an
// emulator can't be given stylus input).
void WordGuessScene::debugInk(const char* text)
{
    const hw::Recognizer& rec = hwstore::recognizer();
    float x = 0.4f;
    for (const char* c = text; *c; c++) {
        for (const auto& shape : rec.builtinShapes()) {
            if (shape.ch != std::string(1, *c)) continue;
            float x0 = 1e9f, x1 = -1e9f;
            for (const auto& st : shape.strokes) for (const hw::P& p : st) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
            for (const auto& st : shape.strokes) {
                std::vector<hw::P> s;
                for (const hw::P& p : st)
                    s.push_back({kPadX + (x + (p.x - x0) * 1.2f - 0.1f * p.y) * kPadXHeight, kPadBase + p.y * 1.2f * kPadXHeight});
                ink_.push_back(std::move(s));
            }
            x += (x1 - x0) * 1.2f + 0.35f;
            break;
        }
    }
}

// ================================================================ drawing: top

void WordGuessScene::drawTile(Gfx& g, float x, float y, float w, float h, char letter, Mark m, int state)
{
    // state: 0 empty, 1 typed, 2 marked
    const float r = 5;
    if (h < 1) return;
    if (state == 2) {
        const Palette p = palette(save_.highContrast);
        const u32 c = m == Correct ? p.correct : m == Present ? p.present : p.absent;
        g.roundRect(x, y + 1.5f, w, h, r, kShadow);
        g.roundRectV(x, y, w, h, r, lerp(c, kWhite, 0.12f), c);
        if (h > w * 0.6f) drawMark(g, x, y, w, h, m, withAlpha(kWhite, 0xE8));
    } else {
        g.roundRect(x, y, w, h, r, state == 1 ? inkA(0x9A) : inkA(0x30));
        g.roundRect(x + 1.5f, y + 1.5f, w - 3, h - 3, r - 1, ui(state == 1 ? hex(0xFFFFFF) : hex(0xF6F9FC)));
    }
    if (letter && h > w * 0.6f) {
        const char s[2] = {(char)toupper((unsigned char)letter), 0};
        g.text(s, x + w * 0.5f, y + (h - g.lineHeight(kLetterScale)) * 0.5f, kLetterScale, state == 2 ? kWhite : kInk,
               Align::Center);
    }
}

void WordGuessScene::drawBoard(Gfx& g)
{
    const Game& gm = game();
    g.setDepth(depth::kPanel);
    drawPanel(g, kBoardX - 9, kBoardY - 7, kBoardW + 18, kRows * kTile + (kRows - 1) * kTileGap + 14);
    g.setDepth(depth::kContent);
    const int done = (int)gm.guesses.size();
    for (int row = 0; row < kRows; row++) {
        const float y = kBoardY + row * (kTile + kTileGap);
        Mark m[kLen];
        gm.marks(row, m);
        float dx = 0;
        if (row == done && shakeT_ > 0) dx = std::sin(shakeT_ * 50) * 6 * (shakeT_ / 0.4f);
        for (int i = 0; i < kLen; i++) {
            const float x = kBoardX + i * (kTile + kTileGap) + dx;
            if (row < done) {
                const char c = gm.guesses[row][i];
                if (row == revealRow_) {
                    // Turning over: the plain tile shrinks to a line, the marked one grows back.
                    const float p = std::clamp((revealT_ - i * kRevealStep) / kRevealFlip, 0.0f, 1.0f);
                    const float s = p < 0.5f ? 1 - p * 2 : p * 2 - 1;
                    const float h = kTile * s;
                    drawTile(g, x, y + (kTile - h) * 0.5f, kTile, h, c, m[i], p < 0.5f ? 1 : 2);
                } else {
                    // The winning row hops once it has turned over.
                    float hop = 0;
                    if (gm.won() && row == done - 1 && revealRow_ < 0 && statsIn_ >= 0) {
                        const float t = (kRevealTime + 0.9f - statsIn_) * 4 - i * 0.35f;
                        if (t > 0 && t < 1) hop = std::sin(t * 3.14159f) * 7;
                    }
                    drawTile(g, x, y - hop, kTile, kTile, c, m[i], 2);
                }
            } else if (row == done && !gm.over()) {
                const char c = i < (int)gm.typing.size() ? gm.typing[i] : 0;
                drawTile(g, x, y, kTile, kTile, c, Unknown, c ? 1 : 0);
            } else {
                drawTile(g, x, y, kTile, kTile, 0, Unknown, 0);
            }
        }
    }
}

void WordGuessScene::drawSide(Gfx& g)
{
    const Game& gm = game();
    char buf[48];
    // Left: which game, and what's next.
    const float lx = 14, lw = kBoardX - 9 - 6 - lx;
    g.setDepth(depth::kContent);
    if (save_.mode == 0) {
        g.text("Daily", lx, 30, 0.62f, kInk);
        const date::Ymd d = date::unpack(gm.date ? gm.date : today_);
        g.textFit(date::monthDay(d.m, d.d).c_str(), lx, 52, lw, 0.45f, kInkSoft);
    } else {
        g.text("Practice", lx, 30, 0.62f, kInk);
        snprintf(buf, sizeof buf, "%d played", save_.practiceStats.played);
        g.textFit(buf, lx, 52, lw, 0.45f, kInkSoft);
    }
    if (gm.over()) {
        const Palette p = palette(save_.highContrast);
        if (gm.won()) {
            g.text(gm.guesses.size() == 1 ? "First try!" : "Solved!", lx, 84, 0.55f, p.correct);
            snprintf(buf, sizeof buf, "in %d of %d", (int)gm.guesses.size(), kRows);
            g.text(buf, lx, 104, 0.45f, kInkSoft);
        } else {
            g.text("The word:", lx, 84, 0.45f, kInkSoft);
            std::string up = gm.answer;
            for (char& c : up) c = (char)toupper((unsigned char)c);
            g.text(up.c_str(), lx, 102, 0.62f, kInk);
        }
        if (save_.mode == 0) {
            g.text("Next word in", lx, 182, 0.42f, kInkSoft);
            countdown(buf, sizeof buf);
            g.text(buf, lx, 198, 0.62f, kInk);
        }
    } else {
        const int left = kRows - (int)gm.guesses.size();
        snprintf(buf, sizeof buf, "%d", left);
        g.text(buf, lx, 80, 1.3f, kInk);
        g.text(left == 1 ? "try left" : "tries left", lx, 122, 0.45f, kInkSoft);
        const int streak = stats().currentStreak(save_.mode == 0 ? today_ : 0);
        if (streak > 0) {
            snprintf(buf, sizeof buf, "Streak: %d", streak);
            g.text(buf, lx, 198, 0.45f, kInkSoft);
        }
    }

    // Right: what the marks mean.
    const Palette p = palette(save_.highContrast);
    const float rx = kBoardX + kBoardW + 15, ts = 20;
    const struct { Mark m; u32 c; const char* a; const char* b; } legend[] = {
        {Correct, p.correct, "Right", "place"},
        {Present, p.present, "In the word,", "elsewhere"},
        {Absent, p.absent, "Not in", "the word"},
    };
    for (int i = 0; i < 3; i++) {
        const float y = 40 + i * 52;
        g.roundRectV(rx, y, ts, ts, 4, lerp(legend[i].c, kWhite, 0.12f), legend[i].c);
        drawMark(g, rx, y, ts, ts, legend[i].m, kWhite);
        g.textFit(legend[i].a, rx + ts + 5, y - 3, 386 - rx - ts - 5, 0.4f, kInk);
        g.textFit(legend[i].b, rx + ts + 5, y + 12, 386 - rx - ts - 5, 0.4f, kInkSoft);
    }
    g.text("SELECT: stats", 386, 214, 0.38f, fade(kInkSoft, 0.85f), Align::Right);
}

void WordGuessScene::drawStats(Gfx& g)
{
    const Stats& s = stats();
    const Palette p = palette(save_.highContrast);
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 26, 372, 208);
    g.setDepth(depth::kContent);
    g.text(save_.mode == 0 ? "Daily word statistics" : "Practice statistics", 28, 32, 0.55f, kInk);
    char buf[32];
    if (save_.mode == 0) {
        countdown(buf, sizeof buf);
        const float w = g.text(buf, 372, 34, 0.5f, kInk, Align::Right);
        g.text("Next word in", 372 - w - 6, 36, 0.42f, kInkSoft, Align::Right);
    }

    const int values[4] = {s.played, s.winPercent(), s.currentStreak(save_.mode == 0 ? today_ : 0), s.best};
    const char* const labels[4] = {"Played", "Win %", "Streak", "Best streak"};
    for (int i = 0; i < 4; i++) {
        const float cx = 14 + 46.5f * (2 * i + 1);
        snprintf(buf, sizeof buf, "%d", values[i]);
        g.setDepth(depth::kHero);
        g.text(buf, cx, 54, 1.25f, kInk, Align::Center);
        g.setDepth(depth::kContent);
        g.text(labels[i], cx, 94, 0.4f, kInkSoft, Align::Center);
    }

    // Guess distribution: wins by the number of guesses they took.
    g.rect(28, 116, 344, 1, inkA(0x20));
    g.text("Wins by number of guesses", 28, 120, 0.42f, kInkSoft);
    int most = 1;
    for (int i = 0; i < kRows; i++) most = std::max(most, s.dist[i]);
    const float barX = 46, barMax = 372 - 8 - barX;
    for (int i = 0; i < kRows; i++) {
        const float y = 140 + i * 15.5f;
        snprintf(buf, sizeof buf, "%d", i + 1);
        g.text(buf, 34, y - 2, 0.42f, kInk, Align::Center);
        const float w = std::max(22.0f, barMax * s.dist[i] / most);
        const bool hi = justWon_ == i + 1 && game().over();
        const u32 c = hi ? p.correct : (s.dist[i] ? lerp(p.absent, kInk, g_dark ? 0.15f : 0.0f) : inkA(0x22));
        g.roundRect(barX, y, w, 12, 3, c);
        snprintf(buf, sizeof buf, "%d", s.dist[i]);
        g.text(buf, barX + w - 5, y - 2, 0.38f, s.dist[i] || hi ? kWhite : kInkSoft, Align::Right);
    }
}

void WordGuessScene::drawTop(Gfx& g)
{
    if (showStats_) drawStats(g);
    else {
        drawBoard(g);
        drawSide(g);
    }
}

// ================================================================ drawing: bottom

void WordGuessScene::drawKeyboard(Gfx& g)
{
    const Palette p = palette(save_.highContrast);
    const bool off = game().over();
    for (int k = 0; k < kKeys; k++) {
        const Rect r = keyRect(k);
        const bool letter = k != kEnterKey && k != kDelKey;
        const Mark m = letter ? keyMarks_[kLayout[k] - 'a'] : Unknown;
        const bool pressed = held_ == k;
        if (focus_ == k) g.roundRect(r.x - 2, r.y - 2, r.w + 4, r.h + 4, 8, kAccentWord);
        u32 face, ink = kInk;
        if (m == Correct || m == Present) { face = m == Correct ? p.correct : p.present; ink = kWhite; }
        else if (m == Absent) { face = g_dark ? hex(0x222B35) : hex(0xB9C3CD); ink = g_dark ? hex(0x6F7E8C) : hex(0x7A8794); }
        else face = ui(hex(0xFFFFFF));
        if (!letter) face = ui(hex(0xE4EBF2));
        if (pressed) face = lerp(face, kInk, 0.18f);
        if (off) { face = fade(face, 0.55f); ink = fade(ink, 0.5f); }
        if (m != Absent) g.roundRect(r.x, r.y + 1.5f, r.w, r.h, 6, kShadow);
        g.roundRect(r.x, r.y, r.w, r.h, 6, face);
        if (letter) {
            const char s[2] = {(char)toupper((unsigned char)kLayout[k]), 0};
            g.text(s, r.x + r.w * 0.5f, r.y + (r.h - g.lineHeight(0.6f)) * 0.5f, 0.6f, ink, Align::Center);
            drawMark(g, r.x, r.y, r.w, r.h, m, fade(kWhite, 0.9f));
        } else {
            const char* lab = k == kEnterKey ? "Enter" : "Del";
            g.text(lab, r.x + r.w * 0.5f, r.y + (r.h - g.lineHeight(0.42f)) * 0.5f, 0.42f, ink, Align::Center);
        }
    }
}

void WordGuessScene::drawPad(Gfx& g)
{
    g.roundRect(kPadX, kPadY + 1.5f, kPadW, kPadH, 9, kShadow);
    g.roundRect(kPadX, kPadY, kPadW, kPadH, 9, ui(kWhite));
    g.clip(kPadX, kPadY, kPadW, kPadH);
    const u32 guide = lerp(kAccentWord, ui(kWhite), 0.55f);
    g.rect(kPadX + 8, kPadBase, kPadW - 16, 1.5f, guide);
    for (float x = kPadX + 8; x < kPadX + kPadW - 8; x += 10)
        g.rect(x, kPadBase - kPadXHeight, 5, 1, lerp(kAccentWord, ui(kWhite), 0.75f));
    if (ink_.empty())
        g.text(game().over() ? "" : "Write letters here", kPadX + kPadW * 0.5f, kPadY + 10, 0.45f, kInkSoft, Align::Center);
    for (const auto& s : ink_) {
        for (size_t i = 1; i < s.size(); i++) {
            g.line(s[i - 1].x, s[i - 1].y, s[i].x, s[i].y, 2.6f, kInk);
            g.circle(s[i].x, s[i].y, 1.3f, kInk);
        }
    }
    if (!drawing_ && !ink_.empty()) {
        const float f = readNext_ ? 1.0f : std::min(1.0f, idle_ / kReadDelay);
        g.rect(kPadX + 8, kPadY + kPadH - 5, (kPadW - 16) * f, 2, lerp(kAccentWord, ui(kWhite), 0.3f));
        if (readNext_) g.text("Reading...", kPadX + kPadW - 10, kPadY + 6, 0.42f, kInkSoft, Align::Right);
    }
    g.unclip();
    const char* labels[3] = {ink_.empty() ? "Del" : "Undo", "Enter", "Keys"};
    const int ids[3] = {kBtnPadDel, kBtnPadEnter, kBtnPadKeys};
    for (int i = 0; i < 3; i++)
        drawButton(g, kSideX, kPadY + i * (kSideH + 4), kSideW, kSideH, labels[i], held_ == ids[i],
                   i == 1 ? kAccentWord : kInkSoft);
}

void WordGuessScene::drawPanelInfo(Gfx& g)
{
    const Game& gm = game();
    const Palette p = palette(save_.highContrast);
    drawPanel(g, kPanelX, kPanelY, kPanelW, kPanelH);
    char buf[64];
    const float x = kPanelX + 12;
    if (gm.over()) {
        if (gm.won()) {
            snprintf(buf, sizeof buf, gm.guesses.size() == 1 ? "Solved on the first try!" : "Solved in %d tries!",
                     (int)gm.guesses.size());
            g.text(buf, x, kPanelY + 8, 0.6f, p.correct);
        } else {
            std::string up = gm.answer;
            for (char& c : up) c = (char)toupper((unsigned char)c);
            snprintf(buf, sizeof buf, "The word was %s", up.c_str());
            g.text(buf, x, kPanelY + 8, 0.6f, kInk);
        }
        if (save_.mode == 0) {
            char cd[24];
            countdown(cd, sizeof cd);
            snprintf(buf, sizeof buf, "Next daily word in %s", cd);
            g.text(buf, x, kPanelY + 36, 0.48f, kInkSoft);
            g.text("Practice has as many words as you like (R)", x, kPanelY + 54, 0.38f, kInkSoft);
        } else {
            g.text("Another one?", x, kPanelY + 50, 0.48f, kInkSoft);
            drawButton(g, kNewX, kNewY - 2, kNewW, kNewH, "New word", held_ == kBtnNew, kAccentWord);
        }
        return;
    }
    if (!message_.empty()) {
        g.text(message_.c_str(), x, kPanelY + 8, 0.6f, kDanger);
    } else {
        snprintf(buf, sizeof buf, "Guess %d of %d", (int)gm.guesses.size() + 1, kRows);
        g.text(buf, x, kPanelY + 8, 0.6f, kInk);
    }
    if (save_.write) {
        g.text("Write letters on the pad (one at a time or", x, kPanelY + 34, 0.4f, kInkSoft);
        g.text("the whole word). Y removes a stroke or letter.", x, kPanelY + 50, 0.4f, kInkSoft);
    } else {
        float hx = x;
        const float hy = kPanelY + 42, hs = 0.42f;
        hx += drawPrompt(g, hx, hy, "\uE003", "Delete", kInkSoft, hs) + 12;
        hx += drawPrompt(g, hx, hy, "\uE002", "Enter", kInkSoft, hs) + 12;
        hx += drawPrompt(g, hx, hy, "\uE004", "", kInkSoft, hs);
        drawPrompt(g, hx, hy, "\uE005", "Daily / Practice", kInkSoft, hs);
    }
}

void WordGuessScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const char* const tabs[2] = {"Daily", "Practice"};
    drawSegmented(g, kSegX, kSegY, kSegW, kSegH, tabs, 2, save_.mode, kAccentWord);
    drawChip(g, kWriteX, kChipY, kWriteW, kChipH, "Write", save_.write, held_ == kBtnWrite, kAccentWord);
    drawChip(g, kStatsX, kChipY, kStatsW, kChipH, "Stats", showStats_, held_ == kBtnStats, kAccentWord);
    drawChip(g, kMoreX, kChipY, kMoreW, kChipH, "\u2026", false, held_ == kBtnMore, kAccentWord);
    drawPanelInfo(g);
    if (save_.write) drawPad(g);
    else drawKeyboard(g);
}
