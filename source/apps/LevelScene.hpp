#pragma once
// Level: a bubble level, an edge (spirit) level and an angle finder, from
// the accelerometer in the console's bottom half. (There is no compass: the
// 3DS has no magnetometer.) The sensor math and its axis conventions are in
// LevelMath.hpp.
//
// Modes (segmented control, or L / R):
//   Surface  lay the console flat; a round bubble vial, left-right and
//            front-back angles
//   Edge     stand it on an edge; a tube level, e.g. for hanging pictures
//   Angle    angle from horizontal, or from a zero you set (A or X): put it
//            on one surface, set zero, put it on the other
// X: calibrate (Surface/Edge: place it on something known to be level; the
// reading is averaged over a second). SELECT: reset calibration (Surface/
// Edge) or clear the zero (Angle). Y: hold the reading. B: back.
// Calibration is kept in level.json. The sensors are switched on only while
// this scene exists.

#include "apps/LevelMath.hpp"
#include "core/Scene.hpp"
#include "ui/Widgets.hpp"

class LevelScene : public Scene {
public:
    LevelScene();
    ~LevelScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Level"; }
    bool usesFocus() const override { return true; }

    enum Mode { Surface, Edge, Angle, kModes };
    void showMode(int mode) { setMode(mode); }   // launcher quick action

private:
    void load();
    void save() const;
    void setMode(int m);
    void startCalibration();
    void finishCalibration();
    void primary();     // Calibrate / Set zero
    void secondary(App& app);   // Reset calibration / Clear zero
    void toggleHold();
    void flash(const char* msg, bool error = false);

    // Readings of the current (or held) orientation.
    level::Vec3 view() const { return hold_ ? held_ : up_; }
    level::Tilt2 surface() const;    // calibrated
    level::EdgeTilt edge() const;    // calibrated
    float angle() const;             // from horizontal, or from the zero
    float error() const;             // distance from "level" in this mode, degrees
    bool flatEnough() const;         // pose matches the mode
    void drawVial(Gfx& g);
    void drawTube(Gfx& g);
    void drawProtractor(Gfx& g);

    int mode_ = Surface;
    level::Vec3 up_{0, 1, 0};    // smoothed "up", in g
    float rawG_ = 1;             // |raw| in g: ~1 when still
    bool ready_ = false;         // the sensor has produced a reading
    float sinceReading_ = 0;
    float demoT_ = 0;

    bool hold_ = false;
    level::Vec3 held_;

    bool hasZero_ = false;
    level::Vec3 zero_{0, 1, 0};

    // Calibration (degrees), subtracted from the readings.
    float calX_ = 0, calY_ = 0, calEdge_ = 0;
    bool calibrating_ = false;
    float calTime_ = 0;
    level::Vec3 calSum_;
    int calCount_ = 0;

    bool level_ = false;      // within 0.5 deg (with hysteresis)
    float tickCooldown_ = 0;

    const char* msg_ = nullptr;
    bool msgError_ = false;
    float msgTime_ = 0;

    int pressed_ = -1;
    BackButton back_;
};
