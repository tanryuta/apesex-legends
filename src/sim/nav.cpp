#include "nav.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace sim {
namespace {

constexpr float kHalf = Body::kHalfWidth + 0.04f;  // a little room so bots don't scrape walls
constexpr float kMaxRise = 0.45f;  // highest change a walk link may have
constexpr float kClimbMin = 0.5f, kClimbMax = 1.65f;
constexpr float kDropMax = 6.0f;
constexpr float kNone = -1e9f;

Box bodyAt(Vec3 feet, float height) {
    return {{feet.x - kHalf, feet.y + 0.02f, feet.z - kHalf}, {feet.x + kHalf, feet.y + height, feet.z + kHalf}};
}

bool insideXZ(const Box& b, float x, float z) {
    return x >= b.min.x - 1e-4f && x <= b.max.x + 1e-4f && z >= b.min.z - 1e-4f && z <= b.max.z + 1e-4f;
}

}  // namespace

float NavGraph::groundAt(float x, float z, float below) const {
    float best = kNone;
    for (const Box& b : solids_)
        if (insideXZ(b, x, z) && b.max.y <= below + 1e-3f) best = std::max(best, b.max.y);
    for (const Ramp& r : ramps_)
        if (r.inside({x, 0, z})) {
            const float s = r.surfaceAt({x, 0, z});
            if (s <= below + 1e-3f) best = std::max(best, s);
        }
    return best;
}

bool NavGraph::fits(Vec3 feet, float height, float stepOver) const {
    const Box me = bodyAt(feet, height);
    // While walking, a lip as low as a step doesn't block: movement steps up onto it.
    for (const Box& s : solids_)
        if (s.max.y > feet.y + stepOver && overlaps(me, s)) return false;
    // A ramp is in the way where its surface under any corner of the body is too high.
    for (const Ramp& r : ramps_) {
        if (me.min.x > r.max.x || me.max.x < r.min.x || me.min.z > r.max.z || me.max.z < r.min.z) continue;
        if (feet.y >= r.max.y) continue;
        for (const float cx : {me.min.x, me.max.x})
            for (const float cz : {me.min.z, me.max.z}) {
                const Vec3 c{std::clamp(cx, r.min.x, r.max.x), 0, std::clamp(cz, r.min.z, r.max.z)};
                if (r.surfaceAt(c) > feet.y + 0.4f) return false;
            }
    }
    return true;
}

bool NavGraph::canWalk(Vec3 a, Vec3 b) const {
    const float distance = length(horizontal(b - a));
    const int samples = std::max(1, static_cast<int>(distance / 0.25f));
    float y = a.y;
    for (int i = 1; i <= samples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(samples);
        const Vec3 p = lerp(a, b, t);
        const float g = groundAt(p.x, p.z, y + kMaxRise);
        if (g < y - kMaxRise) return false;  // a gap or a drop
        if (!fits({p.x, g, p.z}, Body::kStandHeight, 0.3f)) return false;
        y = g;
    }
    return std::fabs(y - b.y) < 0.2f;
}

NavGraph NavGraph::build(const ArenaMap& map) {
    NavGraph g;
    g.solids_ = map.solids;
    g.ramps_ = map.ramps;
    g.x0_ = map.bounds.min.x;
    g.z0_ = map.bounds.min.z;
    g.columns_ = static_cast<int>(map.bounds.max.x - map.bounds.min.x);
    g.rows_ = static_cast<int>(map.bounds.max.z - map.bounds.min.z);
    g.cells_.assign(static_cast<std::size_t>(g.columns_ * g.rows_), {});

    // Points: every surface at every cell centre that a fighter can stand on.
    for (int r = 0; r < g.rows_; ++r)
        for (int c = 0; c < g.columns_; ++c) {
            const float x = g.x0_ + static_cast<float>(c) + 0.5f, z = g.z0_ + static_cast<float>(r) + 0.5f;
            std::vector<float> heights;
            for (const Box& b : g.solids_)
                if (insideXZ(b, x, z) && b.max.y < 20) heights.push_back(b.max.y);
            for (const Ramp& ramp : g.ramps_)
                if (ramp.inside({x, 0, z})) heights.push_back(ramp.surfaceAt({x, 0, z}));
            std::sort(heights.begin(), heights.end());
            float last = kNone;
            for (const float h : heights) {
                if (h - last < 0.05f) continue;
                last = h;
                if (g.groundAt(x, z, h) != h || !g.fits({x, h, z}, Body::kStandHeight, 0.1f)) continue;
                const int cell = r * g.columns_ + c;
                g.cells_[static_cast<std::size_t>(cell)].push_back(static_cast<int>(g.nodes.size()));
                g.nodes.push_back({{x, h, z}, cell});
            }
        }
    g.links.assign(g.nodes.size(), {});

    // Links to the eight neighbouring cells.
    for (std::size_t i = 0; i < g.nodes.size(); ++i) {
        const Vec3 a = g.nodes[i].position;
        const int c = g.nodes[i].cell % g.columns_, r = g.nodes[i].cell / g.columns_;
        for (int dr = -1; dr <= 1; ++dr)
            for (int dc = -1; dc <= 1; ++dc) {
                if ((dr == 0 && dc == 0) || r + dr < 0 || r + dr >= g.rows_ || c + dc < 0 || c + dc >= g.columns_)
                    continue;
                const bool straight = dr == 0 || dc == 0;
                for (const int j : g.cells_[static_cast<std::size_t>((r + dr) * g.columns_ + c + dc)]) {
                    const Vec3 b = g.nodes[static_cast<std::size_t>(j)].position;
                    const float dy = b.y - a.y, run = length(horizontal(b - a));
                    if (std::fabs(dy) <= kMaxRise + 0.3f && g.canWalk(a, b)) {
                        g.links[i].push_back({j, NavMove::Walk, length(b - a)});
                    } else if (straight && dy >= kClimbMin && dy <= kClimbMax &&
                               g.fits(a, dy + Body::kStandHeight + 0.05f)) {
                        // Mantle: room to rise in place, then to stand on top.
                        g.links[i].push_back({j, NavMove::Climb, run + 2.0f});
                    } else if (dy < -kMaxRise && dy >= -kDropMax && g.fits(b, -dy + Body::kStandHeight) &&
                               g.groundAt(b.x, b.z, a.y) == b.y) {
                        g.links[i].push_back({j, NavMove::Drop, run - dy * 0.3f + 0.5f});
                    }
                }
            }
    }

    // Jumping climbs: a ledge two cells away across a gap, like the edge of the floor above
    // the atrium crate. Jump across, and the mantle catches the ledge.
    for (std::size_t i = 0; i < g.nodes.size(); ++i) {
        const Vec3 a = g.nodes[i].position;
        const int c = g.nodes[i].cell % g.columns_, r = g.nodes[i].cell / g.columns_;
        static const std::pair<int, int> kJumps[] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};
        for (const auto& [dc, dr] : kJumps) {
            if (r + dr < 0 || r + dr >= g.rows_ || c + dc < 0 || c + dc >= g.columns_) continue;
            for (const int j : g.cells_[static_cast<std::size_t>((r + dr) * g.columns_ + c + dc)]) {
                const Vec3 b = g.nodes[static_cast<std::size_t>(j)].position;
                const float dy = b.y - a.y;
                if (dy < kClimbMin || dy > kClimbMax) continue;
                const Vec3 mid = lerp(a, b, 0.5f);
                if (g.groundAt(mid.x, mid.z, a.y + 0.1f) > a.y - kMaxRise) continue;  // not a gap: walk it
                if (!g.fits(a, dy + Body::kStandHeight + 0.05f) ||
                    !g.fits({mid.x, a.y, mid.z}, dy + Body::kStandHeight + 0.05f))
                    continue;
                g.links[i].push_back({j, NavMove::Climb, 2 + 2.5f});
            }
        }
    }

    // Ropes: from the point nearest the bottom to the point nearest where you step off.
    const MoveTuning tuning;
    for (std::size_t k = 0; k < map.ropes.size(); ++k) {
        const Rope& rope = map.ropes[k];
        const Vec3 bottom = rope.a - Vec3{0, 0.3f, 0};
        const int from = g.nearest(bottom);
        const int to = g.nearest(rope.hasExit ? rope.exit : rope.b - Vec3{0, tuning.ropeHang, 0});
        if (from < 0 || to < 0) continue;
        const float seconds = rope.length() / (rope.climbing() ? tuning.ropeClimbSpeed : tuning.ziplineSpeed);
        g.links[static_cast<std::size_t>(from)].push_back({to, NavMove::Rope, seconds * 7 + 10, static_cast<int>(k)});
    }
    return g;
}

int NavGraph::nearest(Vec3 feet) const {
    const int c = static_cast<int>(std::floor(feet.x - x0_)), r = static_cast<int>(std::floor(feet.z - z0_));
    int best = -1;
    float bestScore = std::numeric_limits<float>::max();
    for (int radius = 0; radius <= 3 && bestScore > 1.5f; ++radius)
        for (int dr = -radius; dr <= radius; ++dr)
            for (int dc = -radius; dc <= radius; ++dc) {
                if (std::max(std::abs(dr), std::abs(dc)) != radius) continue;
                if (r + dr < 0 || r + dr >= rows_ || c + dc < 0 || c + dc >= columns_) continue;
                for (const int i : cells_[static_cast<std::size_t>((r + dr) * columns_ + c + dc)]) {
                    const Vec3 p = nodes[static_cast<std::size_t>(i)].position;
                    const float dy = feet.y - p.y;
                    if (dy < -0.6f || dy > 4.0f) continue;  // above you, or far below
                    const float score = length(horizontal(p - feet)) + std::fabs(dy) * 2;
                    if (score < bestScore) {
                        bestScore = score;
                        best = i;
                    }
                }
            }
    return best;
}

const NavLink* NavGraph::link(int from, int to) const {
    if (from < 0 || from >= static_cast<int>(links.size())) return nullptr;
    for (const NavLink& l : links[static_cast<std::size_t>(from)])
        if (l.to == to) return &l;
    return nullptr;
}

std::vector<int> NavGraph::path(int from, int to, std::uint64_t variety) const {
    if (from < 0 || to < 0) return {};
    const std::size_t n = nodes.size();
    std::vector<float> cost(n, std::numeric_limits<float>::max());
    std::vector<int> previous(n, -1);
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    const Vec3 goal = nodes[static_cast<std::size_t>(to)].position;
    cost[static_cast<std::size_t>(from)] = 0;
    open.push({length(goal - nodes[static_cast<std::size_t>(from)].position), from});
    while (!open.empty()) {
        const auto [estimate, i] = open.top();
        open.pop();
        if (i == to) break;
        const float here = cost[static_cast<std::size_t>(i)];
        if (estimate - length(goal - nodes[static_cast<std::size_t>(i)].position) > here + 1e-3f) continue;
        for (const NavLink& l : links[static_cast<std::size_t>(i)]) {
            float c = here + l.cost;
            if (variety != 0) {
                // A cheap hash of the node and the variety, as a number from 0 to 1.
                std::uint64_t h = (static_cast<std::uint64_t>(l.to) + 1) * 0x9E3779B97F4A7C15ull ^ variety;
                h ^= h >> 29;
                h *= 0xBF58476D1CE4E5B9ull;
                h ^= h >> 32;
                c += 0.6f * static_cast<float>(h & 0xFFFF) / 65535.0f;
            }
            if (c >= cost[static_cast<std::size_t>(l.to)]) continue;
            cost[static_cast<std::size_t>(l.to)] = c;
            previous[static_cast<std::size_t>(l.to)] = i;
            open.push({c + length(goal - nodes[static_cast<std::size_t>(l.to)].position), l.to});
        }
    }
    if (from != to && previous[static_cast<std::size_t>(to)] < 0) return {};
    std::vector<int> route{to};
    while (route.back() != from) route.push_back(previous[static_cast<std::size_t>(route.back())]);
    std::reverse(route.begin(), route.end());
    return route;
}

std::vector<bool> NavGraph::reachable(int from) const {
    std::vector<bool> seen(nodes.size(), false);
    std::vector<int> stack{from};
    seen[static_cast<std::size_t>(from)] = true;
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        for (const NavLink& l : links[static_cast<std::size_t>(i)])
            if (!seen[static_cast<std::size_t>(l.to)]) {
                seen[static_cast<std::size_t>(l.to)] = true;
                stack.push_back(l.to);
            }
    }
    return seen;
}

}  // namespace sim
