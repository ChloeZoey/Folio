#include "scenes/ActionSheetScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>

#include "core/App.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr float kRowH = 34, kPadX = 14, kRowW = 320 - 2 * kPadX;
constexpr float kTitleH = 26;   // room above the options for the title
constexpr float kCheckW = 26;   // room at the right of a row for the tick
}

ActionSheetScene::ActionSheetScene(std::string title, std::vector<std::string> options, Callback onPick)
    : title_(std::move(title)), options_(std::move(options)), onPick_(std::move(onPick))
{
}

ActionSheetScene::ActionSheetScene(std::string title, std::vector<std::string> options, int current, Callback onPick)
    : ActionSheetScene(std::move(title), std::move(options), std::move(onPick))
{
    if (current >= 0 && current < (int)options_.size()) {
        current_ = current;
        selected_ = current;
    }
}

float ActionSheetScene::rowH() const
{
    // Full-height rows while they fit under the title, shorter ones after.
    const int n = std::max(1, (int)options_.size());
    const float room = 240 - 8 - kRowH - 8 - kTitleH;
    return std::max(22.0f, std::min(kRowH, std::floor(room / n)));
}

float ActionSheetScene::rowY(int i) const
{
    // Rows stack up from the bottom: options, then a gap, then Cancel.
    const int n = (int)options_.size();
    return 240 - 8 - kRowH - 8 - (n - i) * rowH();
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
    const float h = rowH();
    for (int i = 0; i < n; i++) {
        if (in.holdingIn(kPadX, rowY(i), kRowW, h)) held_ = i;
        if (in.tappedIn(kPadX, rowY(i), kRowW, h)) { close(app, i); return; }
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
    const float top = rowY(0), h = rowH();
    // The title heads the panel (iOS-style), so it never sits on top of
    // whatever the dimmed scene behind draws there.
    const float panelY = top - kTitleH;
    g.roundRect(kPadX, panelY + 2, kRowW, n * h + kTitleH, 12, kShadow);
    g.roundRect(kPadX, panelY, kRowW, n * h + kTitleH, 12, ui(hex(0xFFFFFF, 0xF4)));
    g.textFit(title_.c_str(), 160, panelY + (kTitleH - g.lineHeight(0.46f)) * 0.5f, kRowW - 24, 0.46f, kInkSoft,
              Align::Center);
    for (int i = 0; i < n; i++) {
        const float y = rowY(i);
        if (i == held_ || i == selected_)
            g.rect(kPadX + 4, y + 2, kRowW - 8, h - 4, i == held_ ? ui(hex(0xDCE6EF)) : fade(kAccent, 0.14f));
        g.rect(kPadX + 10, y, kRowW - 20, 1, inkA(0x14));   // under the title, then between rows
        std::string label = options_[i];
        const bool danger = !label.empty() && label[0] == '!';
        if (danger) label = label.substr(1);
        // Centered, clear of the tick column on both sides so it stays centered.
        g.textFit(label.c_str(), 160, y + (h - g.lineHeight(0.55f)) * 0.5f, kRowW - 2 * kCheckW - 8, 0.55f,
                  danger ? kDanger : kAccentDeep, Align::Center);
        if (i == current_)
            drawIcon(g, IconId::Check, kPadX + kRowW - kCheckW * 0.5f - 4, y + h * 0.5f, 18, kAccentDeep,
                     ui(hex(0xFFFFFF)));
    }

    const float cy = 240 - 8 - kRowH;
    g.roundRect(kPadX, cy + 2, kRowW, kRowH, 12, kShadow);
    g.roundRect(kPadX, cy, kRowW, kRowH, 12, held_ == n ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xF8)));
    // "(B) Cancel", centered: measure the prompt (its symbol is drawn a size up).
    const float cs = 0.58f;
    const float cw = g.textWidth("\uE001", cs * 1.3f) + 4 + g.textWidth("Cancel", cs);
    drawPrompt(g, 160 - cw * 0.5f, cy + (kRowH - g.lineHeight(cs)) * 0.5f, "\uE001", "Cancel", kInk, cs);
}
