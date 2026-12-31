#include "geometry.hpp"

#include <algorithm>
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

float Ramp::surfaceAt(Vec3 p) const {
    const float along = axis == 0 ? p.x : p.z;
    const float lo = axis == 0 ? min.x : min.z;
    float t = std::clamp((along - lo) / run(), 0.0f, 1.0f);
    if (!upTowardsMax) t = 1 - t;
    return min.y + rise() * t;
}

Vec3 Ramp::normal() const {
    // The slope climbs `rise` over `run`, so the surface leans back by that much.
    const float s = upTowardsMax ? -1.0f : 1.0f;
    const Vec3 n = axis == 0 ? Vec3{s * rise(), run(), 0} : Vec3{0, run(), s * rise()};
    return normalize(n);
}

std::optional<float> segmentHit(Vec3 from, Vec3 to, const Ramp& r) {
    // Height above the slope changes linearly along the segment, because the slope is a
    // plane. So "where does it cross the slope?" is one division.
    const auto below = [&](Vec3 p) { return r.inside(p) && p.y >= r.min.y && p.y <= r.surfaceAt(p); };
    if (below(from)) return 0.0f;

    std::optional<float> best;
    const Vec3 n = r.normal();
    const Vec3 top = r.upTowardsMax ? r.max : r.min;   // any point on the high edge
    const Vec3 onPlane{top.x, r.max.y, top.z};
    const float d0 = dot(from - onPlane, n), d1 = dot(to - onPlane, n);
    if (d0 >= 0 && d1 < 0) {
        const float t = d0 / (d0 - d1);
        if (r.inside(lerp(from, to, t))) best = t;
    }
    // Coming in through a side or the tall end: where it enters the bounding box, if
    // that point is under the slope.
    if (const auto t = segmentHit(from, to, Box{r.min, r.max}); t && (!best || *t < *best)) {
        const Vec3 p = lerp(from, to, *t);
        if (p.y <= r.surfaceAt(p) + 1e-4f) best = *t;
    }
    return best;
}

bool lineOfSight(const std::vector<Box>& boxes, const std::vector<Ramp>& ramps, Vec3 from, Vec3 to) {
    if (!lineOfSight(boxes, from, to)) return false;
    for (const Ramp& r : ramps)
        if (segmentHit(from, to, r)) return false;
    return true;
}

}  // namespace sim
