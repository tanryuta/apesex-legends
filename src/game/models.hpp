#pragma once
// The monkeys and their guns, built from lit shapes. Nothing here changes the rules: the
// hit boxes stay where src/sim puts them and the models are drawn to fill them.
#include "gfx.hpp"

namespace models {

struct Look {
    Color fur, skin, frames, team, teamDark;
};

// A different fur and frame colour for each slot in a team, and the team's colour on the
// vest and headband, so you can tell friend from foe at a glance and each monkey apart.
Look lookFor(int slot, int team);
Color teamColour(int team);

struct Pose {
    sim::Vec3 feet;
    float yaw = 0, pitch = 0;
    float height = 1.8f;      // 1.8 standing, less crouching
    float walkPhase = 0;      // radians; advances with distance travelled
    float walkAmount = 0;     // 0 standing still to 1 running
    bool sliding = false, airborne = false, onRope = false;
    int gun = 0;
    float kick = 0;           // 0 to 1, just fired
    float lower = 0;          // 0 to 1, gun lowered while reloading or swapping
    bool flash = false;       // just hit: drawn white
};

struct Hands {
    sim::Vec3 trigger, support, muzzle;
};

// A gun with its grip at `grip`, pointing along `forward`. Returns where hands go.
// `aimed` leaves out the optic's tube and glass, so you look through its ring.
Hands drawGun(gfx::Kit& kit, int gun, sim::Vec3 grip, sim::Vec3 forward, sim::Vec3 up, float flash = 0,
              bool white = false, bool aimed = false);

void drawMonkey(gfx::Kit& kit, const Look& look, const Pose& pose, float muzzleFlash = 0);

// The player's own arms and gun in front of the camera.
// `ads` from 0 (hip) to 1 (sights at the eye).
void drawViewModel(gfx::Kit& kit, const Look& look, sim::Vec3 eye, float yaw, float pitch, int gun, float kick,
                   float lower, float bob, float flash, float ads);

}  // namespace models
