#pragma once
// Create or edit an alarm: scroll wheels for the time, its sound, label and
// day toggles. The D-pad drives the wheels; the Circle Pad moves a highlight
// over the other controls (A presses the highlighted one), as in the text editor.

#include "apps/Services.hpp"
#include "core/Scene.hpp"
#include "ui/Focus.hpp"
#include "ui/Wheel.hpp"

class AlarmEditScene : public Scene {
public:
    AlarmEditScene(const Alarm& alarm, bool isNew);
    ~AlarmEditScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return isNew_ ? "New Alarm" : "Edit Alarm"; }

private:
    int hour24() const;
    void save(App& app);
    void stepSound(int dir);   // pick the previous/next ringtone and play it
    void editLabel(App& app);

    Alarm alarm_;
    bool isNew_;
    Wheel hourW_, minuteW_, ampmW_;
    int focus_ = 0;      // 0 hour, 1 minute, 2 am/pm
    int held_ = -1;      // pressed button: 0 cancel, 1 save, 2 delete, 3 previous sound, 4 sound, 5 next sound, 6 label
    focus::Navigator nav_;   // highlight over the buttons, days and chips, on the Circle Pad
};
