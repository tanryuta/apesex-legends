#pragma once
#include <vector>

#include "geometry.hpp"

namespace sim {

// The first box is always the floor.
inline std::vector<Box> makeArena() {
    std::vector<Box> b;
    b.push_back({{-30, -1, -30}, {30, 0, 30}});
    // Outer walls
    b.push_back(boxAt({0, 0, -30.5f}, 62, 5, 1));
    b.push_back(boxAt({0, 0, 30.5f}, 62, 5, 1));
    b.push_back(boxAt({-30.5f, 0, 0}, 1, 5, 62));
    b.push_back(boxAt({30.5f, 0, 0}, 1, 5, 62));
    // Centre platform, with a crate at each end to climb
    b.push_back(boxAt({0, 0, 0}, 10, 1.9f, 6));
    b.push_back(boxAt({-6, 0, 0}, 2, 0.95f, 2.5f));
    b.push_back(boxAt({6, 0, 0}, 2, 0.95f, 2.5f));
    // Tall blocks: full cover
    b.push_back(boxAt({-15, 0, -12}, 5, 3.2f, 2));
    b.push_back(boxAt({15, 0, 12}, 5, 3.2f, 2));
    b.push_back(boxAt({14, 0, -13}, 2, 3.2f, 6));
    b.push_back(boxAt({-14, 0, 13}, 2, 3.2f, 6));
    // Low walls: cover only while crouching or sliding
    b.push_back(boxAt({0, 0, -14}, 6, 1.2f, 0.8f));
    b.push_back(boxAt({0, 0, 14}, 6, 1.2f, 0.8f));
    b.push_back(boxAt({-21, 0, 1}, 0.8f, 1.2f, 6));
    b.push_back(boxAt({21, 0, -1}, 0.8f, 1.2f, 6));
    return b;
}

// Two ramps up to the centre platform, one on each long side, to slide down.
// Each climbs 1.9 m over 5 m (about 21 degrees).
inline std::vector<Ramp> makeArenaRamps() {
    Ramp north{{-2, 0, -8}, {2, 1.9f, -3}};
    north.axis = 2;
    north.upTowardsMax = true;   // high end at z = -3, against the platform
    Ramp south{{-2, 0, 3}, {2, 1.9f, 8}};
    south.axis = 2;
    south.upTowardsMax = false;  // high end at z = 3
    return {north, south};
}

inline std::vector<Vec3> arenaSpawns() {
    return {{0, 0.01f, 25}, {-20, 0.01f, -24}, {20, 0.01f, -24}, {24, 0.01f, 22}, {-24, 0.01f, 22}};
}

// An empty field for one-on-one weapon tests.
inline std::vector<Box> makeDuelField() { return {{{-200, -1, -200}, {200, 0, 200}}}; }

}  // namespace sim
