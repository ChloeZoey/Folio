#pragma once
// Month-grid date picker (slide-up sheet). Callback gets a packed yyyymmdd
// date, 0 for "No date" (if allowed), or -1 if cancelled.

#include <functional>
#include <string>

#include "core/Scene.hpp"

class DatePickerScene : public Scene {
public:
    using Callback = std::function<void(App& app, int date)>;
    DatePickerScene(std::string title, int initial, bool allowNone, Callback onPick);

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return title_.c_str(); }
    bool isOverlay() const override { return true; }

private:
    void close(App& app, int result);
    int cellDate(int index) const;   // packed date of grid cell, or 0

    std::string title_;
    int selected_;
    int year_, month_;               // month shown
    bool allowNone_;
    Callback onPick_;
    bool closed_ = false;
    int held_ = -1;
};
