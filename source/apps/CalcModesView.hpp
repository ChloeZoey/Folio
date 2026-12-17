#pragma once
// The Calculator's extra modes (Tip, Discount & tax, Percent, Unit converter,
// Date, Loan): their fields, keypad and results. CalculatorScene owns one and
// hands it the frame whenever a mode other than Standard is showing; the
// scene keeps the controls every mode shares (back, the mode chip, L/R,
// Circle Pad typing on/off). The math lives in CalcModes (host-tested).
//
// Fields: tap one (or move the D-pad highlight to it and press A) to make it
// the one the keypad types into; its old value is selected, so the first
// digit replaces it. Next (or A with no highlight) moves to the next field.

#include <string>

#include <3ds/types.h>
#include <jansson.h>

#include "apps/CalcModes.hpp"
#include "core/Input.hpp"

class App;
class Gfx;
class StickPad;

class CalcModesView {
public:
    enum Mode { Standard, Tip, Discount, Percent, Units, Date, Loan, kModes };
    static const char* name(int mode);   // "Tip", "Unit converter"
    static const char* key(int mode);    // "tip", "units" (saved, debug flags)

    CalcModesView();

    int mode() const { return mode_; }
    void setMode(int mode);
    bool modeChosen() const { return chosen_; }   // set by the user (don't override with the saved one)

    // Circle Pad typing: A types `digit`, X 0, L the point, Y deletes,
    // R next field, D-pad up/down changes field and left flips the sign.
    // Returns the buttons it used (the scene hides them from everything else).
    u32 stickKeys(const Input& in, int digit);
    void update(App& app, const Input& in);
    void reset();   // the current mode's fields back to their defaults

    void drawTop(Gfx& g, bool stickOn);
    void drawBottom(Gfx& g, const StickPad& stick);

    // State lives in calculator.json next to the tape: under "modes".
    // Values are ignored once the user changed any; the saved mode is only
    // used if `mayChangeMode` (nothing typed yet) and no mode was picked.
    void load(json_t* modes, bool mayChangeMode);
    json_t* save() const;

private:
    static constexpr int kMaxFields = 3;
    int fieldCount() const;
    std::string& field(int i) { return values_[mode_][i]; }
    const std::string& field(int i) const { return values_[mode_][i]; }
    void typeKey(int key);
    void activate(int i);
    void openUnitSheet(App& app, int which);   // 0 category, 1 from, 2 to
    int dateFrom() const;
    int dateTo() const;

    void drawKeypad(Gfx& g, const StickPad& stick);
    void drawField(Gfx& g, int i);
    void drawPrompts(Gfx& g, bool stickOn);

    int mode_ = Standard;
    bool chosen_ = false;
    bool touched_ = false;   // a value changed since opening
    std::string values_[kModes][kMaxFields];
    int active_[kModes] = {};
    bool fresh_ = true;      // the active field's value is selected: typing replaces it
    bool roundUp_ = false;
    int unitCat_ = 0;
    int unitFrom_[8], unitTo_[8];
    int dateFrom_ = 0, dateTo_ = 0;   // packed; 0 = today
    Input touch_;   // this frame's touch, for pressed looks
};

// The calculator keypad's drawn symbols (Del, operators); in CalculatorScene.cpp.
bool drawCalcKeySymbol(Gfx& g, const char* label, float cx, float cy, u32 color);
