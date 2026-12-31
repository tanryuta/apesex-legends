#include "movement.hpp"

namespace sim {
namespace {

constexpr float kSkin = 0.001f;  // rest this far from surfaces; see moveAxis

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
    // Landing with crouch held is what chains slide -> jump -> slide ("slide-hopping").
    const bool pressed = cmd.crouch && !b.crouchHeldBefore;
    const bool landed = b.grounded && !b.groundedBefore;
    if (!b.sliding && cmd.crouch && b.grounded && (pressed || landed) && speed >= t.slideMinSpeed) {
        b.sliding = true;
        // The boost has a cooldown, so hopping can keep your speed but not grow it forever.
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
}

void setHorizontalSpeed(Body& b, float speed) {
    const float now = length(horizontal(b.velocity));
    if (now < 1e-6f) return;
    b.velocity.x *= speed / now;
    b.velocity.z *= speed / now;
}

void slide(Body& b, Vec3 wish, const std::vector<Ramp>& ramps, const MoveTuning& t, float dt) {
    // On a slope, the part of gravity that runs along the surface pushes you downhill.
    // For a surface with unit normal n, its horizontal part is g * n.y * (n.x, n.z).
    if (b.rampUnder >= 0) {
        const Vec3 n = ramps[static_cast<std::size_t>(b.rampUnder)].normal();
        const float pull = t.gravity * t.slideSlopeGravity * n.y;
        b.velocity.x += n.x * pull * dt;
        b.velocity.z += n.z * pull * dt;
    }
    // Friction takes off a fixed amount of speed per second. (A fraction per second would
    // fight harder the faster you go, so no slope could ever speed you up.)
    const float speed = length(horizontal(b.velocity));
    setHorizontalSpeed(b, std::max(0.0f, speed - t.slideFriction * dt));

    // A little steering: push sideways, then put the speed back, so it turns but never adds.
    const Vec3 dir = normalize(horizontal(b.velocity));
    const Vec3 side = wish - dir * dot(wish, dir);
    const float before = length(horizontal(b.velocity));
    b.velocity += side * (t.slideSteer * dt);
    setHorizontalSpeed(b, before);
}

void accelerate(Body& b, const Command& cmd, const std::vector<Ramp>& ramps, const MoveTuning& t,
                float dt) {
    // Normalising stops diagonal movement being 41% faster (the length of (1,1) is 1.41).
    Vec3 wish = forwardFrom(cmd.yaw, 0) * cmd.forward + rightFrom(cmd.yaw) * cmd.strafe;
    if (length(wish) > 1) wish = normalize(wish);

    if (b.sliding) {
        slide(b, wish, ramps, t, dt);
        return;
    }
    if (!b.grounded) {
        // Air control only limits speed *along the direction you press*, so pressing to
        // the side bends your path. The second limit stops you gaining speed by doing that
        // over and over (Quake-style air strafing): you can turn, but not speed up past
        // airSpeedLimit, or past what you already had.
        const float before = length(horizontal(b.velocity));
        const Vec3 dir = normalize(wish);
        const float room = t.airSpeedCap - dot(horizontal(b.velocity), dir);
        if (room > 0) b.velocity += dir * std::min(room, t.airAccel * dt);
        const float limit = std::max(before, t.airSpeedLimit);
        if (length(horizontal(b.velocity)) > limit) setHorizontalSpeed(b, limit);
        return;
    }

    float maxSpeed = t.walkSpeed;
    if (b.crouched) maxSpeed = t.crouchSpeed;
    else if (cmd.sprint && cmd.forward > 0.5f && !cmd.ads && !cmd.fire) maxSpeed = t.sprintSpeed;
    if (cmd.ads) maxSpeed *= t.adsSpeedScale;

    // Landing faster than you can run (after a slide or a hop) bleeds the extra off over
    // a moment instead of in one step, so momentum feels like momentum.
    float target = maxSpeed;
    const float speed = length(horizontal(b.velocity));
    if (speed > maxSpeed && length(wish) > 0.1f) {
        target = maxSpeed + (speed - maxSpeed) * std::exp(-t.overspeedDecay * dt);
        setHorizontalSpeed(b, target);
    }
    const Vec3 difference = wish * target - horizontal(b.velocity);
    const float step = std::min(length(difference), t.groundAccel * dt);
    b.velocity += normalize(difference) * step;
}

// The highest point of a ramp under the body's feet, or below -1000 if none.
float rampHeightUnder(const Body& b, const Ramp& r) {
    const Vec3 p{std::clamp(b.position.x, r.min.x, r.max.x), 0,
                 std::clamp(b.position.z, r.min.z, r.max.z)};
    return r.surfaceAt(p);
}

bool overRamp(const Box& me, const Ramp& r) {
    return me.min.x < r.max.x && me.max.x > r.min.x && me.min.z < r.max.z && me.max.z > r.min.z;
}

// Moves along one axis and pushes back out of anything hit. Doing X, Z and Y separately
// is what lets you slide along a wall instead of sticking to it.
void moveAxis(Body& b, float Vec3::*axis, const std::vector<Box>& solids,
              const std::vector<Ramp>& ramps, const MoveTuning& t, bool canStep, float dt) {
    const Vec3 start = b.position;
    const float motion = b.velocity.*axis * dt;
    b.position.*axis += motion;
    const bool vertical = axis == &Vec3::y;
    for (const Box& s : solids) {
        const Box me = b.bounds();
        if (!overlaps(me, s)) continue;
        // A lip low enough to step onto (the top of a ramp meeting a platform, say).
        if (!vertical && canStep && s.max.y - b.position.y <= t.maxStepUp) {
            Body raised = b;
            raised.position.y = s.max.y + kSkin;
            if (!blocked(raised.bounds(), solids)) {
                b.position.y = raised.position.y;
                continue;
            }
        }
        // Without the gap, float rounding can leave the body overlapping a wall by a hair,
        // and the next axis would push it out the wrong way.
        if (motion > 0) b.position.*axis -= (me.max.*axis - s.min.*axis) + kSkin;
        else b.position.*axis += (s.max.*axis - me.min.*axis) + kSkin;
        if (vertical && motion <= 0) b.grounded = true;
        b.velocity.*axis = 0;
    }
    if (vertical) return;
    // The side of a ramp is a wall where it is tall and a step where it is low.
    for (const Ramp& r : ramps) {
        if (!overRamp(b.bounds(), r) || b.position.y >= r.max.y) continue;
        if (rampHeightUnder(b, r) - b.position.y > t.maxStepUp + kSkin) {
            b.position = start;
            b.velocity.*axis = 0;
            return;
        }
    }
}

// Puts the feet on the surface of a ramp after the vertical move.
void landOnRamps(Body& b, const std::vector<Ramp>& ramps, const MoveTuning& t, bool wasGrounded) {
    b.rampUnder = -1;
    if (b.velocity.y > 0) return;  // going up: a jump must not be pulled back down
    for (std::size_t i = 0; i < ramps.size(); ++i) {
        const Ramp& r = ramps[i];
        if (!r.inside(b.position)) continue;
        const float surface = r.surfaceAt(b.position);
        const float gap = b.position.y - surface;
        // Below the surface: step up onto it. Just above it and on the ground last step:
        // stick to it, so running downhill doesn't turn into a series of tiny falls.
        const bool sink = gap < 0 && -gap <= t.maxStepUp + 0.5f;
        const bool snap = gap >= 0 && gap <= t.groundSnap && wasGrounded;
        if (!sink && !snap) continue;
        b.position.y = surface;
        b.velocity.y = 0;
        b.grounded = true;
        b.rampUnder = static_cast<int>(i);
    }
}

bool tryStartMantle(Body& b, const Command& cmd, const std::vector<Box>& solids,
                    const MoveTuning& t) {
    if (b.grounded || b.sliding || cmd.forward < 0.5f) return false;
    const Vec3 dir = forwardFrom(cmd.yaw, 0);
    Body probe = b;
    probe.position += dir * t.mantleReach;
    for (const Box& s : solids) {
        if (!overlaps(probe.bounds(), s)) continue;
        const float height = s.max.y - b.position.y;
        if (height < t.mantleMinHeight || height > t.mantleMaxHeight) continue;
        // There must be room to stand on top, and room to climb straight up to it.
        Body top = b;
        top.crouched = false;
        top.position.y = s.max.y + kSkin;
        const Box climb{b.bounds().min, top.bounds().max};
        top.position += dir * (t.mantleReach + Body::kHalfWidth);
        if (blocked(top.bounds(), solids) || blocked(climb, solids)) continue;
        b.mantling = true;
        b.crouched = false;
        b.mantleTopY = top.position.y;
        b.mantleDirection = dir;
        b.mantleForwardLeft = t.mantleReach + Body::kHalfWidth;
        b.velocity = {};
        return true;
    }
    return false;
}

void updateMantle(Body& b, const std::vector<Box>& solids, const MoveTuning& t, float dt) {
    if (b.position.y < b.mantleTopY) {  // first straight up...
        b.position.y = std::min(b.mantleTopY, b.position.y + t.mantleClimbSpeed * dt);
        return;
    }
    // ...then over the edge.
    const float step = std::min(b.mantleForwardLeft, t.mantleClimbSpeed * dt);
    b.mantleForwardLeft -= step;
    b.velocity = b.mantleDirection * (step / dt);
    moveAxis(b, &Vec3::x, solids, {}, t, false, dt);
    moveAxis(b, &Vec3::z, solids, {}, t, false, dt);
    if (b.mantleForwardLeft <= 0) {
        b.mantling = false;
        b.velocity = b.mantleDirection * t.mantleExitSpeed;
    }
}

}  // namespace

void updateMovement(Body& b, const Command& cmd, const std::vector<Box>& solids,
                    const std::vector<Ramp>& ramps, const MoveTuning& t, float dt) {
    // Jump is a press, not a hold, so holding space doesn't bunny-hop for you. A press is
    // remembered for a moment (the buffer), so pressing slightly before landing still counts.
    const bool jumpPressed = cmd.jump && !b.jumpHeldBefore;
    if (jumpPressed) b.jumpQueued = t.jumpBuffer;
    else b.jumpQueued = std::max(0.0f, b.jumpQueued - dt);
    b.jumpHeldBefore = cmd.jump;
    if (b.grounded) {
        b.sinceGrounded = 0;
        b.jumpedSinceGround = false;
    } else {
        b.sinceGrounded += dt;
    }

    if (b.mantling) {
        updateMantle(b, solids, t, dt);
        b.groundedBefore = b.grounded = false;
        return;
    }

    updateStance(b, cmd, solids);
    updateSlide(b, cmd, t, dt);
    const bool wasGrounded = b.grounded;
    b.groundedBefore = b.grounded;

    // Coyote time: a few steps of grace after running off a ledge.
    const bool canJump = (b.grounded || b.sinceGrounded <= t.coyoteTime) && !b.jumpedSinceGround;
    if ((jumpPressed || b.jumpQueued > 0) && canJump) {
        b.velocity.y = t.jumpSpeed;
        b.grounded = false;  // counts as airborne straight away, so slide speed is kept
        b.sliding = false;
        b.jumpQueued = 0;
        b.jumpedSinceGround = true;
        b.rampUnder = -1;
    }
    accelerate(b, cmd, ramps, t, dt);

    const float speed = length(horizontal(b.velocity));
    if (speed > t.absoluteMaxSpeed) setHorizontalSpeed(b, t.absoluteMaxSpeed);

    b.velocity.y -= t.gravity * dt;
    const bool canStep = b.grounded;
    b.grounded = false;  // moveAxis sets it again if there is a floor
    moveAxis(b, &Vec3::x, solids, ramps, t, canStep, dt);
    moveAxis(b, &Vec3::z, solids, ramps, t, canStep, dt);
    moveAxis(b, &Vec3::y, solids, ramps, t, false, dt);
    landOnRamps(b, ramps, t, wasGrounded && !b.jumpedSinceGround);
    if (b.grounded) b.jumpedSinceGround = false;

    tryStartMantle(b, cmd, solids, t);
}

}  // namespace sim
