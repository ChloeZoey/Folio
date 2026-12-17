#include "scenes/ActionSheetScene.hpp"

#include <3ds.h>
#include <algorithm>

#include "core/App.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr float kRowH = 34, kPadX = 14, kRowW = 320 - 2 * kPadX;
}

ActionSheetScene::ActionSheetScene(std::string title, std::vector<std::string> options, Callback onPick)
    : title_(std::move(title)), options_(std::move(options)), onPick_(std::move(onPick))
{
}

ActionSheetScene::ActionSheetScene(std::string title, std::vector<std::string> options, int current, Callback onPick)
    : ActionSheetScene(std::move(title), std::move(options), std::move(onPick))
{
    if (current >= 0 && current < (int)options_.size()) {
        options_[current] += "  \u2713";
        selected_ = current;
    }
}

float ActionSheetScene::rowY(int i) const
{
    // Rows stack up from the bottom: options, then a gap, then Cancel.
    const int n = (int)options_.size();
    return 240 - 8 - kRowH - 8 - (n - i) * kRowH;
}

void ActionSheetScene::close(App& app, int choice)
{
    if (closed_) return;
    closed_ = true;
    sound::play(choice >= 0 ? Sfx::Tap : Sfx::Close);
    app.pop();
    if (onPick_) onPick_(app, choice);
}

void ActionSheetScene::update(App& app, const Input& in, float)
{
    const int n = (int)options_.size();
    if (in.repeated(KEY_UP)) selected_ = std::max(0, selected_ - 1);
    if (in.repeated(KEY_DOWN)) selected_ = std::min(n - 1, selected_ + 1);

    held_ = -1;
    for (int i = 0; i < n; i++) {
        if (in.holdingIn(kPadX, rowY(i), kRowW, kRowH)) held_ = i;
        if (in.tappedIn(kPadX, rowY(i), kRowW, kRowH)) { close(app, i); return; }
    }
    const float cancelY = 240 - 8 - kRowH;
    if (in.holdingIn(kPadX, cancelY, kRowW, kRowH)) held_ = n;
    if (in.pressed(KEY_A)) close(app, selected_);
    else if (in.pressed(KEY_B) || in.tappedIn(kPadX, cancelY, kRowW, kRowH)) close(app, -1);
    else if (in.tap && in.y < rowY(0) - 24) close(app, -1);   // tap outside
}

void ActionSheetScene::drawBottom(Gfx& g)
{
    const int n = (int)options_.size();
    const float top = rowY(0);
    g.text(title_.c_str(), 160, top - 22, 0.5f, hex(0xFFFFFF, 0xE0), Align::Center);

    g.roundRect(kPadX, top + 2, kRowW, n * kRowH, 12, kShadow);
    g.roundRect(kPadX, top, kRowW, n * kRowH, 12, ui(hex(0xFFFFFF, 0xF4)));
    for (int i = 0; i < n; i++) {
        const float y = rowY(i);
        if (i == held_ || i == selected_)
            g.rect(kPadX + 4, y + 2, kRowW - 8, kRowH - 4, i == held_ ? ui(hex(0xDCE6EF)) : fade(kAccent, 0.14f));
        if (i > 0) g.rect(kPadX + 10, y, kRowW - 20, 1, inkA(0x14));
        std::string label = options_[i];
        const bool danger = !label.empty() && label[0] == '!';
        if (danger) label = label.substr(1);
        g.text(label.c_str(), 160, y + (kRowH - g.lineHeight(0.55f)) * 0.5f, 0.55f,
               danger ? kDanger : kAccentDeep, Align::Center);
    }

    const float cy = 240 - 8 - kRowH;
    g.roundRect(kPadX, cy + 2, kRowW, kRowH, 12, kShadow);
    g.roundRect(kPadX, cy, kRowW, kRowH, 12, held_ == n ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xF8)));
    g.text("Cancel", 160, cy + (kRowH - g.lineHeight(0.58f)) * 0.5f, 0.58f, kInk, Align::Center);
}
