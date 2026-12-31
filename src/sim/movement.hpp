#pragma once
#include <vector>

#include "geometry.hpp"

namespace sim {

// One step of intent. A person fills it in from the keyboard and mouse, a bot fills it
// in from code. The simulation cannot tell which, so both obey exactly the same rules.
struct Command {
    float forward = 0, strafe = 0;  // -1 to 1
    float yaw = 0, pitch = 0;       // where to aim, radians
    bool jump = false, crouch = false, sprint = false;
    bool fire = false, ads = false, reload = false;
    int selectWeapon = -1;          // -1 keeps the current one
};

// Change these to change how the game feels.
struct MoveTuning {
    float walkSpeed = 4.8f;
    float sprintSpeed = 7.2f;
    float crouchSpeed = 2.4f;
    float adsSpeedScale = 0.6f;
    float groundAccel = 55;
    float airAccel = 30;
    float airSpeedCap = 2.0f;   // how much speed you can add in one direction while airborne
    float jumpSpeed = 5.6f;
    float gravity = 15;
    float slideMinSpeed = 5.5f; // must be moving this fast to start a slide
    float slideBoost = 2.5f;
    float slideMaxSpeed = 10;   // the boost never pushes you past this
    float slideFriction = 0.7f; // fraction of speed lost per second
    float slideEndSpeed = 3.0f;
    float slideBoostCooldown = 2;
    float absoluteMaxSpeed = 13;
};

struct Body {
    Vec3 position;  // centre of the feet
    Vec3 velocity;
    bool grounded = false, crouched = false, sliding = false;
    bool crouchHeldBefore = false, groundedBefore = false;
    float boostCooldown = 0;

    static constexpr float kHalfWidth = 0.4f;
    static constexpr float kStandHeight = 1.8f;
    static constexpr float kCrouchHeight = 1.15f;

    float height() const { return crouched ? kCrouchHeight : kStandHeight; }
    Vec3 eye() const { return position + Vec3{0, height() - 0.15f, 0}; }
    Box bounds() const { return boundsWithHeight(height()); }
    Box boundsWithHeight(float h) const {
        return boxAt(position, 2 * kHalfWidth, h, 2 * kHalfWidth);
    }
};

void updateMovement(Body& body, const Command& cmd, const std::vector<Box>& solids,
                    const MoveTuning& tuning, float dt);

}  // namespace sim
