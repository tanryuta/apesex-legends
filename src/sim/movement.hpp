#pragma once
#include <vector>

#include "geometry.hpp"

namespace sim {

// One step of intent. A person fills it in from the keyboard and mouse, a bot fills it
// in from code. The simulation cannot tell which, so both obey exactly the same rules.
struct Command {
    float forward = 0, strafe = 0;  // -1 to 1
    float yaw = 0, pitch = 0;       // where to aim, radians
    bool jump = false, crouch = false, sprint = false;  // held, not "just pressed"
    bool fire = false, ads = false, reload = false;
    int selectWeapon = -1;          // -1 keeps the current one
};

// Every number that changes how movement feels, in one place. docs/MOVEMENT_AND_GUNPLAY.md
// explains what each group does and why it has the value it has.
struct MoveTuning {
    // Running
    float walkSpeed = 4.8f;
    float sprintSpeed = 7.2f;
    float crouchSpeed = 2.4f;
    float adsSpeedScale = 0.6f;
    float groundAccel = 55;      // m/s^2 towards the speed you are asking for
    float overspeedDecay = 4.0f; // per second; how fast speed above your run speed bleeds off

    // Jumping
    float jumpSpeed = 5.6f;
    float gravity = 15;
    float coyoteTime = 0.10f;    // you can still jump this long after running off a ledge
    float jumpBuffer = 0.12f;    // a jump pressed this long before landing still happens

    // In the air
    float airAccel = 30;
    float airSpeedCap = 2.0f;    // speed you can add along the direction you press
    float airSpeedLimit = 7.2f;  // air control can turn you, but only push you up to this

    // Sliding
    float slideMinSpeed = 5.5f;  // must be moving this fast to start a slide
    float slideBoost = 2.5f;
    float slideMaxSpeed = 10;    // the boost never pushes you past this
    float slideFriction = 4.0f;  // m/s of speed lost per second
    float slideEndSpeed = 3.0f;
    float slideBoostCooldown = 2;
    float slideSlopeGravity = 1.6f;  // 1 = slopes pull as hard as real gravity; games exaggerate
    float slideSteer = 6;        // m/s^2 of sideways steering while sliding

    // Slopes and ledges
    float groundSnap = 0.3f;     // stay stuck to a slope that drops this much in one step
    float maxStepUp = 0.35f;     // walk onto a ramp's side only if it is this low
    float mantleMinHeight = 0.5f;   // ledge height above your feet
    float mantleMaxHeight = 1.7f;
    float mantleReach = 0.5f;    // how far ahead of you a ledge can be
    float mantleClimbSpeed = 4.5f;  // m/s up
    float mantleExitSpeed = 4.0f;   // m/s forward when the climb ends

    float absoluteMaxSpeed = 13;
};

struct Body {
    Vec3 position;  // centre of the feet
    Vec3 velocity;
    bool grounded = false, crouched = false, sliding = false;
    bool crouchHeldBefore = false, groundedBefore = false, jumpHeldBefore = false;
    float boostCooldown = 0;
    float sinceGrounded = 1000;  // seconds; 0 while standing on something
    float jumpQueued = 0;        // seconds left on a buffered jump press
    bool jumpedSinceGround = false;
    int rampUnder = -1;          // index of the ramp you stand on, or -1

    // Mantling: a short scripted climb that ignores input and gravity.
    bool mantling = false;
    float mantleTopY = 0;
    Vec3 mantleDirection;
    float mantleForwardLeft = 0;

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
                    const std::vector<Ramp>& ramps, const MoveTuning& tuning, float dt);

// The same, for places with no ramps.
inline void updateMovement(Body& body, const Command& cmd, const std::vector<Box>& solids,
                           const MoveTuning& tuning, float dt) {
    updateMovement(body, cmd, solids, {}, tuning, dt);
}

}  // namespace sim
