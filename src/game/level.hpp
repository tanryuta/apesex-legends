#pragma once
// Draws an arena: its boxes by what they are made of, ramps, doors swinging on their
// hinges, ropes as jungle vines, and the jungle round the walls and over the Packhouse.
#include <vector>

#include "../sim/map.hpp"
#include "gfx.hpp"

class LevelView {
public:
    // `surfaces` and `tints` may be empty (the practice arena), which draws plain concrete.
    // Bakes everything that never moves into a few meshes, one per colour.
    void build(gfx::Kit& kit, const std::vector<sim::Box>& solids, const std::vector<sim::Surface>& surfaces,
               const std::vector<int>& tints, const std::vector<sim::Ramp>& ramps, bool scenery);
    void unload();
    // `eye` is where the camera is: leaves on a vine right in front of it get out of the way.
    void draw(gfx::Kit& kit, const sim::World& world, sim::Vec3 eye = {0, -100, 0}) const;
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
