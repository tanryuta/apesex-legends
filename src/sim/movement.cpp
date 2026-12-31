#include "movement.hpp"

namespace sim {
namespace {

bool blocked(const Box& box, const std::vector<Box>& solids) {
    for (const Box& s : solids)
        if (overlaps(box, s)) return true;
    return false;
}

void updateStance(Body& b, const Command& cmd, const std::vector<Box>& solids) {
    if (cmd.crouch) {
        b.crouched = true;
    } else if (b.crouched && !blocked(b.boundsWithHeight(Body::kStandHeight), solids)) {
        b.crouched = false;  // only stand if there is headroom
    }
}

void updateSlide(Body& b, const Command& cmd, const MoveTuning& t, float dt) {
    b.boostCooldown = std::max(0.0f, b.boostCooldown - dt);
    const float speed = length(horizontal(b.velocity));

    // A slide starts on the moment you press crouch or land, not merely while crouched.
    const bool pressed = cmd.crouch && !b.crouchHeldBefore;
    const bool landed = b.grounded && !b.groundedBefore;
    if (!b.sliding && cmd.crouch && b.grounded && (pressed || landed) && speed >= t.slideMinSpeed) {
        b.sliding = true;
        if (b.boostCooldown <= 0) {
            const float boosted = std::max(speed, std::min(speed + t.slideBoost, t.slideMaxSpeed));
            b.velocity.x *= boosted / speed;
            b.velocity.z *= boosted / speed;
            b.boostCooldown = t.slideBoostCooldown;
        }
    } else if (b.sliding && (!cmd.crouch || !b.grounded || speed < t.slideEndSpeed)) {
        b.sliding = false;
    }
    b.crouchHeldBefore = cmd.crouch;
    b.groundedBefore = b.grounded;
}

void accelerate(Body& b, const Command& cmd, const MoveTuning& t, float dt) {
    // Normalising stops diagonal movement being 41% faster (the length of (1,1) is 1.41).
    Vec3 wish = forwardFrom(cmd.yaw, 0) * cmd.forward + rightFrom(cmd.yaw) * cmd.strafe;
    if (length(wish) > 1) wish = normalize(wish);

    if (b.sliding) {
        // exp() makes the slowdown the same whatever the step length is.
        const float keep = std::exp(-t.slideFriction * dt);
        b.velocity.x *= keep;
        b.velocity.z *= keep;
        return;
    }
    if (!b.grounded) {
        // Air control only limits speed *along the direction you press*, so turning in the
        // air bends your path without losing momentum.
        const Vec3 dir = normalize(wish);
        const float room = t.airSpeedCap - dot(horizontal(b.velocity), dir);
        if (room > 0) b.velocity += dir * std::min(room, t.airAccel * dt);
        return;
    }

    float maxSpeed = t.walkSpeed;
    if (b.crouched) maxSpeed = t.crouchSpeed;
    else if (cmd.sprint && cmd.forward > 0.5f && !cmd.ads && !cmd.fire) maxSpeed = t.sprintSpeed;
    if (cmd.ads) maxSpeed *= t.adsSpeedScale;

    const Vec3 difference = wish * maxSpeed - horizontal(b.velocity);
    const float step = std::min(length(difference), t.groundAccel * dt);
    b.velocity += normalize(difference) * step;
}

// Moves along one axis and pushes back out of anything hit. Doing X, Z and Y separately
// is what lets you slide along a wall instead of sticking to it.
void moveAxis(Body& b, float Vec3::*axis, const std::vector<Box>& solids, float dt) {
    // Rest slightly away from surfaces. Without the gap, float rounding can leave the body
    // overlapping a wall by a hair, and the next axis would push it out the wrong way.
    constexpr float kSkin = 0.001f;

    const float motion = b.velocity.*axis * dt;
    b.position.*axis += motion;
    for (const Box& s : solids) {
        const Box me = b.bounds();
        if (!overlaps(me, s)) continue;
        if (motion > 0) b.position.*axis -= (me.max.*axis - s.min.*axis) + kSkin;
        else b.position.*axis += (s.max.*axis - me.min.*axis) + kSkin;
        if (axis == &Vec3::y && motion <= 0) b.grounded = true;
        b.velocity.*axis = 0;
    }
}

}  // namespace

void updateMovement(Body& b, const Command& cmd, const std::vector<Box>& solids,
                    const MoveTuning& t, float dt) {
    updateStance(b, cmd, solids);
    updateSlide(b, cmd, t, dt);

    if (b.grounded && cmd.jump) {
        b.velocity.y = t.jumpSpeed;
        b.grounded = false;  // counts as airborne straight away, so slide speed is kept
        b.sliding = false;
    }
    accelerate(b, cmd, t, dt);

    const float speed = length(horizontal(b.velocity));
    if (speed > t.absoluteMaxSpeed) {
        b.velocity.x *= t.absoluteMaxSpeed / speed;
        b.velocity.z *= t.absoluteMaxSpeed / speed;
    }

    b.velocity.y -= t.gravity * dt;
    b.grounded = false;  // moveAxis sets it again if there is a floor
    moveAxis(b, &Vec3::x, solids, dt);
    moveAxis(b, &Vec3::z, solids, dt);
    moveAxis(b, &Vec3::y, solids, dt);
}

}  // namespace sim
