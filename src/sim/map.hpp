#pragma once
#include <array>
#include <string>
#include <vector>

#include "world.hpp"

namespace sim {

// What a box is, so the game can draw it. The rules ignore it.
enum class Surface { Ground, Boundary, Concrete, Slab, Roof, Container, Crate, Metal, Trim };

// One playable arena: the level, its moving parts, and where each team starts.
struct ArenaMap {
    std::string name;
    std::vector<Box> solids;
    std::vector<Surface> surfaces;  // one per solid
    std::vector<int> tints;         // one per solid; picks a colour for containers
    std::vector<Ramp> ramps;
    std::vector<Rope> ropes;
    std::vector<Door> doors;
    std::array<std::vector<Vec3>, 2> spawns;
    std::array<float, 2> spawnYaw{};
    // During the loadout phase each team is held inside its spawn room.
    std::array<Box, 2> spawnRooms{};
    Vec3 longshotSpot;  // where the power weapon appears
    // Search and destroy: the two places the charge can be planted, A then B. Both lie on the
    // line halfway between the spawns, so neither team is closer to either site.
    std::array<Box, 2> sites{};
    // The middle of a site's floor: where bots stand to plant.
    Vec3 siteSpot(int site) const {
        const Box& s = sites[static_cast<std::size_t>(site)];
        return {(s.min.x + s.max.x) / 2, s.min.y, (s.min.z + s.max.z) / 2};
    }
    Box bounds;                     // the playable floor

    bool inSpawnRoom(int team, Vec3 feet) const {
        const Box& r = spawnRooms[static_cast<std::size_t>(team)];
        return feet.x >= r.min.x && feet.x <= r.max.x && feet.z >= r.min.z && feet.z <= r.max.z;
    }
    // A world with this map's level, ramps, ropes and doors, and nobody in it yet.
    World makeWorld(std::uint64_t seed) const;
};

// Bananaworks: a banana packing plant. In the middle is the Packhouse, a two-storey
// building with four outside doors, two inside, two climbing ropes up its walls, vault-
// through windows, a stairwell each side, a hole in the middle floor you can climb
// through and hatches onto the roof. docs/ARENA_DESIGN.md walks through it.
// The map has point symmetry: turn it half a turn around the centre and it is the same,
// so neither team has a better side.
ArenaMap makeBananaworks();

// A rectangle minus some holes, as a few rectangles. u and v are any two axes.
struct Rect {
    float u0, u1, v0, v1;
};
std::vector<Rect> subtractRects(Rect whole, const std::vector<Rect>& holes);

}  // namespace sim
