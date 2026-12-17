#include "apps/LevelMath.hpp"

#include <cmath>

namespace level {
namespace {
constexpr float kDeg = 57.29577951f;

float wrap180(float a)
{
    while (a > 180.0f) a -= 360.0f;
    while (a <= -180.0f) a += 360.0f;
    return a;
}
} // namespace

Vec3 upFromRaw(int rx, int ry, int rz)
{
    return {kSignX * rx / kRawPerG, kSignY * ry / kRawPerG, kSignZ * rz / kRawPerG};
}

float length(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

Vec3 normalized(const Vec3& v)
{
    const float l = length(v);
    if (l < 1e-6f) return {0, 1, 0};
    return {v.x / l, v.y / l, v.z / l};
}

Tilt2 surfaceTilt(const Vec3& up)
{
    return {std::atan2(up.x, up.y) * kDeg, std::atan2(up.z, up.y) * kDeg};
}

EdgeTilt edgeTilt(const Vec3& up, float offset)
{
    const float theta = wrap180(std::atan2(up.x, up.z) * kDeg - offset);
    int q = (int)std::lround(theta / 90.0f);
    if (q == -2) q = 2;
    EdgeTilt e;
    e.quadrant = q;
    e.tilt = wrap180(theta - q * 90.0f);
    static const float kAlong[4][2] = {{-1, 0}, {0, -1}, {1, 0}, {0, 1}};   // q = 2(-2), -1, 0, 1
    const int i = q == 2 ? 0 : q + 2;
    e.alongX = kAlong[i][0];
    e.alongY = kAlong[i][1];
    return e;
}

float incline(const Vec3& up)
{
    // atan2 rather than acos: acos loses all precision right next to level.
    return std::atan2(std::sqrt(up.x * up.x + up.z * up.z), up.y) * kDeg;
}

float angleBetween(const Vec3& a, const Vec3& b)
{
    const Vec3 c{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    const float dot = a.x * b.x + a.y * b.y + a.z * b.z;
    return std::atan2(length(c), dot) * kDeg;
}

float bubbleFraction(float deg)
{
    const float a = std::fabs(deg);
    return a / (a + 4.0f);
}

Vec3 smooth(const Vec3& v, const Vec3& target, float dt)
{
    const Vec3 d{target.x - v.x, target.y - v.y, target.z - v.z};
    const float dist = length(d);   // in g; 0.05 g is about 3 degrees
    float t = (dist - 0.01f) / 0.04f;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const float tau = 0.35f - 0.29f * t;   // 0.35 s when still, 0.06 s when moving
    const float k = 1.0f - std::exp(-dt / tau);
    return {v.x + d.x * k, v.y + d.y * k, v.z + d.z * k};
}

} // namespace level
