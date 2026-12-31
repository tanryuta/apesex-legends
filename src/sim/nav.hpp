#pragma once
#include <vector>

#include "map.hpp"

namespace sim {

// How a bot gets from one point to the next.
enum class NavMove { Walk, Drop, Climb, Rope };

struct NavLink {
    int to = 0;
    NavMove move = NavMove::Walk;
    float cost = 0;  // roughly metres of running; climbs and ropes cost a little extra
    int rope = -1;
};

struct NavNode {
    Vec3 position;  // feet
    int cell = 0;
};

// The bots' map of the level: a point every metre on everything you can stand on, linked
// to its neighbours by walking, dropping, mantling and the ropes. It is built from the
// level itself, so it stays right when the level changes. Doors count as open, because a
// bot opens a shut door when it gets there.
class NavGraph {
public:
    static NavGraph build(const ArenaMap& map);

    std::vector<NavNode> nodes;
    std::vector<std::vector<NavLink>> links;  // links[i] leave nodes[i]

    // The node a body standing at `feet` is on, or nearest to. -1 if none is close.
    int nearest(Vec3 feet) const;
    // Node indices from `from` to `to`, both included. Empty if there is no way.
    // A non-zero `variety` adds a little noise to every step's cost, different for each
    // value, so bots with different values take different routes when two are close.
    std::vector<int> path(int from, int to, std::uint64_t variety = 0) const;
    // True if a fighter can run in a straight line from a to b (both feet positions).
    bool canWalk(Vec3 a, Vec3 b) const;
    const NavLink* link(int from, int to) const;
    // Every node reachable from `from`, as a yes or no per node. For tests.
    std::vector<bool> reachable(int from) const;

private:
    float groundAt(float x, float z, float below) const;
    bool fits(Vec3 feet, float height = Body::kStandHeight, float stepOver = 0) const;

    std::vector<Box> solids_;
    std::vector<Ramp> ramps_;
    float x0_ = 0, z0_ = 0;
    int columns_ = 0, rows_ = 0;
    std::vector<std::vector<int>> cells_;  // node indices in each 1 m cell
};

}  // namespace sim
