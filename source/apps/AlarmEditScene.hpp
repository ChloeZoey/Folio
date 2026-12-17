#pragma once
// Create or edit an alarm: scroll wheels for the time, day toggles.

#include "apps/Services.hpp"
#include "core/Scene.hpp"
#include "ui/Wheel.hpp"

class AlarmEditScene : public Scene {
public:
    AlarmEditScene(const Alarm& alarm, bool isNew);

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return isNew_ ? "New Alarm" : "Edit Alarm"; }

private:
    int hour24() const;
    void save(App& app);

    Alarm alarm_;
    bool isNew_;
    Wheel hourW_, minuteW_, ampmW_;
    int focus_ = 0;      // 0 hour, 1 minute, 2 am/pm
    int held_ = -1;      // pressed button: 0 cancel, 1 save, 2 delete
};
