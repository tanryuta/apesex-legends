#pragma once
// The monkeys and their guns, built from lit shapes. Nothing here changes the rules: the
// hit boxes stay where src/sim puts them and the models are drawn to fill them.
#include "gfx.hpp"
#include "viewmodel.hpp"

namespace models {

struct Look {
    Color fur, skin, frames, team, teamDark;
};

// A different fur and frame colour for each slot in a team, and the team's colour on the
// vest and headband, so you can tell friend from foe at a glance and each monkey apart.
// Team colours are about sides, not teams: whichever team `yours` is, it is green and the
// other team is red.
Look lookFor(int slot, int team, int yours);
Color teamColour(int team, int yours);

// A knocked out player: a big banana with a ribbon and a fruit label in their team's colour. `middle` is
// its centre, `along` runs from stalk to tip, and `belly` is the way the curve bulges.
void drawFallen(gfx::Kit& kit, const Look& look, sim::Vec3 middle, sim::Vec3 along, sim::Vec3 belly, float size);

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
    viewmodel::Hold hold;     // the pump and the banana's spin
    bool flash = false;       // just hit: drawn white
    // On a rope: the off-hand lets go of the gun and holds it here (sim::ropeHandhold).
    bool holdRope = false;
    sim::Vec3 ropeHand;
};

struct Hands {
    sim::Vec3 trigger, support, muzzle;
};

// A weapon with its grip at `grip`, pointing along `forward`. Returns where hands go. Its
// sight line is viewmodel::sightOf(weapon).height above the grip. `pump` is 0 to 1.
Hands drawGun(gfx::Kit& kit, int gun, sim::Vec3 grip, sim::Vec3 forward, sim::Vec3 up, float flash = 0,
              bool white = false, float pump = 0);

void drawMonkey(gfx::Kit& kit, const Look& look, const Pose& pose, float muzzleFlash = 0);

// The player's own arms and weapon in front of the camera.
struct ViewModel {
    int gun = 0;
    float kick = 0;       // 0 to 1, just fired
    float lower = 0;      // 0 to 1, lowered while reloading
    float bob = 0;        // radians, from distance walked
    float flash = 0;
    float ads = 0;        // 0 at the hip, 1 with the sight at the eye
    viewmodel::Hold hold; // animations; fades out while aiming
    // Riding a rope: the off-hand reaches from the gun to `ropeHand` on the rope (0 to 1 as
    // it reaches), and `climbed` metres up it sets where the fingers are in their grip.
    float ropeGrip = 0;
    sim::Vec3 ropeHand, ropeAlong{0, 1, 0};
    float climbed = 0;
};
void drawViewModel(gfx::Kit& kit, const Look& look, sim::Vec3 eye, float yaw, float pitch, const ViewModel& v);

}  // namespace models
