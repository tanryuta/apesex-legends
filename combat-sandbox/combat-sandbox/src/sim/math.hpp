#pragma once
// Small 3D math library for the simulation. It is separate from raylib's math
// on purpose: nothing in src/sim may depend on graphics code.
//
// Axes: +X is right, +Y is up, -Z is forward when yaw is 0. Units: metres, seconds, radians.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sim {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float radians(float degrees) { return degrees * kPi / 180.0f; }

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3& operator+=(Vec3& a, Vec3 b) { return a = a + b; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 horizontal(Vec3 a) { return {a.x, 0, a.z}; }

// Returns the zero vector for a zero input. Dividing by a zero length would give
// NaN, and one NaN spreads through every position it touches.
inline Vec3 normalize(Vec3 a) {
    const float len = length(a);
    return len > 1e-6f ? a * (1.0f / len) : Vec3{};
}

inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

// Yaw turns right as it grows; pitch looks up as it grows.
inline Vec3 forwardFrom(float yaw, float pitch) {
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}
inline Vec3 rightFrom(float yaw) { return {std::cos(yaw), 0, std::sin(yaw)}; }
inline float yawOf(Vec3 dir) { return std::atan2(dir.x, -dir.z); }
inline float pitchOf(Vec3 dir) { return std::atan2(dir.y, length(horizontal(dir))); }

// Wraps to [-pi, pi], so turning from 179 to -179 degrees is a 2 degree turn, not 358.
inline float wrapAngle(float a) { return std::remainder(a, 2.0f * kPi); }

// Seeded random numbers. The C++ standard lets each compiler implement
// std::uniform_real_distribution differently, so the same seed could give different
// fights on Windows and Linux. This generator (splitmix64) produces one fixed sequence.
class Rng {
public:
    explicit Rng(std::uint64_t seed = 1) : state_(seed) {}

    std::uint64_t next() {
        std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float unit() { return static_cast<float>(next() >> 40) / 16777216.0f; }  // [0, 1)
    float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
    // Adding uniform values approximates a bell curve; this one has standard deviation 1.
    float bell() {
        float sum = 0;
        for (int i = 0; i < 12; ++i) sum += unit();
        return sum - 6.0f;
    }

private:
    std::uint64_t state_;
};

}  // namespace sim
