// Host-side unit tests for the Level app's math. Run: tools/test.sh
#include "apps/LevelMath.hpp"
#include <cmath>
#include <cstdio>

using namespace level;
int fails = 0;
void near(const char* what, float got, float want, float tol = 0.05f)
{
    if (std::fabs(got - want) > tol) { fails++; printf("FAIL %-36s got %.3f want %.3f\n", what, got, want); }
}
// The raw reading for a given "up" vector in the console's axes.
Vec3 rawUp(float x, float y, float z)
{
    return upFromRaw((int)std::lround(kSignX * x * kRawPerG), (int)std::lround(kSignY * y * kRawPerG),
                     (int)std::lround(kSignZ * z * kRawPerG));
}
int main()
{
    const float r = 3.14159265f / 180.0f;
    // Flat on a table: the documented raw reading is about (0, -512, 0).
    Vec3 flat = upFromRaw(0, -512, 0);
    near("flat up.y", flat.y, 1.0f, 1e-4f);
    near("flat incline", incline(flat), 0);
    // Right side raised 10 degrees: up leans towards +x.
    Tilt2 t = surfaceTilt(rawUp(std::sin(10 * r), std::cos(10 * r), 0));
    near("surface x (right up)", t.x, 10, 0.2f); near("surface y", t.y, 0, 0.2f);
    t = surfaceTilt(rawUp(0, std::cos(3 * r), std::sin(3 * r)));
    near("surface y (hinge up)", t.y, 3, 0.2f);
    // Standing upright on the front edge, right end raised 2 degrees.
    EdgeTilt e = edgeTilt(rawUp(std::sin(2 * r), 0, std::cos(2 * r)));
    near("edge quadrant 0", (float)e.quadrant, 0); near("edge tilt", e.tilt, 2, 0.2f); near("edge along x", e.alongX, 1);
    e = edgeTilt(rawUp(std::sin(2 * r), 0, std::cos(2 * r)), 2);
    near("edge calibrated", e.tilt, 0, 0.2f);
    // On the left side (right side up), the hinge end raised 1 degree.
    e = edgeTilt(rawUp(std::cos(1 * r), 0, std::sin(1 * r)));
    near("edge quadrant 1", (float)e.quadrant, 1); near("edge tilt q1", e.tilt, -1, 0.2f); near("edge along y", e.alongY, 1);
    // Upside down on the hinge: wraps across +-180.
    e = edgeTilt(rawUp(-std::sin(1 * r), 0, -std::cos(1 * r)));
    near("edge quadrant 2", (float)e.quadrant, 2); near("edge tilt q2", e.tilt, 1, 0.2f);
    near("incline on edge", incline(rawUp(0, 0, 1)), 90);
    near("angle between", angleBetween(normalized(rawUp(0, 1, 0)), normalized(rawUp(0, std::cos(30 * r), std::sin(30 * r)))), 30, 0.2f);
    near("tiny angle", angleBetween(Vec3{0, 1, 0}, normalized(Vec3{0.001f, 1, 0})), 0.0573f, 0.002f);
    near("bubble 0", bubbleFraction(0), 0); near("bubble -4", bubbleFraction(-4), 0.5f, 1e-4f);
    Vec3 s{0, 1, 0};
    for (int i = 0; i < 300; i++) s = smooth(s, Vec3{0, 0, 1}, 1.0f / 60);
    near("smooth settles", s.z, 1, 0.01f);
    printf(fails ? "%d FAILED\n" : "level: all passed\n", fails);
    return fails != 0;
}
