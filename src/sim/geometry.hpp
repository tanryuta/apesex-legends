#pragma once
#include <optional>
#include <vector>

#include "math.hpp"

namespace sim {

// Axis-aligned box: its sides always line up with the world axes, which makes
// overlap and ray tests cheap.
struct Box {
    Vec3 min, max;
};

inline Box boxAt(Vec3 baseCentre, float width, float height, float depth) {
    return {{baseCentre.x - width / 2, baseCentre.y, baseCentre.z - depth / 2},
            {baseCentre.x + width / 2, baseCentre.y + height, baseCentre.z + depth / 2}};
}

bool overlaps(const Box& a, const Box& b);

// Where the segment from -> to first enters the box, as a fraction from 0 to 1.
// Empty if it misses. Returns 0 if the segment starts inside.
std::optional<float> segmentHit(Vec3 from, Vec3 to, const Box& box);

// True if nothing solid lies between the two points.
bool lineOfSight(const std::vector<Box>& boxes, Vec3 from, Vec3 to);

// A wedge: a rectangle on the ground whose top surface slopes up in one direction.
// Boxes can't slope, and sliding down a slope is half of what makes Apex-style movement
// fun, so ramps are their own shape. The top is the plane through the low edge
// (height `base`) and the high edge (height `base + rise`).
struct Ramp {
    Vec3 min, max;          // footprint; min.y is the base, max.y the top of the high end
    int axis = 2;           // 0 = slopes along X, 2 = slopes along Z
    bool upTowardsMax = true;

    float rise() const { return max.y - min.y; }
    float run() const { return axis == 0 ? max.x - min.x : max.z - min.z; }
    bool inside(Vec3 p) const {  // over the footprint, ignoring height
        return p.x >= min.x && p.x <= max.x && p.z >= min.z && p.z <= max.z;
    }
    float surfaceAt(Vec3 p) const;  // height of the slope above point p
    Vec3 normal() const;            // unit vector, pointing up and away from the slope
};

// Where the segment first enters the solid part of the ramp (under the slope), as a
// fraction from 0 to 1. Empty if it misses.
std::optional<float> segmentHit(Vec3 from, Vec3 to, const Ramp& ramp);

bool lineOfSight(const std::vector<Box>& boxes, const std::vector<Ramp>& ramps, Vec3 from, Vec3 to);

// A rope or zipline from `a` to `b`. A steep one is a climbing rope: it always carries you
// up, towards b. A shallow one is a zipline: it carries you towards whichever end you
// face when you grab it. Reaching b with an exit set lifts you to the exit point, the way
// a mantle does, so the top of a rope can drop you onto a roof.
struct Rope {
    Vec3 a, b;
    bool hasExit = false;
    Vec3 exit;

    float length() const { return sim::length(b - a); }
    bool climbing() const { return std::fabs(b.y - a.y) > 0.8f * length(); }
    Vec3 at(float t) const { return lerp(a, b, t); }
    // Fraction along the rope of the point nearest p, from 0 to 1.
    float nearest(Vec3 p) const {
        const Vec3 d = b - a;
        return std::clamp(dot(p - a, d) / dot(d, d), 0.0f, 1.0f);
    }
};

}  // namespace sim
