#include "apps/TunerScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/App.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
const char* kFile = "tuner.json";
constexpr float kPi = 3.14159265f;
const u32 kAccentTuner = hex(0xC7820E);
const u32 kAmber = hex(0xE0A11B);

constexpr int kMinA4 = 430, kMaxA4 = 450;
constexpr float kInTune = 5;          // cents: green
constexpr float kHoldReading = 1.2f;  // s a note stays shown after the sound stops

constexpr float kSegX = 44, kSegY = 6, kSegW = 270, kSegH = 26;
const char* const kTabs[] = {"Tuner", "Metronome"};

enum Btn { A4Minus, A4Plus, BpmMinus, BpmPlus, BeatsMinus, BeatsPlus, TapBtn, StartBtn, kBtnCount };
struct Rect { float x, y, w, h; };
constexpr Rect kRects[kBtnCount] = {
    {16, 62, 52, 42},  {252, 62, 52, 42},     // A4 - +
    {16, 58, 56, 50},  {248, 58, 56, 50},     // BPM - +
    {200, 134, 40, 30}, {272, 134, 40, 30},   // beats - +
    {8, 176, 148, 56}, {164, 176, 148, 56},   // Tap, Start/Stop
};

const char* const kStringNames[6] = {"E2", "A2", "D3", "G3", "B3", "E4"};

// A - or + button with a bold sign (the font's are tiny at button size).
void stepButton(Gfx& g, const Rect& r, bool plus, bool held, u32 accent)
{
    drawButton(g, r.x, r.y, r.w, r.h, "", held, accent);
    const float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f + (held ? 2 : 0);
    const float len = std::min(18.0f, r.h * 0.5f), t = len > 14 ? 3.5f : 3;
    g.rect(cx - len * 0.5f, cy - t * 0.5f, len, t, kWhite);
    if (plus) g.rect(cx - t * 0.5f, cy - len * 0.5f, t, len, kWhite);
}

u32 needleColor(float cents)
{
    const float a = std::fabs(cents);
    return a <= kInTune ? kGood : a <= 15 ? kAmber : kDanger;
}
} // namespace

TunerScene::TunerScene(int tab) : audio_(std::make_unique<TunerAudio>())
{
    load();
    setTab(tab);
}

TunerScene::~TunerScene()
{
    audio_.reset();   // mic and clicks off first
    save();
}

void TunerScene::load()
{
    json::Ref root = json::load(storage::path(kFile));
    if (!root) return;
    a4_ = std::clamp((int)json::integer(root.get(), "a4", 440), kMinA4, kMaxA4);
    bpm_ = std::clamp((int)json::integer(root.get(), "bpm", 100), tuner::kMinBpm, tuner::kMaxBpm);
    beats_ = std::clamp((int)json::integer(root.get(), "beats", 4), 1, tuner::kMaxBeats);
}

void TunerScene::save() const
{
    if (debugDemo()) return;
    json::Ref root(json_object());
    json::set(root.get(), "a4", a4_);
    json::set(root.get(), "bpm", bpm_);
    json::set(root.get(), "beats", beats_);
    json::save(storage::path(kFile), root.get());
}

void TunerScene::setTab(int tab)
{
    tab_ = std::clamp(tab, 0, 1);
    held_ = -1;
    // The microphone is on only while the Tuner tab is showing.
    if (tab_ == TunerTab) {
        micOk_ = debugDemo() || audio_->startListening();
        smooth_.reset();
        hz_ = 0;
        sinceSound_ = 10;
    } else {
        audio_->stopListening();
    }
}

void TunerScene::setBpm(int bpm)
{
    bpm_ = std::clamp(bpm, tuner::kMinBpm, tuner::kMaxBpm);
    audio_->setTempo(bpm_);
}

void TunerScene::toggleMetronome(App& app)
{
    if (audio_->metronomeRunning()) {
        audio_->stopMetronome();
        return;
    }
    if (!audio_->canClick()) {
        app.toast("Clicks need the DSP firmware (sdmc:/3ds/dspfirm.cdc)");
        sound::play(Sfx::Error);
        return;
    }
    audio_->startMetronome(bpm_, beats_);
}

// Button held: acts once on touch, then repeats after a moment (faster
// tempo changes without lots of taps). True on each step.
bool TunerScene::repeatHeld(const Input& in, float x, float y, float w, float h, float dt, int id)
{
    if (!in.holdingIn(x, y, w, h)) return false;
    held_ = id;
    if (in.touchDown) {
        holdTime_ = 0;
        repeatTime_ = 0;
        return true;
    }
    holdTime_ += dt;
    if (holdTime_ < 0.45f) return false;
    repeatTime_ += dt;
    if (repeatTime_ < 0.07f) return false;
    repeatTime_ = 0;
    return true;
}

void TunerScene::update(App& app, const Input& in, float dt)
{
    clock_ += dt;
    const bool backTap = back_.update(in);
    if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
        return;
    }
    // Back from HOME or sleep: listen again.
    if (audio_->takeAwayStop() && tab_ == TunerTab) micOk_ = audio_->startListening();

    int hit = segmentedHit(in, kSegX, kSegY, kSegW, kSegH, 2);
    if (in.pressed(KEY_L)) hit = 0;
    if (in.pressed(KEY_R)) hit = 1;
    if (hit >= 0 && hit != tab_) {
        setTab(hit);
        sound::play(Sfx::Toggle);
    }

    held_ = -1;
    if (tab_ == TunerTab) updateTuner(app, in, dt);
    else updateMetronome(app, in, dt);

    // The beat shown, whichever tab (the metronome keeps going on the Tuner tab).
    beat_ = audio_->currentBeat(&beatAge_);
    if (debugDemo() && tab_ == MetronomeTab) { beat_ = 1; beatAge_ = 0.05f; }
    lastBeat_ = beat_;
}

void TunerScene::updateTuner(App&, const Input& in, float dt)
{
    if (repeatHeld(in, kRects[A4Minus].x, kRects[A4Minus].y, kRects[A4Minus].w, kRects[A4Minus].h, dt, A4Minus) &&
        a4_ > kMinA4) {
        a4_--;
        sound::play(Sfx::Tap);
    }
    if (repeatHeld(in, kRects[A4Plus].x, kRects[A4Plus].y, kRects[A4Plus].w, kRects[A4Plus].h, dt, A4Plus) &&
        a4_ < kMaxA4) {
        a4_++;
        sound::play(Sfx::Tap);
    }
    if (in.pressed(KEY_SELECT)) { a4_ = 440; sound::play(Sfx::Toggle); }

    sinceSound_ += dt;
    if (debugDemo()) {   // screenshots: A2, a little sharp
        hz_ = tuner::hzOf(45, (float)a4_) * std::pow(2.0f, 7.0f / 1200);
        sinceSound_ = 0;
        level_ = 0.45f;
    } else {
        const TunerAudio::Reading r = audio_->reading();
        if (r.serial != serial_) {
            serial_ = r.serial;
            level_ = std::min(1.0f, r.pitch.level * 12);
            if (r.pitch.hz > 0 && r.pitch.clarity > 0.75f) {
                hz_ = smooth_.add(r.pitch.hz);
                sinceSound_ = 0;
            } else if (sinceSound_ > kHoldReading) {
                smooth_.reset();
                hz_ = 0;
            }
        }
    }
    const float target = hz_ > 0 ? tuner::noteFor(hz_, (float)a4_).cents : 0;
    shownCents_ += (target - shownCents_) * std::min(1.0f, dt * 12);
}

void TunerScene::updateMetronome(App& app, const Input& in, float dt)
{
    if (repeatHeld(in, kRects[BpmMinus].x, kRects[BpmMinus].y, kRects[BpmMinus].w, kRects[BpmMinus].h, dt, BpmMinus) &&
        bpm_ > tuner::kMinBpm) {
        setBpm(bpm_ - 1);
        sound::play(Sfx::Tap);
    }
    if (repeatHeld(in, kRects[BpmPlus].x, kRects[BpmPlus].y, kRects[BpmPlus].w, kRects[BpmPlus].h, dt, BpmPlus) &&
        bpm_ < tuner::kMaxBpm) {
        setBpm(bpm_ + 1);
        sound::play(Sfx::Tap);
    }
    auto tapped = [&](int b) { return in.tappedIn(kRects[b].x, kRects[b].y, kRects[b].w, kRects[b].h); };
    for (int b : {BeatsMinus, BeatsPlus, TapBtn, StartBtn})
        if (in.holdingIn(kRects[b].x, kRects[b].y, kRects[b].w, kRects[b].h)) held_ = b;
    if (tapped(BeatsMinus) && beats_ > 1) { beats_--; audio_->setBeats(beats_); sound::play(Sfx::Tap); }
    if (tapped(BeatsPlus) && beats_ < tuner::kMaxBeats) { beats_++; audio_->setBeats(beats_); sound::play(Sfx::Tap); }
    // Tap tempo acts on touch, not on lift: taps land on the beat.
    const bool tapDown = in.touchDown && in.touchIn(kRects[TapBtn].x, kRects[TapBtn].y, kRects[TapBtn].w, kRects[TapBtn].h);
    if (tapDown || in.pressed(KEY_X)) {
        const int bpm = taps_.tap(clock_);
        if (bpm > 0) setBpm(bpm);
        if (!audio_->metronomeRunning()) sound::play(Sfx::Tap);
    }
    if (tapped(StartBtn) || in.pressed(KEY_A)) toggleMetronome(app);
}

// ---------------------------------------------------------------- drawing

void TunerScene::drawTop(Gfx& g)
{
    if (tab_ == TunerTab) drawTunerTop(g);
    else drawMetronomeTop(g);
}

void TunerScene::drawTunerTop(Gfx& g)
{
    const bool has = hz_ > 0;
    const tuner::Note note = tuner::noteFor(hz_, (float)a4_);
    const float cents = has ? shownCents_ : 0;
    const u32 col = has ? needleColor(note.cents) : inkA(0x50);

    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 206);
    g.setDepth(depth::kContent);

    // The meter: an arc of ticks from -50 to +50 cents.
    const float cx = 200, cy = 238, r = 118;
    auto angle = [](float c) { return 1.5f * kPi + std::clamp(c, -50.0f, 50.0f) / 50.0f * (kPi / 3); };
    g.pie(cx, cy, r, angle(-kInTune), angle(kInTune), fade(kGood, has && std::fabs(note.cents) <= kInTune ? 0.35f : 0.15f), 8);
    for (int c = -50; c <= 50; c += 5) {
        const float a = angle((float)c), ca = std::cos(a), sa = std::sin(a);
        const float in = r - (c % 25 == 0 ? 18 : c % 10 == 0 ? 11 : 6);
        g.line(cx + ca * in, cy + sa * in, cx + ca * r, cy + sa * r, c == 0 ? 2.5f : c % 10 == 0 ? 1.6f : 1.0f,
               c == 0 ? kGood : inkA(0x70));
    }
    g.text("-50", cx + std::cos(angle(-50)) * (r + 4) - 22, cy + std::sin(angle(-50)) * (r + 4) - 14, 0.4f, kInkSoft);
    g.text("+50", cx + std::cos(angle(50)) * (r + 4) + 2, cy + std::sin(angle(50)) * (r + 4) - 14, 0.4f, kInkSoft);
    g.text("Flat", 52, 196, 0.45f, kInkSoft);
    g.text("Sharp", 348, 196, 0.45f, kInkSoft, Align::Right);

    // The needle.
    g.setDepth(depth::kHero);
    const float a = angle(cents);
    g.line(cx, cy, cx + std::cos(a) * (r - 4), cy + std::sin(a) * (r - 4), 3, col);
    g.circle(cx, cy, 9, col);

    // The note, big, with its octave, and how far off.
    if (has) {
        const float s = 1.9f;
        const float w = g.textWidth(note.name, s);
        g.text(note.name, cx - 6, 34, s, kInk, Align::Center);
        char oct[8];
        snprintf(oct, sizeof oct, "%d", note.octave);
        g.text(oct, cx - 6 + w * 0.5f + 3, 70, 0.75f, kInkSoft);
        char buf[32];
        if (std::fabs(note.cents) <= kInTune) snprintf(buf, sizeof buf, "In tune");
        else snprintf(buf, sizeof buf, "%+.0f cents", note.cents);
        g.text(buf, cx, 94, 0.55f, col, Align::Center);
    } else {
        g.text("-", cx, 34, 1.9f, inkA(0x40), Align::Center);
        g.text(micOk_ ? "Play a note" : "No microphone", cx, 94, 0.55f, kInkSoft, Align::Center);
    }
    g.setDepth(depth::kContent);
    char buf[32];
    if (has) {
        snprintf(buf, sizeof buf, "%.1f Hz", hz_);
        g.text(buf, 30, 36, 0.48f, kInkSoft);
    }
    snprintf(buf, sizeof buf, "A4 = %d Hz", a4_);
    g.text(buf, 370, 36, 0.48f, kInkSoft, Align::Right);
}

void TunerScene::drawMetronomeTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 206);
    g.setDepth(depth::kHero);
    const bool running = beat_ >= 0;
    char buf[32];
    snprintf(buf, sizeof buf, "%d", bpm_);
    g.text(buf, 200, 40, 2.0f, kInk, Align::Center);
    g.setDepth(depth::kContent);
    g.text("beats per minute", 200, 108, 0.48f, kInkSoft, Align::Center);
    g.text(tuner::tempoName(bpm_), 200, 126, 0.6f, kAccentTuner, Align::Center);

    // One dot per beat of the bar; the sounding one lights up and pops.
    const int n = beats_;
    const float spacing = std::min(48.0f, 320.0f / n), y = 186;
    const float x0 = 200 - spacing * (n - 1) * 0.5f;
    for (int i = 0; i < n; i++) {
        const bool on = running && beat_ == i;
        const bool accent = i == 0 && n > 1;
        const float pop = on ? std::max(0.0f, 1 - beatAge_ / 0.18f) : 0;
        const float rad = (accent ? 13 : 11) + pop * 5;
        const u32 c = on ? (accent ? kDanger : kAccentTuner) : inkA(accent ? 0x50 : 0x30);
        g.setDepth(on ? depth::kHero : depth::kContent);
        g.circle(x0 + i * spacing, y, rad, c);
    }
    g.setDepth(depth::kContent);
    if (!running) g.text("A: start", 200, 212, 0.45f, kInkSoft, Align::Center);
}

void TunerScene::drawTunerBottom(Gfx& g)
{
    drawPanel(g, 8, 40, 304, 72);
    g.text("Reference pitch", 160, 44, 0.42f, kInkSoft, Align::Center);
    char buf[24];
    snprintf(buf, sizeof buf, "A4 = %d Hz", a4_);
    g.text(buf, 160, 64, 0.8f, a4_ == 440 ? kInk : kAccentTuner, Align::Center);
    g.text(a4_ == 440 ? "Standard" : "SELECT: back to 440", 160, 92, 0.38f, kInkSoft, Align::Center);
    stepButton(g, kRects[A4Minus], false, held_ == A4Minus, kAccentTuner);
    stepButton(g, kRects[A4Plus], true, held_ == A4Plus, kAccentTuner);

    // Guitar strings in standard tuning; the nearest lights up.
    g.text("Guitar strings", 14, 120, 0.42f, kInkSoft);
    const int near = hz_ > 0 ? tuner::nearestString(hz_, (float)a4_) : -1;
    const bool exact = near >= 0 && tuner::noteFor(hz_, (float)a4_).midi == tuner::kStrings[near];
    for (int i = 0; i < 6; i++) {
        const float x = 8 + i * 51, y = 138;
        const bool on = i == near && exact;
        const u32 bg = on ? needleColor(tuner::noteFor(hz_, (float)a4_).cents) : ui(hex(0xFFFFFF, 0xA0));
        g.roundRect(x, y, 47, 28, 8, bg);
        g.text(kStringNames[i], x + 23.5f, y + (28 - g.lineHeight(0.5f)) * 0.5f, 0.5f, on ? kWhite : kInk, Align::Center);
    }

    // The microphone's level.
    g.text("Microphone", 14, 178, 0.42f, kInkSoft);
    g.roundRect(90, 182, 218, 8, 4, inkA(0x18));
    if (level_ > 0.01f) g.roundRect(90, 182, std::max(8.0f, 218 * level_), 8, 4, level_ > 0.9f ? kDanger : kAccentTuner);
    const char* status = !micOk_ ? "The microphone can't be used right now"
                       : hz_ > 0 ? "Listening" : "Play one note at a time, close to the console";
    g.textFit(status, 160, 204, 296, 0.45f, kInkSoft, Align::Center);
    g.text("L/R: Tuner / Metronome", 160, 222, 0.36f, fade(kInkSoft, 0.8f), Align::Center);
}

void TunerScene::drawMetronomeBottom(Gfx& g)
{
    drawPanel(g, 8, 40, 304, 86);
    char buf[16];
    snprintf(buf, sizeof buf, "%d", bpm_);
    g.text(buf, 160, 50, 1.2f, kInk, Align::Center);
    g.text("BPM (hold - / + to go faster)", 160, 98, 0.38f, kInkSoft, Align::Center);
    stepButton(g, kRects[BpmMinus], false, held_ == BpmMinus, kAccentTuner);
    stepButton(g, kRects[BpmPlus], true, held_ == BpmPlus, kAccentTuner);

    g.text("Beats per bar", 16, 140, 0.5f, kInk);
    snprintf(buf, sizeof buf, "%d", beats_);
    g.text(buf, 256, 138, 0.62f, kInk, Align::Center);
    stepButton(g, kRects[BeatsMinus], false, held_ == BeatsMinus, kAccentTuner);
    stepButton(g, kRects[BeatsPlus], true, held_ == BeatsPlus, kAccentTuner);

    drawButton(g, kRects[TapBtn].x, kRects[TapBtn].y, kRects[TapBtn].w, kRects[TapBtn].h, "Tap (X)", held_ == TapBtn,
               kInkSoft);
    const bool running = audio_->metronomeRunning() || (debugDemo() && beat_ >= 0);
    drawButton(g, kRects[StartBtn].x, kRects[StartBtn].y, kRects[StartBtn].w, kRects[StartBtn].h,
               running ? "Stop (A)" : "Start (A)", held_ == StartBtn, running ? kDanger : kGood);
}

void TunerScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    drawSegmented(g, kSegX, kSegY, kSegW, kSegH, kTabs, 2, tab_, kAccentTuner);
    if (tab_ == TunerTab) drawTunerBottom(g);
    else drawMetronomeBottom(g);
}
