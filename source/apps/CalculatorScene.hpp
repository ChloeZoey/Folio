#pragma once
// Printing-tape calculator. Keypad on the touch screen, tape and the
// current expression on top. Hold L for second functions; R toggles DEG/RAD.
// The Circle Pad scrolls the tape; X reuses the highlighted result.
// SELECT (or the Stick chip) switches the Circle Pad to typing digits.
// The Modes chip switches to the other calculators (tip, discount, percent,
// units, dates, loan: see CalcModesView); in those, L/R step through the modes.

#include <memory>
#include <string>
#include <vector>

#include "core/Scene.hpp"
#include "apps/CalcModesView.hpp"
#include "core/Storage.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"
#include "ui/StickPad.hpp"

class CalculatorScene : public Scene {
public:
    CalculatorScene();
    ~CalculatorScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Calculator"; }
    bool usesFocus() const override { return !stick_.on(); }   // A types digits while the stick does

    void showMode(int mode) { modes_.setMode(mode); }   // CalcModesView::Mode (launcher quick actions)

private:
    struct TapeLine {
        std::string expr;
        std::string result;
        double value;
    };

    void press(int key, bool second);
    void insert(const std::string& token, bool isOperator);
    void evaluateNow();
    std::string expression() const;
    void load();                          // starts reading the saved tape in the background
    void applyLoaded(const std::string& text);
    void save() const;
    void updateMode(App& app, const Input& input);   // the modes other than Standard
    void chooseMode(App& app);                       // the list of modes
    void stepMode(App& app, int step);

    std::vector<std::string> tokens_;   // each key press appends one token
    std::vector<TapeLine> tape_;
    ListView tapeList_;
    double ans_ = 0;
    bool degrees_ = true;
    bool justEvaluated_ = false;
    std::string error_;
    int held_ = -1;
    bool second_ = false;       // second functions showing (L held or 2nd latched)
    bool secondLatch_ = false;  // the 2nd chip: one key press, then off
    bool secondHeld_ = false;
    bool angleHeld_ = false;
    bool stickHeld_ = false;
    StickPad stick_;
    CalcModesView modes_;
    bool modeHeld_ = false, resetHeld_ = false;
    std::shared_ptr<storage::AsyncRead> loading_;   // the saved tape, until it arrives
    BackButton back_;   // touch twin of B
};
