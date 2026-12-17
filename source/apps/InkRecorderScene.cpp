#include "apps/InkRecorderScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/App.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "hw/HandwritingStore.hpp"
#include "hw/Pad.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;
using namespace hwpad;

namespace {
const char* const kPrompts[] = {
    "the", "and", "you", "that", "was", "for", "are", "with", "his", "they",
    "this", "have", "from", "one", "had", "word", "but", "not", "what", "all",
    "were", "when", "your", "can", "said", "there", "use", "each", "which", "she",
    "how", "their", "will", "other", "about", "out", "many", "then", "them", "these",
    "some", "her", "would", "make", "like", "him", "into", "time", "has", "look",
    "two", "more", "write", "go", "see", "number", "way", "could", "people", "my",
    "than", "first", "water", "been", "call", "who", "its", "now", "find", "long",
    "down", "day", "did", "get", "come", "made", "may", "part", "hello", "world",
    "Monday", "Friday", "June", "Call mom", "buy milk", "meeting", "tomorrow", "lunch", "dentist", "birthday",
    "I", "OK", "The", "Hi", "Pick up kids", "pay rent", "gym", "email Sam", "quiz", "jazz",
    "box", "very", "quick", "zip", "eggs", "yes", "jump", "fix", "keys", "wavy",
    "12", "3:30", "2026", "45", "7pm", "$20", "10.5", "555", "98", "0",
    "don't", "it's", "wow!", "why?", "a, b", "e-mail", "end.", "Mr.", "100%", "#1",
};
constexpr size_t kPromptCount = sizeof(kPrompts) / sizeof(kPrompts[0]);
constexpr float kBtnY = 210, kBtnH = 26;
constexpr float kSkipX = 4, kSkipW = 96, kClearX = 104, kClearW = 96, kSaveX = 204, kSaveW = 112;
const char* const kFile = "hw-samples.txt";
} // namespace

InkRecorderScene::InkRecorderScene()
{
    // Continue where the last session stopped.
    std::string text;
    if (storage::readText(storage::path(kFile), text))
        for (char c : text) total_ += c == '\n';
    prompt_ = (size_t)total_ % kPromptCount;
    hwstore::preload();
}

void InkRecorderScene::save(App& app)
{
    // One line per sample: the word, a tab, then strokes separated by '|',
    // each a list of "x,y" pad pixels separated by spaces.
    std::string line = kPrompts[prompt_];
    line += '\t';
    char buf[24];
    for (size_t s = 0; s < ink_.size(); s++) {
        if (s) line += '|';
        for (size_t k = 0; k < ink_[s].size(); k++) {
            snprintf(buf, sizeof buf, "%s%d,%d", k ? " " : "", (int)std::lround(ink_[s][k].x), (int)std::lround(ink_[s][k].y));
            line += buf;
        }
    }
    line += '\n';
    std::string text;
    storage::readText(storage::path(kFile), text);
    text += line;
    if (!storage::writeTextAtomic(storage::path(kFile), text)) { app.toast("Couldn't save the sample"); return; }

    // Show what the recognizer made of it, for feedback.
    std::vector<hw::Stroke> strokes;
    for (const auto& s : ink_) {
        hw::Stroke st;
        for (const hw::P& p : s) st.push_back(toLine(p.x, p.y));
        strokes.push_back(st);
    }
    const char* want = kPrompts[prompt_];
    lastPrompt_ = want;
    lastRead_ = hwstore::recognizer().recognize(strokes, false).text;
    readOk_ += lastRead_ == want;
    saved_++;
    total_++;
    ink_.clear();
    prompt_ = (prompt_ + 1) % kPromptCount;
    sound::play(Sfx::Tap);
}

void InkRecorderScene::update(App& app, const Input& in, float)
{
    const bool backTap = back_.update(in);
    if (in.touchDown && in.startedIn(kPadX, kPadY, kPadW, kPadH)) {
        drawing_ = true;
        ink_.push_back({{(float)in.x, (float)in.y}});
    }
    if (drawing_ && in.touching && !ink_.empty()) {
        const float x = in.x, y = std::min(std::max((float)in.y, kPadY), kPadY + kPadH);
        const hw::P& p = ink_.back().back();
        if (std::fabs(p.x - x) + std::fabs(p.y - y) >= 1.0f) ink_.back().push_back({x, y});
    }
    if (drawing_ && in.touchUp) {
        drawing_ = false;
        if (ink_.back().size() == 1) ink_.back().push_back({ink_.back()[0].x + 0.6f, ink_.back()[0].y + 0.6f});
    }

    held_ = -1;
    if (in.holdingIn(kSkipX, kBtnY, kSkipW, kBtnH)) held_ = 0;
    if (in.holdingIn(kClearX, kBtnY, kClearW, kBtnH)) held_ = 1;
    if (in.holdingIn(kSaveX, kBtnY, kSaveW, kBtnH)) held_ = 2;

    if (in.pressed(KEY_A) || in.tappedIn(kSaveX, kBtnY, kSaveW, kBtnH)) {
        if (!ink_.empty()) save(app);
    } else if (in.pressed(KEY_Y) || in.tappedIn(kClearX, kBtnY, kClearW, kBtnH)) {
        if (!ink_.empty()) ink_.pop_back();   // undo the last stroke
    } else if (in.pressed(KEY_X) || in.tappedIn(kSkipX, kBtnY, kSkipW, kBtnH)) {
        ink_.clear();
        prompt_ = (prompt_ + 1) % kPromptCount;
    } else if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void InkRecorderScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 20, 30, 360, 196);
    g.setDepth(depth::kContent);
    g.text("Write this:", 200, 44, 0.5f, kInkSoft, Align::Center);
    g.text(kPrompts[prompt_], 200, 66, 1.1f, kInk, Align::Center);
    g.textWrapped("Write it the way you normally would, any size. Each sample is saved to "
                  "hw-samples.txt in the PocketOS folder on the SD card (not encrypted) "
                  "so the recognizer can be tuned on real handwriting.",
                  36, 116, 0.42f, kInkSoft, 330);
    char buf[96];
    snprintf(buf, sizeof buf, "Saved %d this time, %d in all", saved_, total_);
    g.text(buf, 36, 178, 0.45f, kInk);
    if (!lastPrompt_.empty()) {
        snprintf(buf, sizeof buf, "Last: \"%s\" read as \"%s\"  (%d/%d right)", lastPrompt_.c_str(), lastRead_.c_str(),
                 readOk_, saved_);
        g.text(buf, 36, 198, 0.42f, lastRead_ == lastPrompt_ ? kAccentDeep : kDanger);
    }
}

void InkRecorderScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text(kPrompts[prompt_], 160, 38, 0.6f, kInk, Align::Center);
    g.roundRect(kPadX, kPadY + 1.5f, kPadW, kPadH, 9, kShadow);
    g.roundRect(kPadX, kPadY, kPadW, kPadH, 9, ui(kWhite));
    g.clip(kPadX, kPadY, kPadW, kPadH);
    const u32 guide = lerp(kAccent, ui(kWhite), 0.55f);
    g.rect(kPadX + 8, kBaseline, kPadW - 16, 1.5f, guide);
    for (float x = kPadX + 8; x < kPadX + kPadW - 8; x += 10)
        g.rect(x, kBaseline - kXHeight, 5, 1, lerp(kAccent, ui(kWhite), 0.75f));
    for (const auto& s : ink_)
        for (size_t i = 1; i < s.size(); i++) {
            g.line(s[i - 1].x, s[i - 1].y, s[i].x, s[i].y, 2.6f, kInk);
            g.circle(s[i].x, s[i].y, 1.3f, kInk);
        }
    g.unclip();
    drawChip(g, kSkipX, kBtnY, kSkipW, kBtnH, "Skip", false, held_ == 0, kAccentDeep);
    drawChip(g, kClearX, kBtnY, kClearW, kBtnH, "Undo", false, held_ == 1, kAccentDeep);
    drawChip(g, kSaveX, kBtnY, kSaveW, kBtnH, "Save", true, held_ == 2, kAccentDeep);
}
