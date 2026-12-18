#include "core/App.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "apps/MemoStore.hpp"
#include "apps/Services.hpp"
#include "core/AppVault.hpp"
#include "core/Backlight.hpp"
#include "core/BatteryWatch.hpp"
#include "core/Clipboard.hpp"
#include "core/Clock.hpp"
#include "core/ConsoleDefaults.hpp"
#include "core/Crypto.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Json.hpp"
#include "core/Lock.hpp"
#include "core/SecureMem.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "hw/HandwritingStore.hpp"
#include "ui/Focus.hpp"
#include "scenes/LauncherScene.hpp"
#include "scenes/LockScene.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

namespace {
constexpr float kSceneSeconds = 0.32f;
constexpr float kOverlaySeconds = 0.24f;
constexpr float kToastSeconds = 1.8f;
constexpr float kToastScale = 0.5f;
constexpr int kMaxDrawObjects = 8192;
constexpr float kOverlayDim = 0.45f;

constexpr s64 kBusyDelayNs = 150 * 1000000LL;   // quicker work shows no popup

float smoothstep(float t) { return t * t * (3.0f - 2.0f * t); }

struct BusyJob {
    const busy::Work* work;
    Progress progress;
    LightEvent done;
};

void busyMain(void* p)
{
    BusyJob* job = (BusyJob*)p;
    (*job->work)(job->progress);
    LightEvent_Signal(&job->done);
}

busy::Runner g_busyRunner = nullptr;
void* g_busyCtx = nullptr;
}

namespace busy {
void run(const char* title, const Work& work)
{
    if (g_busyRunner) g_busyRunner(g_busyCtx, title, work);
    else work(Progress());
}

void setRunner(Runner runner, void* ctx)
{
    g_busyRunner = runner;
    g_busyCtx = ctx;
}
} // namespace busy

bool App::init()
{
    // Before any thread uses jansson (the storage writer, Transfer): every
    // block it frees is zeroed first (core/SecureMem.hpp).
    json::useZeroingAllocator();
    LightLock_Init(&toastLock_);
    gfxInitDefault();
    gfxSet3D(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(kMaxDrawObjects);
    C2D_Prepare();

    topLeft_ = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    topRight_ = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    bottom_ = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);

    osSetSpeedupEnable(true);   // New 3DS: 804 MHz + L2 cache (handwriting recognition benefits)
    romfsOk_ = R_SUCCEEDED(romfsInit());
    storage::init();
    settings().load();
    consoledefaults::applyOnFirstRun();   // 12/24-hour, date order, currency from the console's settings
    date::setDayFirst(settings().dayFirst);
    hwstore::preload();   // dictionary for word suggestions/handwriting, in the background
    crypto::init();
    sound::init();
    backlight::init();
    services::init();
    status_.init();
    gfx_.init();
    busy::setRunner([](void* app, const char* title, const busy::Work& work) { ((App*)app)->runBusy(title, work); }, this);
    hidSetRepeatParameters(18, 5);   // frames before repeat, frames between repeats

    stack_.push_back(std::make_unique<LauncherScene>());
    debugAutoOpen(*this);
    // Locked from the start: placed directly on the stack, so nothing behind
    // it is ever shown (and encrypted data isn't loaded until it's unlocked).
    if (lock::enabled()) stack_.push_back(std::make_unique<LockScene>(LockScene::Unlock, lock::type()));
    aptHook(&aptHook_, aptCallback, this);
    storage::trace("started");
    return true;
}

void App::fini()
{
    storage::trace("closing");
    clipboard::clear();   // never kept: not even a copied note outlives Folio
    aptUnhook(&aptHook_);
    busy::setRunner(nullptr, nullptr);
    tr_.leaving.reset();
    ops_.clear();
    stack_.clear();   // scenes may save as they close
    memos::stopCompressing();   // an unfinished one is done again next time (the .wav stays)
    storage::shutdown();
    storage::trace("closing: saved");
    hwstore::finishPreload();

    gfx_.fini();
    status_.fini();
    sound::fini();
    backlight::fini();
    crypto::fini();
    storage::trace("closing: services stopped");
    if (romfsOk_) romfsExit();
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

void App::run()
{
    u64 last = rtc::nowMs();
    while (running_ && aptMainLoop()) {
        u64 now = rtc::nowMs();
        // Clamp so a long sleep doesn't cause one giant animation step.
        float dt = std::clamp((float)(now - last) / 1000.0f, 0.0f, 0.1f);
        last = now;

        input_.scan();
        status_.poll(now);
        update(dt);
        render();
    }
}

void App::push(std::unique_ptr<Scene> scene)
{
    if (scene) ops_.push_back(Op{std::move(scene)});
}

void App::pop()
{
    ops_.push_back(Op{nullptr});
}

void App::goHome()
{
    sound::play(Sfx::Close);
    // Drop everything between the launcher and the top instantly, then
    // animate the final step back to the launcher.
    while (stack_.size() > 2) stack_.erase(stack_.end() - 2);
    pop();
}

void App::toast(const char* message)
{
    // Any thread may call this (busy work too): the text is wrapped when it's
    // drawn, on the main thread, and the lock keeps the two apart.
    LightLock_Lock(&toastLock_);
    secmem::wipe(toastMsg_);
    toastMsg_ = message;
    toastWrapped_ = false;
    // Longer messages wrap onto more lines and stay up longer (about 45
    // characters a line).
    const size_t len = toastMsg_.size();
    toastTime_ = kToastSeconds + (len > 90 ? 2.8f : len > 45 ? 1.4f : 0.0f);
    if (debugFlag("/holdtoast")) toastTime_ = 1e6f;   // screenshots
    LightLock_Unlock(&toastLock_);
}

void App::wrapToast()
{
    for (std::string& l : toastLines_) secmem::wipe(l);
    toastLines_.clear();
    toastWrapped_ = true;
    constexpr float kMaxW = 280;
    if (gfx_.textWidth(toastMsg_.c_str(), kToastScale) <= kMaxW) {
        toastLines_.push_back(toastMsg_);
        return;
    }
    // By words (a single long word gets a line of its own).
    std::string line, word;
    auto addWord = [&]() {
        if (word.empty()) return;
        const std::string tryLine = line.empty() ? word : line + " " + word;
        if (!line.empty() && gfx_.textWidth(tryLine.c_str(), kToastScale) > kMaxW) {
            toastLines_.push_back(line);
            line = word;
        } else {
            line = tryLine;
        }
        word.clear();
    };
    for (char c : toastMsg_) {
        if (c == ' ') addWord();
        else word += c;
    }
    addWord();
    if (!line.empty()) toastLines_.push_back(line);
    if (toastLines_.size() > 3) toastLines_.resize(3);
    secmem::wipe(line);
}

void App::runBusy(const char* title, const busy::Work& work)
{
    // Called by busy work itself (it's already behind the popup), or while
    // drawing (a frame can't start inside another): just run it.
    if (working_ || rendering_) { work(Progress()); return; }

    std::atomic<int> permille{-1};
    BusyJob job{&work, Progress(&permille), {}};
    LightEvent_Init(&job.done, RESET_STICKY);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    // Lower priority than the UI, same core (like the SD writer): it runs
    // whenever the popup waits for the next frame.
    Thread thread = threadCreate(busyMain, &job, 64 * 1024, prio + 1, -2, false);
    if (!thread) { work(job.progress); return; }
    working_ = true;

    if (LightEvent_WaitTimeout(&job.done, kBusyDelayNs) != 0) {
        busy_ = Busy{};
        busy_.active = true;
        busy_.title = title;
        if (popupOnScreen_) busy_.shown = 1.0f;   // straight after another one: don't fade in again
        u64 last = rtc::nowMs();
        while (!LightEvent_TryWait(&job.done)) {
            const u64 now = rtc::nowMs();
            const float dt = std::clamp((float)(now - last) / 1000.0f, 0.0f, 0.1f);
            last = now;
            time_ += dt;
            busy_.shown += dt;
            const int p = permille.load();
            if (p >= 0) {
                const float target = p / 1000.0f;
                busy_.bar = busy_.bar < 0 ? target : busy_.bar + (target - busy_.bar) * std::min(1.0f, dt * 12.0f);
            }
            input_.scan();   // presses made meanwhile are dropped, not replayed afterwards
            render();
        }
        busy_ = Busy{};
    }
    threadJoin(thread, U64_MAX);
    threadFree(thread);
    working_ = false;
}

void App::aptCallback(APT_HookType hook, void* param)
{
    App* app = (App*)param;
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONEXIT) {
        // The console may be switched off from here: get saves onto the card,
        // but never hold up HOME or sleep for long.
        storage::flushFor(2000);
        backlight::suspend();   // HOME and other apps get the user's brightness
        if (!app->awayStartMs_) app->awayStartMs_ = rtc::nowMs();
        if (hook == APTHOOK_ONSLEEP) app->slept_ = true;
    } else if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP) {
        app->backFromAway_ = true;
    }
}

void App::lockNow()
{
    if (!lock::enabled() || lock::showing()) return;
    lock::setShowing(true);   // set now, so a second request this frame is ignored
    push(std::make_unique<LockScene>(LockScene::Unlock, lock::type()));
}

void App::update(float dt)
{
    time_ += dt;
    // Apps with their own password lock themselves after sleep, HOME or
    // 2 minutes idle whatever is on top (their data is wiped right then, see
    // AppVault::setOnLock). Dialogs, sheets and editors over the app may show
    // its data: they close too, before anything else this frame (the lock
    // screen pushed below comes after them).
    if (AppVault::tickAll(input_.down || input_.touching || input_.held) && ops_.empty()) {
        for (size_t i = stack_.size(); i > 1 && stack_[i - 1]->isOverlay(); i--) pop();
    }
    // Lowest brightness while nightstand is on top (an alarm over it, or
    // leaving it, brings the user's brightness back).
    backlight::setDim(!stack_.empty() && stack_.back()->dimsScreens());
    backlight::setBright(!stack_.empty() && stack_.back()->showsCodeToScan());
    {
        int want = settings().theme;
        if (want == 2) {
            const int h = rtc::now().hour;
            want = (h >= 20 || h < 7) ? 1 : 0;
        }
        if ((want == 1) != theme::g_dark) theme::applyTheme(want);
    }
    date::setDayFirst(settings().dayFirst);
    if (backFromAway_) {
        backFromAway_ = false;
        const u64 away = awayStartMs_ ? rtc::nowMs() - awayStartMs_ : 0;
        awayStartMs_ = 0;
        // "Lock when the lid closes": sleep only comes from closing the lid.
        const bool lid = slept_ && settings().lockOnLid;
        slept_ = false;
        if (lid || away >= (u64)settings().lockAfterMinutes * 60000ULL) lockNow();
    }
    // The lid closed without the console sleeping (sleep is held off while
    // the nightstand is up): lock now, if asked to.
    if (status_.lidOpen() != lidWasOpen_) {
        lidWasOpen_ = status_.lidOpen();
        if (!lidWasOpen_ && settings().lockOnLid) lockNow();
    }
    clipboard::tick();   // a copied password goes after 60 seconds
    if (secmem::takeScrubRequest()) gfx_.scrubText();   // something secret was on screen
    LightLock_Lock(&toastLock_);
    if (toastTime_ > 0 && (toastTime_ -= dt) <= 0) {   // it can name a login or account
        secmem::wipe(toastMsg_);
        for (std::string& l : toastLines_) secmem::wipe(l);
        toastLines_.clear();
    }
    LightLock_Unlock(&toastLock_);
    services::tick(*this);
    // Battery low: offer a backup, but not over the lock screen, an alarm,
    // another question, the nightstand (at night) or mid-transition.
    battery::tick(*this, status_,
                  ops_.empty() && !tr_.active && !lock::showing() && !services::ringShowing() && !stack_.empty() &&
                      !stack_.back()->isOverlay() && !stack_.back()->dimsScreens());

    // C-stick quick menu: on the launcher and wherever START could leave the
    // screen, never over the lock screen. While it's up the scene gets no input.
    const bool quickOk = !tr_.active && ops_.empty() && !lock::showing()
                         && (stack_.size() == 1 || !stack_.back()->handlesStart());
    if (radial_.update(*this, input_, dt, quickOk)) return;

    if (tr_.active) {
        // Input is ignored mid-transition so taps can't land on a moving scene.
        tr_.t += dt / (tr_.overlay ? kOverlaySeconds : kSceneSeconds);
        if (tr_.t < 1.0f) return;
        bool wasPop = tr_.isPop;
        tr_ = Transition{};
        if (wasPop && !stack_.empty() && ops_.empty()) stack_.back()->onResume(*this);
    }

    if (!ops_.empty()) {
        startNextOp();
        return;
    }
    Scene* top = stack_.back().get();
    if (stack_.size() > 1 && input_.pressed(KEY_START) && !top->handlesStart()) {
        goHome();
        return;
    }
    if (top != focusScene_) { focus::reset(); focusScene_ = top; }
    const Input in = focus::filter(input_, top->usesFocus());
    top->update(*this, in, dt);
    if (!ops_.empty()) startNextOp();
}

void App::startNextOp()
{
    Op op = std::move(ops_.front());
    ops_.pop_front();

    tr_ = Transition{};
    if (op.scene) {
        tr_.from = stack_.empty() ? nullptr : stack_.back().get();
        tr_.overlay = op.scene->isOverlay();
        stack_.push_back(std::move(op.scene));
        tr_.active = tr_.from != nullptr;
    } else {
        if (stack_.size() <= 1) return;   // never pop the launcher
        tr_.leaving = std::move(stack_.back());
        stack_.pop_back();
        tr_.from = tr_.leaving.get();
        tr_.overlay = tr_.from->isOverlay();
        tr_.isPop = true;
        tr_.active = true;
    }
}

void App::render()
{
    rendering_ = true;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    gfx_.beginFrame();
    if (!busy_.active) for (auto& s : stack_) s->drawOffscreen(gfx_);

    // A QR code for a camera is drawn flat, with the 3D (and its parallax
    // barrier, which halves what the camera sees) off.
    const bool flat = !stack_.empty() && stack_.back()->showsCodeToScan();
    if (flat != flat_) { gfxSet3D(!flat); flat_ = flat; }
    const float slider = flat ? 0.0f : osGet3DSliderState();
    gfx_.beginScreen(topLeft_, true, slider, theme::kBgTop1);
    drawScreen(true);
    if (slider > 0.0f) {
        gfx_.beginScreen(topRight_, true, -slider, theme::kBgTop1);
        drawScreen(true);
    }

    gfx_.beginScreen(bottom_, false, 0.0f, theme::kBgBottom1);
    drawScreen(false);

    C3D_FrameEnd(0);
    popupOnScreen_ = busy_.active;
    rendering_ = false;
}

void App::drawScene(Scene& scene, bool top)
{
    if (top) {
        scene.drawTop(gfx_);
    } else {
        // The top scene's controls are recorded for D-pad focus.
        const bool active = !tr_.active && !stack_.empty() && &scene == stack_.back().get();
        if (active) focus::beginRecording();
        scene.drawBottom(gfx_);
        if (active) {
            focus::endRecording();
            gfx_.setDepth(0.0f);
            gfx_.resetClip();
            if (scene.usesFocus()) focus::draw(gfx_);
        }
    }
    gfx_.setDepth(0.0f);
    gfx_.resetClip();
}

void App::drawDim(float amount)
{
    if (amount <= 0) return;
    gfx_.rect(0, 0, gfx_.width(), gfx_.height(), theme::fade(theme::hex(0x0E1A26, 0xFF), amount));
}

void App::drawBusy()
{
    using namespace theme;
    const float a = std::min(1.0f, busy_.shown / 0.2f);   // fades in
    const float w = 264, h = 92;
    const float x = (gfx_.width() - w) * 0.5f, y = (gfx_.height() - h) * 0.5f;
    gfx_.setDepth(depth::kPanel);
    gfx_.roundRect(x, y + 3, w, h, 16, fade(kShadow, a));
    gfx_.roundRectV(x, y, w, h, 16, fade(ui(hex(0xFFFFFF, 0xF6)), a), fade(ui(hex(0xEEF3F8, 0xF6)), a));
    gfx_.setDepth(depth::kContent);

    // Spinner: a ring of dots with a bright head going round.
    constexpr int kDots = 10;
    const float cx = x + 36, cy = y + h * 0.5f, head = time_ * 1.2f * kDots;
    for (int i = 0; i < kDots; i++) {
        const float ang = (float)i / kDots * 2.0f * (float)M_PI - (float)M_PI * 0.5f;
        float behind = fmodf(head - i, (float)kDots);
        if (behind < 0) behind += kDots;
        gfx_.circle(cx + cosf(ang) * 14, cy + sinf(ang) * 14, 2.8f,
                    fade(kAccentDeep, a * (1.0f - 0.85f * behind / kDots)));
    }

    const float tx = x + 64, avail = w - 64 - 16;
    const bool hasBar = busy_.bar >= 0;
    float scale = 0.55f;
    const float tw = gfx_.textWidth(busy_.title, scale);
    if (tw > avail) scale *= avail / tw;
    const float ty = hasBar ? y + 14 : y + 24;
    gfx_.text(busy_.title, tx, ty, scale, fade(kInk, a));
    if (!hasBar) {
        gfx_.text("Please wait...", tx, ty + 24, 0.45f, fade(kInkSoft, a));
        return;
    }
    char pct[16];
    snprintf(pct, sizeof pct, "%d%%", (int)(busy_.bar * 100.0f + 0.5f));
    gfx_.text(pct, tx, ty + 24, 0.45f, fade(kInkSoft, a));
    const float by = y + h - 24;
    gfx_.roundRect(tx, by, avail, 8, 4, fade(inkA(0x1C), a));
    gfx_.roundRect(tx, by, std::max(8.0f, avail * std::min(1.0f, busy_.bar)), 8, 4, fade(kAccentDeep, a));
}

void App::drawLayer(size_t index, bool top)
{
    Scene& s = *stack_[index];
    if (s.isOverlay() && index > 0) {
        drawLayer(index - 1, top);
        drawDim(kOverlayDim);
    }
    drawScene(s, top);
}

void App::drawScreen(bool top)
{
    gfx_.setDepth(theme::depth::kBackground);
    drawBackdrop(gfx_, time_);
    gfx_.setDepth(0.0f);
    if (busy_.active) {   // scenes may be mid-change: only the popup is drawn
        drawBusy();
        return;
    }

    if (tr_.active && tr_.overlay) {
        // Overlay slides up from below while the scene underneath dims.
        Scene* moving = tr_.isPop ? tr_.from : stack_.back().get();
        size_t base = tr_.isPop ? stack_.size() - 1 : stack_.size() - 2;
        float p = smoothstep(std::min(1.0f, tr_.t));
        if (tr_.isPop) p = 1.0f - p;
        drawLayer(base, top);
        drawDim(kOverlayDim * p);
        C2D_ViewTranslate(0, (1.0f - p) * gfx_.height());
        drawScene(*moving, top);
        C2D_ViewReset();
    } else if (tr_.active) {
        // First half: the old scene zooms and fades out. Second half: the new
        // one zooms into place. Pushing zooms "inward", popping "outward".
        const bool firstHalf = tr_.t < 0.5f;
        const float local = smoothstep(firstHalf ? tr_.t * 2.0f : (tr_.t - 0.5f) * 2.0f);
        const float zoom = 0.06f;
        float scale, veil;
        if (firstHalf) {
            scale = tr_.isPop ? 1.0f - zoom * local : 1.0f + zoom * local;
            veil = local;
        } else {
            scale = tr_.isPop ? 1.0f + zoom * (1.0f - local) : 1.0f - zoom * (1.0f - local);
            veil = 1.0f - local;
        }

        const float cx = gfx_.width() * 0.5f, cy = gfx_.height() * 0.5f;
        C2D_ViewTranslate(cx, cy);
        C2D_ViewScale(scale, scale);
        C2D_ViewTranslate(-cx, -cy);
        if (firstHalf) {
            // `from` is either the old top (push) or the popped scene (pop).
            if (!tr_.isPop && stack_.size() >= 2) drawLayer(stack_.size() - 2, top);
            else drawScene(*tr_.from, top);
        } else {
            drawLayer(stack_.size() - 1, top);
        }
        C2D_ViewReset();

        gfx_.setDepth(theme::depth::kBackground);
        drawBackdrop(gfx_, time_, veil);
        gfx_.setDepth(0.0f);
    } else if (!stack_.empty()) {
        drawLayer(stack_.size() - 1, top);
    }

    if (top) {
        Scene* titled = stack_.back().get();
        if (tr_.active && !tr_.overlay && tr_.t < 0.5f) titled = tr_.from;
        // Overlays keep the title of the scene they cover.
        for (size_t i = stack_.size(); titled->isOverlay() && i-- > 0;) titled = stack_[i].get();
        if (titled->showsStatusBar()) drawStatusBar(gfx_, titled->title(), status_);
    } else if (toastTime_ > 0) {
        drawToast();
    }
    radial_.draw(gfx_, *this);
}

void App::drawToast()
{
    LightLock_Lock(&toastLock_);
    if (toastTime_ > 0) {
        if (!toastWrapped_) wrapToast();
        const float a = std::min(1.0f, toastTime_ / 0.3f);
        const float scale = kToastScale;
        float w = 0;
        for (const std::string& l : toastLines_) w = std::max(w, gfx_.textWidth(l.c_str(), scale));
        w += 28;
        const int lines = std::max(1, (int)toastLines_.size());
        const float lh = gfx_.lineHeight(scale) * 0.92f;
        const float h = 26 + (lines - 1) * lh, x = (Gfx::kBottomW - w) * 0.5f, y = 194 - h;   // grows upward
        const float r = lines > 1 ? 10 : 13;
        gfx_.roundRect(x, y + 2, w, h, r, theme::fade(theme::kShadow, a));
        gfx_.roundRect(x, y, w, h, r, theme::fade(theme::hex(0x24303C, 0xE6), a));
        float ty = y + (26 - gfx_.lineHeight(scale)) * 0.5f;
        for (const std::string& l : toastLines_) {
            gfx_.text(l.c_str(), Gfx::kBottomW * 0.5f, ty, scale, theme::fade(theme::kWhite, a), Align::Center);
            ty += lh;
        }
    }
    LightLock_Unlock(&toastLock_);
}
