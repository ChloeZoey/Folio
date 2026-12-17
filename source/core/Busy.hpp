#pragma once
// Slow work (key derivation, re-encrypting everything, backups) runs on a
// worker thread while App shows a "please wait" popup, so the app never looks
// frozen. See App::runBusy; busy::run is the same for code without an App.
//
// Progress is how the work reports how far along it is: set() takes 0..1 and
// part() hands a share of the bar to a step, which then reports 0..1 of its
// own. A default-constructed Progress reports nowhere, so functions can take
// one as an optional argument.

#include <atomic>
#include <functional>

class Progress {
public:
    Progress() = default;
    explicit Progress(std::atomic<int>* permille) : sink_(permille) {}

    void set(float fraction) const
    {
        if (!sink_) return;
        if (fraction < 0.0f) fraction = 0.0f;
        if (fraction > 1.0f) fraction = 1.0f;
        sink_->store((int)((from_ + (to_ - from_) * fraction) * 1000.0f));
    }
    void step(int done, int total) const { if (total > 0) set((float)done / (float)total); }

    // The share from..to (fractions of this one) of the bar.
    Progress part(float from, float to) const
    {
        Progress p(*this);
        p.from_ = from_ + (to_ - from_) * from;
        p.to_ = from_ + (to_ - from_) * to;
        return p;
    }

private:
    std::atomic<int>* sink_ = nullptr;   // permille done; < 0 until the work reports any
    float from_ = 0.0f, to_ = 1.0f;
};

namespace busy {

using Work = std::function<void(const Progress&)>;
using Runner = void (*)(void* ctx, const char* title, const Work& work);

// Runs `work` behind the popup when an App is running (App::runBusy), or
// right away otherwise. Returns once it's done.
void run(const char* title, const Work& work);
void setRunner(Runner runner, void* ctx);   // App installs itself

} // namespace busy
