#pragma once
// Draws an arena: its boxes by what they are made of, ramps, doors swinging on their
// hinges, ropes, the capture zone, and some scenery outside the walls.
#include <vector>

#include "../sim/map.hpp"
#include "gfx.hpp"

class LevelView {
public:
    // `surfaces` and `tints` may be empty (the practice arena), which draws plain concrete.
    // Bakes everything that never moves into a few meshes, one per colour.
    void build(const gfx::Kit& kit, const std::vector<sim::Box>& solids, const std::vector<sim::Surface>& surfaces,
               const std::vector<int>& tints, const std::vector<sim::Ramp>& ramps, bool scenery);
    void unload();
    void draw(gfx::Kit& kit, const sim::World& world, float time) const;
    // The zone: `holder` is -1 nobody, 0 or 1 a team, 2 contested.
    void drawZone(gfx::Kit& kit, sim::Vec3 centre, float radius, int holder, float time) const;
    // A soft dark patch on whatever is under a fighter's feet.
    void drawShadow(gfx::Kit& kit, const sim::World& world, sim::Vec3 feet) const;

private:
    struct Baked {
        Mesh mesh;
        Color colour;
        gfx::Finish finish;
    };
    std::vector<Baked> baked_;
};
