#include "apps/MemosScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "apps/MemoFormat.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
const u32 kAccentMemo = hex(0xD63384);
constexpr float kListY = 36, kListH = 114;   // three whole 38 px rows, clear of the progress bar
// Progress bar (the touch area is taller than the drawn bar).
constexpr float kBarX = 52, kBarW = 216, kBarY = 168, kScrubY = 154, kScrubH = 30;
// Transport row.
constexpr float kCtlY = 190, kCtlH = 42;
constexpr float kStopX = 8, kPlayX = 64, kChipW = 50;
constexpr float kRecX = 122, kRecW = 190;
constexpr float kSkipSeconds = 5.0f;
constexpr size_t kLiveBars = 180;

std::string duration(long long ms)
{
    char buf[24];
    rtc::formatDuration(buf, sizeof buf, ms);
    return buf;
}

long long samplesMs(uint32_t samples) { return (long long)(samples * 1000.0 / memofmt::kRateHz); }

std::string when(long long ms)
{
    const LocalTime t = rtc::fromMs(ms);
    char hm[16], buf[48];
    rtc::formatTime(hm, sizeof hm, t, settings().use24h);
    if (rtc::dayStart((s64)rtc::nowMs()) == rtc::dayStart(ms)) snprintf(buf, sizeof buf, "Today, %s", hm);
    else snprintf(buf, sizeof buf, "%s  %s", date::monthDayYear(t.year, t.month + 1, t.day).c_str(), hm);
    return buf;
}

std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \n\t");
    if (a == std::string::npos) return "";
    const size_t b = s.find_last_not_of(" \n\t");
    std::string out = s.substr(a, b - a + 1);
    for (char& c : out) if (c == '\n') c = ' ';
    return out;
}

std::string sizeText(long long bytes)
{
    char b[32];
    if (bytes >= 1024 * 1024) snprintf(b, sizeof b, "%.1f MB", bytes / (1024.0 * 1024.0));
    else snprintf(b, sizeof b, "%d KB", (int)((bytes + 1023) / 1024));
    return b;
}

const char* loadError(memos::Load l)
{
    switch (l) {
    case memos::Load::Missing: return "The recording is missing";
    case memos::Load::Locked: return "Unlock to play this memo";
    case memos::Load::NoMemory: return "Not enough memory to play it";
    default: return "The recording is damaged";
    }
}
} // namespace

MemosScene::MemosScene() : audio_(std::make_unique<MemoAudio>())
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(38);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);
    refresh();
    lastSel_ = selectedId();
    memos::compressPending();   // recordings an earlier visit didn't get to
}

MemosScene::~MemosScene()
{
    // Leaving mid-recording (only on exit: B and START stop it first): keep it.
    if (recording_) {
        audio_->stopRecording();
        audio_->peaks(live_);
        saveRecording(nullptr);
    }
    audio_.reset();   // stops playback before the clips go away
    loader_.reset();
}

void MemosScene::refresh()
{
    list_.setCount((int)memos::all().size());
    refreshInfo();
}

void MemosScene::refreshInfo()
{
    info_.clear();
    if (!memos::blocked())
        for (const Memo& m : memos::all()) info_[m.id] = memos::audioInfo(m.id);
    compressDone_ = memos::compressState().done;
}

void MemosScene::unload()
{
    audio_->stop();
    loader_.reset();   // before the clip it fills
    clip_.clear();
    loadedId_ = -1;
}

int MemosScene::oldCount() const
{
    int n = 0;
    for (const Memo& m : memos::all()) {
        auto it = info_.find(m.id);
        if (!m.pack && it != info_.end() && it->second.format == memos::Format::Pcm) n++;
    }
    return n;
}

void MemosScene::compressOld(App& app)
{
    long long bytes = 0, seconds = 0;
    int n = 0;
    for (const Memo& m : memos::all()) {
        auto it = info_.find(m.id);
        if (m.pack || it == info_.end() || it->second.format != memos::Format::Pcm) continue;
        n++;
        bytes += it->second.bytes;
        seconds += m.durationMs() / 1000;
    }
    if (n == 0) return;
    // ~16 kbps of speech: about 2 KB a second.
    const long long after = seconds * 2000 + n * 1024;
    char body[200];
    snprintf(body, sizeof body, "%d older memo%s: %s now, about %s compressed. Each is kept as it is until its copy is checked.",
             n, n == 1 ? "" : "s", sizeText(bytes).c_str(), sizeText(std::min(after, bytes)).c_str());
    app.push(std::make_unique<DialogScene>("Compress old memos?", body, "Compress", "Cancel", [this](App& a, bool ok) {
        if (!ok) return;
        for (Memo& m : memos::all()) {
            auto it = info_.find(m.id);
            if (!m.pack && it != info_.end() && it->second.format == memos::Format::Pcm) m.pack = true;
        }
        memos::save();
        int done = 0, failed = 0;
        long long saved = 0;
        memos::takeCompressReport(done, saved, failed);   // count from here
        memos::compressPending();
        reportCompress_ = true;
        a.toast("Compressing in the background");
    }, false));
}

void MemosScene::pollCompression(App& app)
{
    const memos::CompressState st = memos::compressState();
    if (st.done != compressDone_) refreshInfo();
    if (st.id >= 0 || st.queued > 0) return;
    int done = 0, failed = 0;
    long long saved = 0;
    memos::takeCompressReport(done, saved, failed);
    if (!reportCompress_) return;
    reportCompress_ = false;
    refreshInfo();
    char buf[96];
    if (failed > 0) {
        snprintf(buf, sizeof buf, "Compressed %d, %d couldn't be (kept as they were)", done, failed);
        sound::play(Sfx::Error);
    } else {
        snprintf(buf, sizeof buf, "Compressed %d memo%s: %s saved", done, done == 1 ? "" : "s", sizeText(saved).c_str());
        sound::play(Sfx::Success);
    }
    app.toast(buf);
}

int MemosScene::selectedId() const
{
    const auto& all = memos::all();
    if (all.empty()) return -1;
    return all[std::min(list_.selected(), (int)all.size() - 1)].id;
}

// ================================================================ recording
void MemosScene::startRecording(App& app)
{
    if (memos::blocked()) {
        sound::play(Sfx::Error);
        app.toast("Memos are locked or damaged");
        return;
    }
    // Free the loaded memo: a long recording needs the memory.
    unload();
    if (!audio_->startRecording(&rec_)) {
        sound::play(Sfx::Error);
        app.toast("The microphone isn't available");
        return;
    }
    recording_ = true;
    recStart_ = (long long)rtc::nowMs();
    live_.clear();
}

void MemosScene::finishRecording(App& app)
{
    const MemoAudio::Stop why = audio_->stopReason();
    audio_->peaks(live_);
    if (rec_.samples() == 0) {
        recording_ = false;
        app.toast("Nothing was recorded");
        return;
    }
    if (!saveRecording(&app)) return;
    sound::play(Sfx::Success);
    switch (why) {
    case MemoAudio::Stop::Limit: app.toast("Reached the 10-minute limit: saved"); break;
    case MemoAudio::Stop::Memory: app.toast("Out of memory: saved what was recorded"); break;
    case MemoAudio::Stop::Away: app.toast("Recording stopped and saved"); break;
    default: app.toast("Memo saved"); break;
    }
}

bool MemosScene::saveRecording(App* app)
{
    pending_ = Memo{};
    pending_.id = memos::newId();
    pending_.created = recStart_;
    pending_.name = memos::defaultName(recStart_);
    pending_.samples = rec_.samples();
    pending_.wave = memofmt::resample(live_, memofmt::kOverviewBars);
    pending_.pack = true;   // compressed in the background once it's safely saved

    bool ok = false;
    if (app) app->runBusy(settings().encryptData ? "Encrypting memo" : "Saving memo",
                          [&](const Progress& p) { ok = memos::writeAudio(pending_.id, rec_, p); });
    else ok = memos::writeAudio(pending_.id, rec_);

    if (!ok) {
        if (!app) return false;   // exiting: nothing more can be done
        sound::play(Sfx::Error);
        app->push(std::make_unique<DialogScene>(
            "Couldn't save the memo", "The recording is still in memory. Check the SD card and try again.",
            "Retry", "Discard", [this](App& a, bool retry) {
                if (retry) finishRecording(a);
                else { rec_.clear(); recording_ = false; }
            }, false));
        return false;
    }
    memos::all().push_back(pending_);
    memos::save();
    memos::compressPending();
    recording_ = false;
    // Keep the new recording loaded, ready to play.
    clip_.swap(rec_);
    rec_.clear();
    loadedId_ = pending_.id;
    refresh();
    const auto& all = memos::all();
    for (int i = 0; i < (int)all.size(); i++)
        if (all[i].id == pending_.id) list_.setSelected(i);
    lastSel_ = pending_.id;
    if (app) refreshInfo();
    return true;
}

// ================================================================= playback
bool MemosScene::ensureLoaded(App& app, int id)
{
    if (id < 0) return false;
    if (loadedId_ == id) return true;
    unload();
    memos::Load r = memos::Load::Corrupt;
    if (memos::audioInfo(id).format == memos::Format::Opus) {
        // Compressed: decoded while it plays, starting wherever it's played from.
        loader_ = std::make_unique<memos::Loader>();
        r = loader_->start(id, clip_);
        if (r != memos::Load::Ok) loader_.reset();
        else if (const Memo* m = memos::find(id)) clip_.notePeak(m->peakEstimate());
    } else {
        app.runBusy(settings().encryptData ? "Decrypting memo" : "Opening memo",
                    [&](const Progress& p) { r = memos::readAudio(id, clip_, p); });
    }
    if (r != memos::Load::Ok) {
        sound::play(Sfx::Error);
        app.toast(loadError(r));
        return false;
    }
    loadedId_ = id;
    return true;
}

void MemosScene::togglePlay(App& app, int id)
{
    if (id < 0) return;
    if (!audio_->canPlay()) {
        sound::play(Sfx::Error);
        app.toast("Sound isn't available (needs dspfirm.cdc)");
        return;
    }
    if (loadedId_ == id) {
        switch (audio_->state()) {
        case MemoAudio::State::Playing: audio_->pause(); return;
        case MemoAudio::State::Paused: audio_->resume(); return;
        case MemoAudio::State::Stopped: break;
        }
    }
    if (!ensureLoaded(app, id)) return;
    audio_->play(&clip_, 0);
}

void MemosScene::debugPlay(App& app)
{
    // Once the selected memo is compressed: play it from a quarter of the way.
    auto it = info_.find(selectedId());
    if (it == info_.end() || it->second.format != memos::Format::Opus) {
        debugPlay_ = true;
        return;
    }
    debugPlay_ = false;
    if (!ensureLoaded(app, selectedId())) return;
    audio_->play(&clip_, clip_.samples() / 4);
}

void MemosScene::skip(App& app, float seconds)
{
    const int id = selectedId();
    if (id < 0 || !audio_->canPlay()) return;
    if (loadedId_ != id || audio_->state() == MemoAudio::State::Stopped) {
        if (!ensureLoaded(app, id)) return;
        audio_->cue(&clip_, 0);
    }
    const long long pos = (long long)audio_->position() + (long long)(seconds * clip_.rate());
    audio_->seek((uint32_t)std::max(0LL, std::min(pos, (long long)clip_.samples())));
}

// =================================================================== menu
void MemosScene::options(App& app, int id)
{
    Memo* m = memos::find(id);
    if (!m) return;
    const bool playing = loadedId_ == id && audio_->state() == MemoAudio::State::Playing;
    std::vector<std::string> opts = {playing ? "Pause" : "Play", "Rename", "!Delete memo"};
    const bool old = oldCount() > 0;
    if (old) opts.push_back("Compress old memos...");
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(m->name, opts, [this, id](App& a, int choice) {
        Memo* x = memos::find(id);
        if (!x || choice < 0) return;
        if (choice == 3) {
            compressOld(a);
        } else if (choice == 0) {
            togglePlay(a, id);
        } else if (choice == 1) {
            a.push(std::make_unique<TextEditScene>(
                "Rename memo", x->name, TextEditScene::SingleLine, 48, [id](App&, bool saved, const std::string& text) {
                    Memo* y = memos::find(id);
                    const std::string name = trim(text);
                    if (!y || !saved || name.empty() || name == y->name) return;
                    y->name = name;
                    memos::save();
                }));
        } else {
            a.push(std::make_unique<DialogScene>("Delete memo?", "\"" + x->name + "\" will be removed.", "Delete",
                "Cancel", [this, id](App&, bool ok) {
                    if (!ok) return;
                    if (loadedId_ == id) unload();
                    memos::remove(id);
                    refresh();
                    lastSel_ = selectedId();
                }, true));
        }
    }));
}

// ================================================================= update
void MemosScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    const bool recTap = in.tappedIn(kRecX, kCtlY, kRecW, kCtlH);
    held_ = in.holdingIn(kStopX, kCtlY, kChipW, kCtlH) ? 0
          : in.holdingIn(kPlayX, kCtlY, kChipW, kCtlH) ? 1
          : in.holdingIn(kRecX, kCtlY, kRecW, kCtlH) ? 2 : -1;

    if (recording_) {
        if (audio_->recording()) {
            audio_->peaks(live_, kLiveBars);
            const bool leave = in.pressed(KEY_B) || backTap;
            const bool home = in.pressed(KEY_START);
            if (!(leave || home || in.pressed(KEY_A) || recTap)) return;
            audio_->stopRecording();
            finishRecording(app);
            if (recording_) return;   // the save failed: the retry dialog is up
            if (leave) { sound::play(Sfx::Close); app.pop(); }
            else if (home) app.goHome();
            return;
        }
        finishRecording(app);   // stopped by the limit, HOME/sleep or memory
        return;
    }

    pollCompression(app);
    if (debugPlay_) debugPlay(app);
    if (loader_ && loader_->failed()) {   // a compressed memo turned out damaged part-way
        unload();
        sound::play(Sfx::Error);
        app.toast(loadError(memos::Load::Corrupt));
    }

    const int picked = list_.update(in, dt, ListView::kBoth, false);
    const auto& all = memos::all();
    const int sel = selectedId();
    if (sel != lastSel_) {   // another memo selected: stop the one playing
        if (loadedId_ != sel) audio_->stop();
        lastSel_ = sel;
        scrubbing_ = false;
    }
    if (picked >= 0 && picked < (int)all.size()) {
        togglePlay(app, all[picked].id);
        return;
    }
    if (list_.longPressed() >= 0 && list_.longPressed() < (int)all.size()) {
        options(app, all[list_.longPressed()].id);
        return;
    }

    // Scrubbing: drag along the progress bar, the memo jumps there on release.
    if (sel >= 0 && in.touching && in.startedIn(0, kScrubY, 320, kScrubH)) {
        scrubbing_ = true;
        scrubFrac_ = std::clamp((in.x - kBarX) / kBarW, 0.0f, 1.0f);
    } else if (scrubbing_) {
        scrubbing_ = false;
        if (sel >= 0 && audio_->canPlay() && ensureLoaded(app, sel)) {
            const uint32_t to = (uint32_t)(scrubFrac_ * clip_.samples());
            if (audio_->state() == MemoAudio::State::Stopped) audio_->cue(&clip_, to);
            else audio_->seek(to);
        }
        return;
    }

    // Circle Pad left/right scrubs through the selected memo: the further it
    // is pushed, the faster (about 2x to 30x). Mostly-vertical pushes are
    // left to the list.
    {
        circlePosition cp;
        hidCircleRead(&cp);
        const int dx = cp.dx, ady = cp.dy < 0 ? -cp.dy : cp.dy;
        const int adx = dx < 0 ? -dx : dx;
        if (sel >= 0 && adx > 40 && adx > ady && audio_->canPlay()) {
            const float mag = std::clamp((adx - 40) / 116.0f, 0.0f, 1.0f);
            stickAcc_ += (dx < 0 ? -1.0f : 1.0f) * (2.0f + 28.0f * mag * mag) * dt;
            if (stickAcc_ >= 0.2f || stickAcc_ <= -0.2f) {   // a few seeks a second, not every frame
                skip(app, stickAcc_);
                stickAcc_ = 0;
            }
            return;
        }
        stickAcc_ = 0;
    }

    if (in.pressed(KEY_A) || recTap) {
        startRecording(app);   // no click: the mic would record it
    } else if (in.pressed(KEY_X) || in.tappedIn(kPlayX, kCtlY, kChipW, kCtlH)) {
        togglePlay(app, sel);
    } else if (in.tappedIn(kStopX, kCtlY, kChipW, kCtlH)) {
        audio_->stop();
    } else if (in.pressed(KEY_Y) && sel >= 0) {
        options(app, sel);
    } else if (in.repeated(KEY_DLEFT | KEY_L)) {
        skip(app, -kSkipSeconds);
    } else if (in.repeated(KEY_DRIGHT | KEY_R)) {
        skip(app, kSkipSeconds);
    } else if (in.pressed(KEY_B) || backTap) {
        if (audio_->state() != MemoAudio::State::Stopped && !backTap) {
            audio_->stop();   // B stops playback first; the back button always leaves
            return;
        }
        sound::play(Sfx::Close);
        app.pop();
    }
}

// ================================================================== drawing
void MemosScene::drawWave(Gfx& g, const std::vector<uint8_t>& bars, float x, float y, float w, float h, float played,
                          u32 on, u32 off) const
{
    const float mid = y + h * 0.5f;
    g.rect(x, mid, w, 1, fade(off, 0.6f));
    if (bars.empty()) return;
    const float step = w / bars.size();
    const float bw = std::max(1.0f, step - 0.6f);
    for (size_t i = 0; i < bars.size(); i++) {
        const float bh = std::max(1.0f, bars[i] / 255.0f * (h * 0.5f));
        const float bx = x + i * step;
        g.rect(bx, mid - bh, bw, bh * 2, (i + 0.5f) / bars.size() <= played ? on : off);
    }
}

void MemosScene::drawTop(Gfx& g)
{
    char buf[64];
    g.setDepth(depth::kPanel);
    drawPanel(g, 16, 30, 368, 200);
    g.setDepth(depth::kContent);

    if (recording_) {
        const uint32_t n = audio_->recordedSamples();
        const bool blink = (rtc::nowMs() / 500) % 2 == 0;
        g.circle(36, 49, 6, blink ? kDanger : fade(kDanger, 0.35f));
        g.text("Recording", 50, 38, 0.6f, kDanger);
        snprintf(buf, sizeof buf, "%s", duration(samplesMs(n)).c_str());
        g.setDepth(depth::kHero);
        g.text(buf, 368, 34, 0.9f, kInk, Align::Right);
        g.setDepth(depth::kContent);
        // Newest bars on the right, scrolling left.
        std::vector<uint8_t> bars(kLiveBars, 0);
        const size_t k = std::min(live_.size(), kLiveBars);
        std::copy(live_.end() - k, live_.end(), bars.end() - k);
        drawWave(g, bars, 28, 76, 344, 110, 1.0f, kAccentMemo, kInkSoft);
        const long long left = samplesMs(memofmt::kMaxSamples - std::min(n, memofmt::kMaxSamples));
        snprintf(buf, sizeof buf, "Limit 10 minutes  ·  %s left", duration(left).c_str());
        g.text(buf, 200, 198, 0.42f, kInkSoft, Align::Center);
        return;
    }

    if (memos::blocked()) {
        g.text("Memos can't be opened", 200, 104, 0.65f, kInkSoft, Align::Center);
        g.text("memos.json is locked or damaged", 200, 134, 0.45f, kInkSoft, Align::Center);
        return;
    }
    const Memo* m = memos::find(selectedId());
    if (!m) {
        drawIcon(g, IconId::Mic, 200, 92, 48, fade(kAccentMemo, 0.8f), ui(kWhite));
        g.text("No voice memos yet", 200, 128, 0.65f, kInkSoft, Align::Center);
        g.text("Press  or tap Record (up to 10 minutes)", 200, 158, 0.45f, kInkSoft, Align::Center);
        return;
    }

    g.textFit(m->name.c_str(), 30, 36, 340, 0.7f, kInk);
    {   // when, and how it's stored
        std::string line = when(m->created);
        const memos::CompressState cs = memos::compressState();
        auto it = info_.find(m->id);
        if (cs.id == m->id) {
            snprintf(buf, sizeof buf, "  \u00B7  Compressing %d%%", (int)(cs.progress * 100));
            line += buf;
        } else if (it != info_.end() && it->second.format != memos::Format::Missing) {
            line += "  \u00B7  " + sizeText(it->second.bytes);
            if (it->second.format == memos::Format::Pcm) line += m->pack ? " (to compress)" : " (uncompressed)";
        }
        g.text(line.c_str(), 30, 62, 0.42f, kInkSoft);
    }
    g.text(duration(m->durationMs()).c_str(), 370, 62, 0.42f, kInkSoft, Align::Right);

    const bool loaded = loadedId_ == m->id;
    const MemoAudio::State st = loaded ? audio_->state() : MemoAudio::State::Stopped;
    float frac = 0;
    if (loaded && st != MemoAudio::State::Stopped && clip_.samples())
        frac = (float)audio_->position() / clip_.samples();
    if (scrubbing_) frac = scrubFrac_;
    drawWave(g, m->wave, 28, 86, 344, 100, frac, kAccentMemo, fade(kInkSoft, 0.55f));
    if (frac > 0 || st != MemoAudio::State::Stopped) {
        const float px = 28 + 344 * frac;
        g.rect(px - 1, 82, 2, 108, kInk);
    }
    const char* state = scrubbing_ ? "Seeking" : st == MemoAudio::State::Playing ? (audio_->waiting() ? "Loading..." : "Playing")
                      : st == MemoAudio::State::Paused ? "Paused" : " Play    Options";
    snprintf(buf, sizeof buf, "%s / %s", duration((long long)(frac * m->durationMs())).c_str(),
             duration(m->durationMs()).c_str());
    g.text(buf, 30, 200, 0.45f, kInk);
    g.text(state, 370, 200, 0.42f, kInkSoft, Align::Right);
}

void MemosScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    char buf[64];
    const auto& all = memos::all();

    if (recording_) {
        const uint32_t n = audio_->recordedSamples();
        g.text("Recording...", kBackRight + 4, 9, 0.5f, kDanger);
        drawPanel(g, 6, kListY, 308, kListH + 6);   // ends above the progress bar's time labels
        g.text(duration(samplesMs(n)).c_str(), 160, kListY + 8, 1.2f, kInk, Align::Center);
        g.text("of 10:00 max", 160, kListY + 50, 0.42f, kInkSoft, Align::Center);
        // Level meter: 24 segments, green to amber to red.
        const float level = audio_->level();
        constexpr int kSegs = 24;
        const float sx = 22, sw = 276, segW = sw / kSegs;
        for (int i = 0; i < kSegs; i++) {
            const float t = (i + 0.5f) / kSegs;
            const u32 c = t < 0.65f ? kGood : t < 0.85f ? hex(0xF2A516) : kDanger;
            g.roundRect(sx + i * segW + 1, kListY + 80, segW - 2, 18, 2, t <= level ? c : fade(kInkSoft, 0.18f));
        }
        g.text("Level", sx, kListY + 102, 0.38f, kInkSoft);
    } else {
        if (!all.empty()) {
            snprintf(buf, sizeof buf, "%d memo%s", (int)all.size(), all.size() == 1 ? "" : "s");
            g.text(buf, kBackRight + 4, 9, 0.48f, kInkSoft);
        }
        if (all.empty() || memos::blocked()) {
            g.text("Max 10 min each", 314, 9, 0.42f, kInkSoft, Align::Right);
        } else {   // how to use the list: double tap plays, Y (or hold) for the menu
            const float ps = 0.42f;
            const float pw = g.textWidth("\uE003", ps * 1.3f) + 4 + g.textWidth("Options", ps);
            const float tw = g.textWidth("Double tap: play  \u00B7  ", ps);
            const float px = 314 - pw;
            g.text("Double tap: play  \u00B7  ", px - tw, 9, ps, kInkSoft);
            drawPrompt(g, px, 9, "\uE003", "Options", kInkSoft, ps);
        }
        if (memos::blocked()) {
            drawEmptyState(g, 160, kListY + kListH * 0.5f, "Can't open memos", "Locked or damaged");
        } else if (all.empty()) {
            drawEmptyState(g, 160, kListY + kListH * 0.5f, "No memos", "Tap Record to make one");
        } else {
            const int pressed = list_.pressedRow();
            const bool playing = audio_->state() == MemoAudio::State::Playing;
            list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
                const Memo& m = all[i];
                const u32 bg = sel ? ui(hex(0xFFFFFF)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90)));
                g.roundRect(x + 2, y + 2, w - 10, h - 4, 10, bg);
                if (sel) g.roundRect(x + 2, y + 2, 4, h - 4, 2, kAccentMemo);
                float tx = x + 12;
                if (m.id == loadedId_ && playing) {
                    drawIcon(g, IconId::Play, tx + 6, y + 12, 14, kAccentMemo, withAlpha(bg, 0xFF));
                    tx += 16;
                }
                g.clip(x, y, w - 64, h);
                g.text(m.name.c_str(), tx, y + 3, 0.5f, kInk);
                g.text(when(m.created).c_str(), x + 12, y + 20, 0.38f, kInkSoft);
                g.unclip();
                g.text(duration(m.durationMs()).c_str(), x + w - 16, y + 10, 0.45f, kInkSoft, Align::Right);
            });
        }
    }

    // Progress bar for the selected memo.
    const Memo* m = recording_ ? nullptr : memos::find(selectedId());
    float frac = 0;
    long long total = m ? m->durationMs() : 0;
    if (m && loadedId_ == m->id && audio_->state() != MemoAudio::State::Stopped && clip_.samples())
        frac = (float)audio_->position() / clip_.samples();
    if (scrubbing_) frac = scrubFrac_;
    g.text(duration((long long)(frac * total)).c_str(), kBarX - 8, kBarY - 9, 0.42f, m ? kInk : kInkSoft, Align::Right);
    g.text(duration(total).c_str(), kBarX + kBarW + 8, kBarY - 9, 0.42f, kInkSoft);
    g.roundRect(kBarX, kBarY - 3, kBarW, 6, 3, fade(kInkSoft, 0.3f));
    if (frac > 0) g.roundRect(kBarX, kBarY - 3, std::max(6.0f, kBarW * frac), 6, 3, kAccentMemo);
    if (m) {
        const float kx = kBarX + kBarW * frac;
        g.circle(kx, kBarY, scrubbing_ ? 9 : 7, kShadow);
        g.circle(kx, kBarY, scrubbing_ ? 8 : 6, ui(hex(0xFFFFFF)));
        g.circle(kx, kBarY, 3, kAccentMemo);
    }

    // Transport.
    const bool playing = m && loadedId_ == m->id && audio_->state() == MemoAudio::State::Playing;
    drawIconChip(g, kStopX, kCtlY + 2, kChipW, kCtlH - 4, IconId::Stop, false, held_ == 0, kAccentMemo);
    drawIconChip(g, kPlayX, kCtlY + 2, kChipW, kCtlH - 4, playing ? IconId::Pause : IconId::Play, m != nullptr,
                 held_ == 1, kAccentMemo);

    drawButton(g, kRecX, kCtlY, kRecW, kCtlH, "", held_ == 2, kDanger);
    const float lift = held_ == 2 ? 0.0f : 2.0f;
    const float cy = kCtlY + 2 - lift + kCtlH * 0.5f;
    const char* label = recording_ ? " Stop" : " Record";
    const float tw = g.textWidth(label, 0.6f);
    const float left = kRecX + (kRecW - (26 + 6 + tw)) * 0.5f;
    drawIcon(g, recording_ ? IconId::Stop : IconId::Mic, left + 13, cy, 26, kWhite, kDanger);
    g.text(label, left + 32, cy - g.lineHeight(0.6f) * 0.5f, 0.6f, kWhite);
}
