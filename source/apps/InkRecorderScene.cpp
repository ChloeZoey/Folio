#include "apps/InkRecorderScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "hw/HandwritingStore.hpp"
#include "hw/Pad.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;
using namespace hwpad;

namespace {
// The session, most valuable first so that short sessions still help:
//  1-26   the most common words, together covering every lowercase letter
//  27-34  first capitals, digits, an apostrophe and a phrase with a space
//  35-62  more common words; rare letters (j q v x z) again, in new positions
//  63-93  every capital, all digits, punctuation . , ' ! ? - : @ & ( ) / + =
//         and short phrases
const char* const kPrompts[] = {
    "the", "and", "you", "to", "of", "is", "in", "it", "that", "for",
    "was", "with", "have", "be", "what", "my", "people", "like", "just", "quick",
    "jazz", "box", "very", "know", "get", "all",
    "I", "The", "Call Mom", "OK", "12", "3:30", "don't", "buy milk",
    "your", "will", "from", "they", "can", "said", "would", "about", "make", "time",
    "back", "good", "give", "big", "job", "next", "fix", "zip", "over", "after",
    "quiz", "help", "need", "love", "night", "enjoy", "use", "number",
    "Friday", "June", "2026", "it's", "Hi, Sam", "see you at 7pm", "end.", "why?", "wow!", "Pay rent",
    "Xbox", "Zoe", "Uncle Vic", "Quinn", "Lunch", "Dentist", "Email Ann", "Gym", "Yes", "No",
    "Bob", "Pick up kids", "Wed 8:15", "45", "e-mail", "6/9", "me@home.com", "you & me", "(soon)", "1+1=2",
    "Rob's",
    // Extras, after the session: more common words and a few odd ones.
    "one", "had", "but", "not", "were", "when", "which", "she", "how", "their",
    "other", "out", "many", "then", "them", "these", "some", "her", "into", "has",
    "look", "two", "more", "write", "go", "see", "way", "could", "than", "first",
    "water", "been", "who", "its", "now", "find", "long", "down", "day", "did",
    "come", "made", "may", "part", "hello", "world", "Monday", "meeting", "tomorrow", "birthday",
    "eggs", "keys", "jump", "wavy", "10.5", "$20", "100%", "#1", "Mr.", "a, b",
};
constexpr size_t kPromptCount = sizeof(kPrompts) / sizeof(kPrompts[0]);
constexpr size_t kSessionCount = 93;   // through "Rob's"; the rest are extras
static_assert(kSessionCount < kPromptCount, "session longer than the prompt list");

constexpr float kBtnY = 210, kBtnH = 26;
constexpr float kSkipX = 4, kSkipW = 96, kClearX = 104, kClearW = 96, kSaveX = 204, kSaveW = 112;
// Writer picker
constexpr float kRowX = 4, kRowY = 42, kRowW = 312, kRowH = 30, kRowStep = 36;
constexpr size_t kRowsPerPage = 4;
constexpr float kNavY = 204, kNavH = 30;
constexpr float kPrevX = 4, kNavW = 44, kNewX = 56, kNewW = 208, kNextX = 272;
// Handedness
constexpr float kHandY = 92, kHandH = 48, kLeftX = 20, kRightX = 165, kHandW = 135;
constexpr float kNoneX = 90, kNoneY = 160, kNoneW = 140, kNoneH = 30;

const char* const kDir = "hw-samples";

std::string fileFor(const std::string& label) { return storage::path(std::string(kDir) + "/" + label + ".txt"); }

// Writer name -> file name: letters, digits and '-'; spaces become '_'.
std::string sanitize(const std::string& name)
{
    std::string out;
    for (char c : name) {
        if (std::isalnum((unsigned char)c) || c == '-') out += c;
        else if ((c == ' ' || c == '_') && !out.empty() && out.back() != '_') out += '_';
        if (out.size() >= 20) break;
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

std::string display(const std::string& label)
{
    std::string s = label;
    std::replace(s.begin(), s.end(), '_', ' ');
    return s;
}

bool sameLabel(const std::string& a, const std::string& b)   // the SD card ignores case
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    return true;
}

void progressText(char* buf, size_t n, size_t next)
{
    if (next < kSessionCount) snprintf(buf, n, "%d of %d done", (int)next, (int)kSessionCount);
    else snprintf(buf, n, "all done + %d extra", (int)(next - kSessionCount));
}
} // namespace

InkRecorderScene::InkRecorderScene()
{
    loadWriters();
    hwstore::preload();
}

const char* InkRecorderScene::prompt() const { return kPrompts[writers_[cur_].next % kPromptCount]; }

void InkRecorderScene::loadWriters()
{
    writers_.clear();
    const std::string dir = storage::path(kDir);
    storage::makeDir(dir);
    for (const std::string& name : storage::listDir(dir)) {
        if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".txt") != 0) continue;
        Writer w;
        w.label = name.substr(0, name.size() - 4);
        std::string text;
        storage::readText(dir + "/" + name, text);
        bool header = false;
        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            const std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            if (!line.empty() && line[0] == '#') {
                if (header) continue;
                header = true;
                size_t k = line.find(" hand=");
                if (k != std::string::npos) w.hand = line.substr(k + 6, line.find(' ', k + 6) - (k + 6));
                k = line.find(" next=");
                if (k != std::string::npos) w.next = (size_t)atoi(line.c_str() + k + 6);
            } else if (line.find('\t') != std::string::npos) {
                w.samples++;
            }
        }
        if (!header) w.next = (size_t)w.samples;   // no resume point: carry on after the samples
        w.next %= kPromptCount;
        writers_.push_back(w);
    }
    std::sort(writers_.begin(), writers_.end(), [](const Writer& a, const Writer& b) {
        return std::lexicographical_compare(a.label.begin(), a.label.end(), b.label.begin(), b.label.end(),
                                            [](char x, char y) { return std::tolower((unsigned char)x) < std::tolower((unsigned char)y); });
    });
    page_ = std::min(page_, writers_.empty() ? 0 : (writers_.size() - 1) / kRowsPerPage);
}

void InkRecorderScene::newWriter(App& app)
{
    std::string name;
    for (int n = (int)writers_.size() + 1;; n++) {
        name = "Writer " + std::to_string(n);
        const std::string l = sanitize(name);
        if (std::none_of(writers_.begin(), writers_.end(), [&](const Writer& w) { return sameLabel(w.label, l); })) break;
    }
    app.push(std::make_unique<TextEditScene>("Writer's name", name, TextEditScene::SingleLine, 20,
        [this](App& app, bool saved, const std::string& text) {
            if (!saved) return;
            const std::string label = sanitize(text);
            if (label.empty()) { app.toast("Use letters or numbers"); return; }
            for (size_t i = 0; i < writers_.size(); i++)
                if (sameLabel(writers_[i].label, label)) { startRecording(i); return; }   // carry on
            pending_ = label;
            phase_ = Phase::Hand;
        }));
}

void InkRecorderScene::createWriter(App& app, const std::string& hand)
{
    Writer w;
    w.label = pending_;
    w.hand = hand;
    writers_.push_back(w);
    startRecording(writers_.size() - 1);
    writeFile(app);
}

void InkRecorderScene::startRecording(size_t writer)
{
    cur_ = writer;
    body_.clear();
    std::string text;
    storage::readText(fileFor(writers_[cur_].label), text);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        if (text[pos] != '#' && end > pos) body_.append(text, pos, end - pos).push_back('\n');
        pos = end + 1;
    }
    ink_.clear();
    times_.clear();
    drawing_ = false;
    saved_ = readOk_ = 0;
    lastPrompt_.clear();
    lastRead_.clear();
    phase_ = Phase::Record;
}

void InkRecorderScene::writeFile(App& app)
{
    const Writer& w = writers_[cur_];
    std::string text = "# hw-samples writer=" + w.label;
    if (!w.hand.empty()) text += " hand=" + w.hand;
    text += " next=" + std::to_string(w.next) + "\n";
    text += body_;
    if (!storage::writeTextAtomic(fileFor(w.label), text)) app.toast("Couldn't save the samples");
}

void InkRecorderScene::advance(App& app)
{
    ink_.clear();
    times_.clear();
    Writer& w = writers_[cur_];
    w.next = (w.next + 1) % kPromptCount;
    writeFile(app);
}

void InkRecorderScene::save(App& app)
{
    // One line per sample: the prompt, a tab, the strokes separated by '|',
    // each a list of "x,y" pad pixels separated by spaces, then a tab and the
    // same layout with each point's time in ms since the first touch.
    const char* want = prompt();
    std::string line = want, times;
    line += '\t';
    char buf[24];
    for (size_t s = 0; s < ink_.size(); s++) {
        if (s) { line += '|'; times += '|'; }
        for (size_t k = 0; k < ink_[s].size(); k++) {
            snprintf(buf, sizeof buf, "%s%d,%d", k ? " " : "", (int)std::lround(ink_[s][k].x), (int)std::lround(ink_[s][k].y));
            line += buf;
            snprintf(buf, sizeof buf, "%s%d", k ? " " : "", k < times_[s].size() ? times_[s][k] : 0);
            times += buf;
        }
    }
    line += '\t' + times + '\n';
    body_ += line;
    writers_[cur_].samples++;

    // Show what the recognizer made of it, for feedback.
    std::vector<hw::Stroke> strokes;
    for (const auto& s : ink_) {
        hw::Stroke st;
        for (const hw::P& p : s) st.push_back(toLine(p.x, p.y));
        strokes.push_back(st);
    }
    lastPrompt_ = want;
    lastRead_ = hwstore::recognizer().recognize(strokes, false).text;
    readOk_ += lastRead_ == want;
    saved_++;
    advance(app);
    sound::play(Sfx::Tap);
}

void InkRecorderScene::update(App& app, const Input& in, float)
{
    const bool backTap = back_.update(in);
    held_ = -1;
    switch (phase_) {
    case Phase::Pick: updatePick(app, in, backTap); break;
    case Phase::Hand: updateHand(app, in, backTap); break;
    case Phase::Record: updateRecord(app, in, backTap); break;
    }
}

void InkRecorderScene::updatePick(App& app, const Input& in, bool backTap)
{
    const size_t pages = (writers_.size() + kRowsPerPage - 1) / kRowsPerPage;
    const size_t first = page_ * kRowsPerPage;
    for (size_t i = first; i < writers_.size() && i < first + kRowsPerPage; i++) {
        const float y = kRowY + (i - first) * kRowStep;
        if (in.holdingIn(kRowX, y, kRowW, kRowH)) held_ = (int)i;
        if (in.tappedIn(kRowX, y, kRowW, kRowH)) {
            sound::play(Sfx::Tap);
            startRecording(i);
            return;
        }
    }
    if (in.holdingIn(kNewX, kNavY, kNewW, kNavH)) held_ = 1000;
    if (pages > 1 && in.holdingIn(kPrevX, kNavY, kNavW, kNavH)) held_ = 1001;
    if (pages > 1 && in.holdingIn(kNextX, kNavY, kNavW, kNavH)) held_ = 1002;

    if (in.tappedIn(kNewX, kNavY, kNewW, kNavH) || in.pressed(KEY_X)) {
        newWriter(app);
    } else if (pages > 1 && (in.tappedIn(kPrevX, kNavY, kNavW, kNavH) || in.pressed(KEY_L))) {
        page_ = (page_ + pages - 1) % pages;
    } else if (pages > 1 && (in.tappedIn(kNextX, kNavY, kNavW, kNavH) || in.pressed(KEY_R))) {
        page_ = (page_ + 1) % pages;
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void InkRecorderScene::updateHand(App& app, const Input& in, bool backTap)
{
    if (in.holdingIn(kLeftX, kHandY, kHandW, kHandH)) held_ = 0;
    if (in.holdingIn(kRightX, kHandY, kHandW, kHandH)) held_ = 1;
    if (in.holdingIn(kNoneX, kNoneY, kNoneW, kNoneH)) held_ = 2;
    if (in.tappedIn(kLeftX, kHandY, kHandW, kHandH) || in.pressed(KEY_L)) {
        createWriter(app, "left");
    } else if (in.tappedIn(kRightX, kHandY, kHandW, kHandH) || in.pressed(KEY_R)) {
        createWriter(app, "right");
    } else if (in.tappedIn(kNoneX, kNoneY, kNoneW, kNoneH)) {
        createWriter(app, "");
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        phase_ = Phase::Pick;
    }
}

void InkRecorderScene::updateRecord(App& app, const Input& in, bool backTap)
{
    const u64 nowMs = rtc::nowMs();
    if (in.touchDown && in.startedIn(kPadX, kPadY, kPadW, kPadH)) {
        drawing_ = true;
        if (ink_.empty()) inkStart_ = nowMs;
        ink_.push_back({{(float)in.x, (float)in.y}});
        times_.push_back({(int)(nowMs - inkStart_)});
    }
    if (drawing_ && in.touching && !ink_.empty()) {
        const float x = in.x, y = std::min(std::max((float)in.y, kPadY), kPadY + kPadH);
        const hw::P& p = ink_.back().back();
        if (std::fabs(p.x - x) + std::fabs(p.y - y) >= 1.0f) {
            ink_.back().push_back({x, y});
            times_.back().push_back((int)(nowMs - inkStart_));
        }
    }
    if (drawing_ && in.touchUp) {
        drawing_ = false;
        if (ink_.back().size() == 1) {
            ink_.back().push_back({ink_.back()[0].x + 0.6f, ink_.back()[0].y + 0.6f});
            times_.back().push_back(times_.back()[0]);
        }
    }

    if (in.holdingIn(kSkipX, kBtnY, kSkipW, kBtnH)) held_ = 0;
    if (in.holdingIn(kClearX, kBtnY, kClearW, kBtnH)) held_ = 1;
    if (in.holdingIn(kSaveX, kBtnY, kSaveW, kBtnH)) held_ = 2;

    if (in.pressed(KEY_A) || in.tappedIn(kSaveX, kBtnY, kSaveW, kBtnH)) {
        if (!ink_.empty() && !drawing_) save(app);
    } else if (in.pressed(KEY_Y) || in.tappedIn(kClearX, kBtnY, kClearW, kBtnH)) {
        if (!ink_.empty() && !drawing_) { ink_.pop_back(); times_.pop_back(); }   // undo the last stroke
    } else if (in.pressed(KEY_X) || in.tappedIn(kSkipX, kBtnY, kSkipW, kBtnH)) {
        advance(app);
    } else if (in.pressed(KEY_B) || backTap) {
        // Stop: the place is already saved, so the writer resumes here.
        sound::play(Sfx::Close);
        ink_.clear();
        times_.clear();
        drawing_ = false;
        phase_ = Phase::Pick;
        page_ = cur_ / kRowsPerPage;
    }
}

void InkRecorderScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 20, 30, 360, 196);
    g.setDepth(depth::kContent);
    char buf[128];
    if (phase_ == Phase::Pick) {
        g.text("Who's writing?", 200, 44, 0.7f, kInk, Align::Center);
        g.textWrapped("Help tune the handwriting recognizer: each person picks their name (or adds "
                      "a new one) and writes the words shown, in their normal handwriting. "
                      "Everyone gets their own file in the hw-samples folder of the PocketOS "
                      "folder on the SD card (not encrypted) and picks up where they stopped.",
                      36, 76, 0.45f, kInkSoft, 330);
        g.textWrapped("D-pad and A, or tap, to choose. X adds a writer, L/R turn the page, B leaves.",
                      36, 180, 0.42f, kInkSoft, 330);
        return;
    }
    if (phase_ == Phase::Hand) {
        snprintf(buf, sizeof buf, "New writer: %s", display(pending_).c_str());
        g.text(buf, 200, 44, 0.6f, kInk, Align::Center);
        g.textWrapped("Which hand do you write with? It's saved with the samples so left- and "
                      "right-handed writing can be compared. L = left, R = right, B = back.",
                      36, 84, 0.45f, kInkSoft, 330);
        return;
    }
    const Writer& w = writers_[cur_];
    g.text("Write this:", 200, 40, 0.5f, kInkSoft, Align::Center);
    g.text(prompt(), 200, 60, 1.1f, kInk, Align::Center);
    g.textWrapped("Write it the way you normally would, any size, on one line. "
                  "A saves, Y undoes a stroke, X skips, B stops (you'll resume here next time).",
                  36, 108, 0.42f, kInkSoft, 330);

    // Progress through the session.
    const float barX = 36, barY = 160, barW = 328, barH = 6;
    char prog[32];
    progressText(prog, sizeof prog, w.next);
    snprintf(buf, sizeof buf, "%s%s%s  %s", display(w.label).c_str(), w.hand.empty() ? "" : ", ",
             w.hand.empty() ? "" : (w.hand == "left" ? "left-handed" : "right-handed"), prog);
    g.text(buf, barX, 142, 0.45f, kInk);
    g.roundRect(barX, barY, barW, barH, 3, inkA(0x20));
    const float frac = std::min(1.0f, (float)w.next / kSessionCount);
    if (frac > 0) g.roundRect(barX, barY, std::max(barH, barW * frac), barH, 3, kAccent);

    snprintf(buf, sizeof buf, "Saved %d this time, %d in all", saved_, w.samples);
    g.text(buf, 36, 176, 0.42f, kInkSoft);
    if (!lastPrompt_.empty()) {
        snprintf(buf, sizeof buf, "Last: \"%s\" read as \"%s\"  (%d/%d right)", lastPrompt_.c_str(), lastRead_.c_str(),
                 readOk_, saved_);
        g.text(buf, 36, 196, 0.42f, lastRead_ == lastPrompt_ ? kAccentDeep : kDanger);
    }
}

void InkRecorderScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    switch (phase_) {
    case Phase::Pick: drawPick(g); break;
    case Phase::Hand: drawHand(g); break;
    case Phase::Record: drawRecord(g); break;
    }
}

void InkRecorderScene::drawPick(Gfx& g)
{
    g.text("Who's writing?", 160, 12, 0.55f, kInk, Align::Center);
    const size_t pages = (writers_.size() + kRowsPerPage - 1) / kRowsPerPage;
    const size_t first = page_ * kRowsPerPage;
    if (writers_.empty()) drawEmptyState(g, 160, 120, "No writers yet", "Tap New writer to start");
    char buf[32];
    for (size_t i = first; i < writers_.size() && i < first + kRowsPerPage; i++) {
        const float y = kRowY + (i - first) * kRowStep;
        drawChip(g, kRowX, y, kRowW, kRowH, "", false, held_ == (int)i, kAccentDeep);
        const float ty = y + (kRowH - g.lineHeight(0.5f)) * 0.5f;
        g.text(display(writers_[i].label).c_str(), kRowX + 14, ty, 0.5f, kInk);
        progressText(buf, sizeof buf, writers_[i].next);
        g.text(buf, kRowX + kRowW - 14, ty + 1, 0.45f, kInkSoft, Align::Right);
    }
    if (pages > 1) {
        drawChip(g, kPrevX, kNavY, kNavW, kNavH, "<", false, held_ == 1001, kAccentDeep);
        drawChip(g, kNextX, kNavY, kNavW, kNavH, ">", false, held_ == 1002, kAccentDeep);
        snprintf(buf, sizeof buf, "Page %d of %d", (int)page_ + 1, (int)pages);
        g.text(buf, 160, kNavY - 22, 0.42f, kInkSoft, Align::Center);
    }
    drawChip(g, kNewX, kNavY, kNewW, kNavH, "+ New writer", writers_.empty(), held_ == 1000, kAccentDeep);
}

void InkRecorderScene::drawHand(Gfx& g)
{
    g.text("Which hand do you write with?", 160, 50, 0.55f, kInk, Align::Center);
    drawChip(g, kLeftX, kHandY, kHandW, kHandH, "Left", false, held_ == 0, kAccentDeep);
    drawChip(g, kRightX, kHandY, kHandW, kHandH, "Right", false, held_ == 1, kAccentDeep);
    drawChip(g, kNoneX, kNoneY, kNoneW, kNoneH, "Rather not say", false, held_ == 2, kAccentDeep);
}

void InkRecorderScene::drawRecord(Gfx& g)
{
    const Writer& w = writers_[cur_];
    char buf[32];
    if (w.next < kSessionCount) snprintf(buf, sizeof buf, "%d / %d", (int)w.next + 1, (int)kSessionCount);
    else snprintf(buf, sizeof buf, "Extra %d", (int)(w.next - kSessionCount) + 1);
    g.text(buf, 314, 12, 0.42f, kInkSoft, Align::Right);
    g.text(prompt(), 160, 38, 0.6f, kInk, Align::Center);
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
