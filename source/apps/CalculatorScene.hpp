#pragma once
// Printing-tape calculator. Keypad on the touch screen, tape and the
// current expression on top. Hold L for second functions; R toggles DEG/RAD.
// The Circle Pad scrolls the tape; X reuses the highlighted result.
// SELECT (or the Stick chip) switches the Circle Pad to typing digits.

#include <memory>
#include <string>
#include <vector>

#include "core/Scene.hpp"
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
    std::shared_ptr<storage::AsyncRead> loading_;   // the saved tape, until it arrives
    BackButton back_;   // touch twin of B
};
