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

}  // namespace sim
