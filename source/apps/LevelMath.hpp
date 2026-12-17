#pragma once
// Pure math behind the Level app (no 3DS dependencies; unit-tested on the PC
// by tests/level_test.cpp).
//
// --- Accelerometer conventions (ASSUMED: verify on hardware) ---------------
// The sensor sits in the console's bottom half, so every reading describes
// the bottom half, whatever the angle of the top screen.
//
// libctru's hidAccelRead() fills an accelVector of raw s16 values, about
// kRawPerG (512) per 1 g. Axes, as documented by Citra/Azahar's motion input
// (core/frontend/input.h), which mirrors the hardware:
//   +x  the same direction as RIGHT on the D-pad
//   +y  normal to the touch screen, pointing out of it (towards your face)
//   +z  the same direction as UP on the D-pad (towards the hinge)
// and at rest the vector points DOWN, along gravity: lying flat with the
// screens up reads about (0, -512, 0).
//
// This file works with the opposite vector, "up" (the direction away from
// the ground, in the console's own axes): up = kSign * raw per axis. If a
// console turns out to disagree, flip the matching constant:
//   - bubble moves the wrong way left/right (Surface)  -> kSignX
//   - bubble moves the wrong way front/back (Surface)  -> kSignZ
//   - "Lay the console flat" shows while it IS flat,
//     or every angle reads about 180                   -> kSignY
// Edge mode uses x and z, so it follows from the same two constants.

namespace level {

constexpr int kSignX = -1;
constexpr int kSignY = -1;
constexpr int kSignZ = -1;
constexpr float kRawPerG = 512.0f;

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// Raw sensor counts -> "up" vector in g (not normalized: |v| ~ 1 at rest).
Vec3 upFromRaw(int rx, int ry, int rz);
float length(const Vec3& v);
Vec3 normalized(const Vec3& v);   // (0,1,0) for a zero vector

// Surface level, console lying (roughly) flat, screens up. Degrees:
//   x > 0: the RIGHT side is higher;  y > 0: the FAR side (hinge) is higher.
// The bubble of a real level floats to the higher side, so it sits at
// (+x, +y) with +y towards the hinge (the top of a screen).
struct Tilt2 {
    float x = 0, y = 0;
};
Tilt2 surfaceTilt(const Vec3& up);

// Edge level, console standing on one of its edges. `quadrant` says which
// edge is down: 0 = the front (near) edge, the normal upright pose with the
// hinge on top; 1 = the left side (right side up); -1 = the right side;
// 2 = upside down on the hinge edge. `tilt` (degrees) > 0 means the end in
// the +along direction is higher, where along (screen coordinates, y down)
// is (1, 0) for quadrant 0, (0, 1) for 1, (0, -1) for -1, (-1, 0) for 2.
// `offset` is the calibration (degrees), subtracted before the edge is picked.
struct EdgeTilt {
    int quadrant = 0;
    float tilt = 0;
    float alongX = 1, alongY = 0;   // screen direction of the tube
};
EdgeTilt edgeTilt(const Vec3& up, float offset = 0.0f);

// How far the bottom half is from lying flat (0 flat, 90 on edge, 180 face
// down), and the angle between two orientations. Degrees, 0..180.
float incline(const Vec3& up);
float angleBetween(const Vec3& a, const Vec3& b);

// Bubble offset as a fraction (0..1) of the vial's free travel for a tilt
// in degrees: fine near level (0.5 deg ~ 0.11), never quite reaching 1.
float bubbleFraction(float deg);

// Exponential low-pass of v toward target over dt seconds: slow (steady
// numbers) while nearly still, faster when the console is really moving.
Vec3 smooth(const Vec3& v, const Vec3& target, float dt);

} // namespace level
