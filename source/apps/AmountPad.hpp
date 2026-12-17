#pragma once
// Typing an amount of money: a number pad laid out like the Calculator's and
// the Timer's (7 8 9 on top, then ". 0 Del"), with Circle Pad typing (SELECT
// or the Stick chip, see ui/StickPad). The value is integer cents
// (money::AmountInput), never a float.
//
// AmountPad is the keypad on its own, for a scene that has more on its touch
// screen (the expense editor); AmountEntryScene is a whole screen asking for
// one amount (the monthly budget).

#include <functional>
#include <string>

#include "apps/ExpenseMath.hpp"
#include "core/Scene.hpp"
#include "ui/StickPad.hpp"
#include "ui/Widgets.hpp"

class App;
struct Input;
class Gfx;

class AmountPad {
public:
    void setLayout(float x, float y, float keyW, float keyH, float gap);
    void setStickChip(float x, float y, float w, float h);

    money::AmountInput& value() { return value_; }
    const money::AmountInput& value() const { return value_; }
    bool stickOn() const { return stick_.on(); }

    // Call first in the scene's update. SELECT or the Stick chip turn Circle
    // Pad typing on and off; while it's on, A types the digit pointed at, X 0,
    // L the point, Y deletes and B turns it off. Those buttons and the Circle
    // Pad are taken out of `in`. Returns true when R asks to finish.
    bool updateStick(App& app, Input& in);
    // Taps on the keys (also the D-pad highlight's); Y deletes.
    void update(const Input& in);
    void draw(Gfx& g, u32 accent) const;
    // Button prompts for the stick (top screen), in two columns from (x, y).
    void drawStickHelp(Gfx& g, float x, float y, const char* finish) const;

private:
    void press(int key);
    void keyRect(int i, float& x, float& y) const;

    money::AmountInput value_;
    StickPad stick_;
    float x_ = 8, y_ = 112, keyW_ = 64, keyH_ = 28, gap_ = 3;
    float sx_ = 0, sy_ = 0, sw_ = 0, sh_ = 0;   // the Stick chip
    int held_ = -1;
    bool stickHeld_ = false;
};

class AmountEntryScene : public Scene {
public:
    // cents is 0 for "none" (when allowNone, a "None" button gives 0).
    using Callback = std::function<void(App& app, bool saved, long long cents)>;
    AmountEntryScene(std::string title, std::string blurb, long long cents, std::string symbol, bool allowNone,
                     u32 accent, Callback onClose);

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return title_.c_str(); }
    bool usesFocus() const override { return !pad_.stickOn(); }

private:
    void finish(App& app, bool saved, long long cents);

    std::string title_, blurb_, symbol_;
    bool allowNone_;
    u32 accent_;
    Callback onClose_;
    AmountPad pad_;
    int held_ = -1;
    bool closed_ = false;
    BackButton back_;
};
