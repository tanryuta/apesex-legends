#pragma once
// How weapons sit and move in front of the camera: where each sight is, how far it zooms,
// and the animations for drawing, putting away and swinging. Plain maths, no drawing, so the
// tests can check that a sight sits on the aim point and that animations end where they
// should. Nothing here changes the rules: see kSwapSeconds in world.cpp for those.
#include "../sim/weapon.hpp"

namespace viewmodel {

// A weapon's sight, in the weapon's own frame.
struct Sight {
    float zoom = 1;       // how much bigger things look than from the hip
    float height = 0.09f; // of the sight line above the grip, metres
    float grip = 0.22f;   // how far in front of the eye the grip is held while aiming
    bool scope = false;   // fills the screen, instead of being seen as part of the gun
};
const Sight& sightOf(int weapon);

// The horizontal field of view that makes things look `zoom` times bigger than `baseFov`.
// Zoom is a ratio of tangents, not of angles: 3x of 95 degrees is 40 degrees, not 32.
float zoomedFov(float baseFov, float zoom);

// A change to how a weapon is held. All zero is the normal hold.
struct Hold {
    float right = 0, up = 0, forward = 0;   // metres
    float yaw = 0, pitch = 0, roll = 0;     // degrees
    float spin = 0;                         // degrees about the finger ring; the banana only
    float pump = 0;                         // 0 to 1, the Scattergun's pump pulled back
};
Hold scaled(const Hold& h, float amount);
Hold operator+(const Hold& a, const Hold& b);

inline constexpr float kStowSeconds = 0.12f;  // the old weapon dropping out of view
// The old weapon, `t` seconds after the switch, up to kStowSeconds.
Hold stowHold(float t);
// The new weapon, `t` seconds after it starts to come up. Each has its own move.
Hold equipHold(int weapon, float t);
float equipSeconds(int weapon);  // after this, equipHold is the normal hold
// The banana's slash, `t` seconds in. Swings alternate sides.
Hold swingHold(float t, bool fromLeft);
// The Scattergun's pump after a shot, 0 to 1.
float pumpAfterShot(float sinceShot);

}  // namespace viewmodel
