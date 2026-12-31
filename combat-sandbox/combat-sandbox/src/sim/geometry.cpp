#include "geometry.hpp"

#include <utility>

namespace sim {

bool overlaps(const Box& a, const Box& b) {
    return a.min.x < b.max.x && a.max.x > b.min.x &&
           a.min.y < b.max.y && a.max.y > b.min.y &&
           a.min.z < b.max.z && a.max.z > b.min.z;
}

// The "slab" method. A box is where three slabs (one per axis) intersect. For each
// axis, find when the segment is inside that slab, then intersect the three intervals.
std::optional<float> segmentHit(Vec3 from, Vec3 to, const Box& box) {
    const Vec3 d = to - from;
    const float start[3] = {from.x, from.y, from.z};
    const float delta[3] = {d.x, d.y, d.z};
    const float lo[3] = {box.min.x, box.min.y, box.min.z};
    const float hi[3] = {box.max.x, box.max.y, box.max.z};

    float enter = 0.0f, exit = 1.0f;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(delta[axis]) < 1e-8f) {
            // Parallel to this slab: either always inside it or never.
            if (start[axis] < lo[axis] || start[axis] > hi[axis]) return std::nullopt;
            continue;
        }
        float t0 = (lo[axis] - start[axis]) / delta[axis];
        float t1 = (hi[axis] - start[axis]) / delta[axis];
        if (t0 > t1) std::swap(t0, t1);
        enter = std::max(enter, t0);
        exit = std::min(exit, t1);
        if (enter > exit) return std::nullopt;
    }
    return enter;
}

bool lineOfSight(const std::vector<Box>& boxes, Vec3 from, Vec3 to) {
    for (const Box& box : boxes)
        if (segmentHit(from, to, box)) return false;
    return true;
}

}  // namespace sim
