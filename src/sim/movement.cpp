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
    if (!b.sliding && cmd.crouch && b.grounded && (pressed || landed) && speed >= t.slideMinSpeed * b.speedScale) {
        b.sliding = true;
        b.slideTime = 0;
        // The boost has a cooldown, so hopping can keep your speed but not grow it forever.
        if (b.boostCooldown <= 0) {
            const float boosted = std::max(speed, std::min(speed + t.slideBoost, t.slideMaxSpeed));
            b.velocity.x *= boosted / speed;
            b.velocity.z *= boosted / speed;
            b.boostCooldown = t.slideBoostCooldown;
        }
    } else if (b.sliding && (!cmd.crouch || !b.grounded || speed < t.slideEndSpeed)) {
        b.sliding = false;
    } else if (b.sliding) {
        b.slideTime += dt;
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
        if (b.tapStrafeLeft > 0 && length(wish) > 0.1f) {
            // Tap strafe: swing the velocity towards where you now press, keeping its speed.
            const Vec3 v = horizontal(b.velocity);
            const float speed = length(v);
            const float have = yawOf(v), want = yawOf(wish);
            const float turn = std::clamp(wrapAngle(want - have), -t.tapStrafeTurnRate * dt,
                                          t.tapStrafeTurnRate * dt);
            const Vec3 dir = forwardFrom(have + turn, 0);
            b.velocity.x = dir.x * speed;
            b.velocity.z = dir.z * speed;
            return;
        }
        // Source air acceleration (PM_AirAccelerate). Only the part of your velocity along
        // the direction you press counts, and that part can only be raised to airWishSpeed.
        // Press straight ahead at speed and nothing happens. Press to the side while turning
        // the mouse the same way, and every step finds fresh room: that is air strafing.
        const float wishLength = std::min(1.0f, length(wish));
        if (wishLength < 0.1f) return;
        const Vec3 dir = normalize(wish);
        const float before = length(horizontal(b.velocity));
        const float room = t.airWishSpeed * wishLength - dot(horizontal(b.velocity), dir);
        if (room <= 0) return;
        b.velocity += dir * std::min(room, t.airAccelerate * t.sprintSpeed * wishLength * dt);
        // Diminishing returns at high speed keep a long strafe chain from getting silly.
        const float after = length(horizontal(b.velocity));
        if (after > before && after > t.airSoftCap) {
            const float base = std::max(before, t.airSoftCap);
            setHorizontalSpeed(b, base + (after - base) * t.airSoftCapScale);
        }
        return;
    }

    float maxSpeed = t.walkSpeed;
    if (b.crouched) maxSpeed = t.crouchSpeed;
    else if (cmd.sprint && cmd.forward > 0.5f && !cmd.ads && !cmd.fire) maxSpeed = t.sprintSpeed;
    if (cmd.ads) maxSpeed *= t.adsSpeedScale;
    maxSpeed *= b.speedScale;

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

// The side of a ramp is a wall where it is taller than a step.
bool besideTallRamp(const Body& b, const Ramp& r, const MoveTuning& t) {
    return overRamp(b.bounds(), r) && b.position.y < r.max.y &&
           rampHeightUnder(b, r) - b.position.y > t.maxStepUp + kSkin;
}

// How far outside the ramp the middle of the body is, along one axis. 0 if it isn't.
float outside(const Body& b, const Ramp& r, float Vec3::*axis) {
    return b.position.*axis - std::clamp(b.position.*axis, r.min.*axis, r.max.*axis);
}

// Remembers a hard hit on a wall, for wall bounces. Running along a wall barely pushes
// into it, so it doesn't count.
void noteWallHit(Body& b, float Vec3::*axis, float motion) {
    const float into = std::fabs(b.velocity.*axis);
    if (into < 1.5f) return;
    Vec3 n;
    n.*axis = motion > 0 ? -1.0f : 1.0f;
    b.wallNormal = n;
    b.wallImpact = into;
    b.sinceWallHit = 0;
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
        if (!vertical && !canStep) noteWallHit(b, axis, motion);
        b.velocity.*axis = 0;
    }
    if (vertical) return;
    for (const Ramp& r : ramps) {
        if (!besideTallRamp(b, r, t)) continue;
        // Dropping off the side leaves you overlapping it. You may still move away or along
        // it, or it would hold on to you; slipOffRamps does the rest.
        Body before = b;
        before.position = start;
        if (besideTallRamp(before, r, t) && motion * outside(b, r, axis) >= 0) continue;
        if (!canStep) noteWallHit(b, axis, motion);
        b.position = start;
        b.velocity.*axis = 0;
        return;
    }
}

// Having dropped off the side of a ramp, ease out of it, away from its middle.
void slipOffRamps(Body& b, const std::vector<Box>& solids, const std::vector<Ramp>& ramps, const MoveTuning& t, float dt) {
    constexpr float kSpeed = 4;
    for (const Ramp& r : ramps) {
        if (!besideTallRamp(b, r, t)) continue;
        for (float Vec3::*axis : {&Vec3::x, &Vec3::z}) {
            const float out = outside(b, r, axis);
            if (out == 0) continue;
            const float left = Body::kHalfWidth + kSkin - std::fabs(out);
            Body moved = b;
            moved.position.*axis += std::copysign(std::min(left, kSpeed * dt), out);
            if (!blocked(moved.bounds(), solids)) b.position = moved.position;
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
        // If you hit the wall this step, the collision already zeroed that speed.
        b.mantleEntrySpeed = std::max(length(horizontal(b.velocity)),
                                      b.sinceWallHit <= 0 ? b.wallImpact : 0.0f);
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

float speedNow(const Body& b) { return length(horizontal(b.velocity)); }

void markTech(Body& b, Tech tech) {
    b.lastTech = tech;
    ++b.techCount;
}

void wallBounce(Body& b, Vec3 normal, float speedIn, const Command& cmd, const MoveTuning& t) {
    // Keep the speed along the wall, replace the speed into it with a push away from it,
    // and add a little of where you are pressing so the bounce can be aimed.
    const Vec3 v = horizontal(b.velocity);
    const Vec3 along = v - normal * dot(v, normal);
    Vec3 wish = forwardFrom(cmd.yaw, 0) * cmd.forward + rightFrom(cmd.yaw) * cmd.strafe;
    wish = normalize(wish);
    const float out = std::max(t.wallBounceOut, speedIn * t.wallBounceKeep);
    const Vec3 push = normal * out + wish * 1.5f;
    b.velocity = {along.x + push.x, t.wallBounceUp, along.z + push.z};
    // Keep the whole bounce between the slowest and fastest Apex allows.
    const float whole = length(b.velocity), flat = length(horizontal(b.velocity));
    const float wanted = std::clamp(whole, t.wallBounceMinSpeed, t.wallBounceMaxSpeed);
    if (flat > 0.01f && wanted != whole) {
        const float keepFlat = std::sqrt(std::max(0.0f, wanted * wanted - t.wallBounceUp * t.wallBounceUp));
        setHorizontalSpeed(b, keepFlat);
    }
    b.lastBounceNormal = normal;
    b.bouncedSinceGround = true;
    b.sinceWallHit = 1000;
    b.jumpQueued = 0;
    b.jumpedSinceGround = true;
    markTech(b, Tech::WallBounce);
}

bool canBounceOff(const Body& b, Vec3 normal) {
    return !b.bouncedSinceGround || dot(normal, b.lastBounceNormal) < 0.7f;
}

void superglide(Body& b, const MoveTuning& t) {
    b.position.y = std::max(b.position.y, b.mantleTopY);
    const Vec3 dir = b.mantleDirection;
    b.velocity = {dir.x * t.superglideSpeed, t.superglideUp, dir.z * t.superglideSpeed};
    b.mantling = false;
    b.jumpedSinceGround = true;
    b.sinceMantleJump = 1000;
    markTech(b, Tech::Superglide);
}

// A jump pressed during a climb. Returns true if it ended the climb.
bool jumpOutOfMantle(Body& b, const Command& cmd, const MoveTuning& t) {
    const bool forward = cmd.forward > 0.5f;
    const bool nearTop = b.position.y >= b.mantleTopY - t.mantleJumpWindow;
    // Crouch pressed with the jump, or just before it: a superglide.
    if (nearTop && b.sinceCrouchPress <= t.superglideWindow) {
        superglide(b, t);
        return true;
    }
    if (forward && nearTop) {
        // Mantle jump: pop up over the edge with a burst of speed.
        b.position.y = std::max(b.position.y, b.mantleTopY);
        const Vec3 dir = b.mantleDirection;
        b.velocity = {dir.x * t.mantleJumpForward, t.mantleJumpUp, dir.z * t.mantleJumpForward};
        b.mantling = false;
        b.jumpedSinceGround = true;
        b.sinceMantleJump = 0;
        markTech(b, Tech::MantleJump);
        return true;
    }
    const Vec3 normal = b.mantleDirection * -1.0f;
    if (!forward && !nearTop && canBounceOff(b, normal)) {
        b.mantling = false;
        b.velocity = {};
        wallBounce(b, normal, b.mantleEntrySpeed, cmd, t);
        return true;
    }
    return false;
}

int moveKeys(const Command& cmd) {
    return (cmd.forward > 0.1f ? 1 : 0) | (cmd.forward < -0.1f ? 2 : 0) | (cmd.strafe > 0.1f ? 4 : 0) |
           (cmd.strafe < -0.1f ? 8 : 0);
}

// Where your feet are while you ride rope r at fraction `along`.
Vec3 ropeFeet(const Rope& r, float along, Vec3 side, const MoveTuning& t) {
    Vec3 p = r.at(along) - Vec3{0, t.ropeHang, 0} + side * t.ropeSideOffset;
    p.y = std::max(p.y, std::min(r.a.y, r.b.y));
    return p;
}

// Picks the side of a climbing rope to hang on: the side you reached it from, or if a
// wall is there (or you are right under it), the clear side nearest to that. Your eyes
// end up beside the rope instead of inside it, so you can look round and shoot. Ziplines
// keep you underneath, where the rope is already below your eyes.
Vec3 chooseRopeSide(const Rope& r, float along, float dir, Vec3 chest, float yaw, const std::vector<Box>& solids,
                    const MoveTuning& t, float height) {
    if (!r.climbing()) return {};
    Vec3 want = horizontal(chest - r.at(along));
    if (length(want) < 0.05f) want = horizontal(forwardFrom(yaw, 0)) * -1.0f;  // the rope in front of you
    if (length(want) < 0.05f) want = {0, 0, 1};
    want = normalize(want);
    const float end = dir > 0 ? 1.0f : 0.0f;
    for (const float turn : {0.0f, 45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f, 180.0f}) {
        const float c = std::cos(radians(turn)), s = std::sin(radians(turn));
        const Vec3 side{want.x * c - want.z * s, 0, want.x * s + want.z * c};
        bool clear = true;
        for (int i = 0; i <= 8 && clear; ++i) {  // all the way to the end you are riding to
            const float at = along + (end - along) * static_cast<float>(i) / 8;
            clear = !blocked(boxAt(ropeFeet(r, at, side, t), 2 * Body::kHalfWidth, height, 2 * Body::kHalfWidth), solids);
        }
        if (clear) return side;
    }
    return {};  // boxed in on every side: hang on the rope itself, as before
}

bool tryGrabRope(Body& b, const Command& cmd, bool usePressed, const std::vector<Rope>& ropes,
                 const std::vector<Box>& solids, const MoveTuning& t) {
    if (b.ropeCooldown > 0 || ropes.empty()) return false;
    // A press grabs a rope in reach; holding use in the air catches one as you fly past.
    if (!usePressed && !(cmd.use && !b.grounded)) return false;
    const Vec3 chest = b.position + Vec3{0, t.ropeHang, 0};
    for (std::size_t i = 0; i < ropes.size(); ++i) {
        const Rope& r = ropes[i];
        const float along = r.nearest(chest);
        if (length(r.at(along) - chest) > t.ropeReach) continue;
        float dir = 1;
        if (!r.climbing()) dir = dot(forwardFrom(cmd.yaw, cmd.pitch), r.b - r.a) >= 0 ? 1.0f : -1.0f;
        if ((dir > 0 && along > 0.97f) || (dir < 0 && along < 0.03f)) continue;  // already at the end
        b.rope = static_cast<int>(i);
        b.ropeT = along;
        b.ropeDirection = dir;
        b.ropeSide = chooseRopeSide(r, along, dir, chest, cmd.yaw, solids, t, b.height());
        b.mantling = b.sliding = false;
        return true;
    }
    return false;
}

void leaveRope(Body& b, const MoveTuning& t) {
    b.rope = -1;
    b.ropeCooldown = t.ropeRegrab;
    b.grounded = false;
    b.jumpedSinceGround = true;
    b.bouncedSinceGround = false;
}

void rideRope(Body& b, const Command& cmd, bool jumpPressed, const std::vector<Rope>& ropes,
              const MoveTuning& t, float dt) {
    const Rope& r = ropes[static_cast<std::size_t>(b.rope)];
    const float speed = r.climbing() ? t.ropeClimbSpeed : t.ziplineSpeed;
    const Vec3 along = normalize(r.b - r.a) * b.ropeDirection;
    const Vec3 ride = along * speed;

    if (jumpPressed) {
        // Jump off: keep some of the ride, push where you look, and go up.
        const Vec3 look = horizontal(forwardFrom(cmd.yaw, 0));
        const Vec3 keep = horizontal(ride) * 0.6f;
        b.velocity = {keep.x + look.x * t.ropeJumpOut, t.ropeJumpUp, keep.z + look.z * t.ropeJumpOut};
        leaveRope(b, t);
        markTech(b, Tech::RopeJump);
        return;
    }
    if (cmd.crouch && !b.crouchHeldBefore) {  // let go
        b.velocity = ride * 0.5f;
        leaveRope(b, t);
        b.crouchHeldBefore = cmd.crouch;
        return;
    }
    b.crouchHeldBefore = cmd.crouch;

    b.ropeT += b.ropeDirection * speed * dt / r.length();
    const bool atEnd = b.ropeT >= 1 || b.ropeT <= 0;
    b.ropeT = std::clamp(b.ropeT, 0.0f, 1.0f);
    b.position = ropeFeet(r, b.ropeT, b.ropeSide, t);
    b.velocity = ride;
    b.grounded = false;
    if (!atEnd) return;

    leaveRope(b, t);
    b.jumpedSinceGround = false;
    if (b.ropeDirection > 0 && r.hasExit) {
        // Step off at the top, the way a mantle finishes a climb.
        b.mantling = true;
        b.crouched = false;
        b.mantleTopY = std::max(r.exit.y, b.position.y);
        const Vec3 off = horizontal(r.exit - b.position);
        b.mantleDirection = normalize(off);
        b.mantleForwardLeft = length(off);
        b.mantleEntrySpeed = 0;
        b.velocity = {};
    } else {
        b.velocity = ride * 0.8f;
    }
}

// One step of movement, before the eye is smoothed.
void move(Body& b, const Command& cmd, const std::vector<Box>& solids,
          const std::vector<Ramp>& ramps, const std::vector<Rope>& ropes, const MoveTuning& t, float dt) {
    // Jump is a press, not a hold, so holding space doesn't bunny-hop for you. A press is
    // remembered for a moment (the buffer), so pressing slightly before landing still counts.
    const bool jumpPressed = cmd.jump && !b.jumpHeldBefore;
    const bool crouchPressed = cmd.crouch && !b.crouchPressHeld;
    b.crouchPressHeld = cmd.crouch;
    b.sinceCrouchPress = crouchPressed ? 0 : b.sinceCrouchPress + dt;
    // Crouch pressed just after a mantle jump: still a superglide.
    if (crouchPressed && b.sinceMantleJump <= t.superglideWindow && b.lastTech == Tech::MantleJump) superglide(b, t);
    b.sinceMantleJump += dt;
    if (jumpPressed) b.jumpQueued = t.jumpBuffer;
    else b.jumpQueued = std::max(0.0f, b.jumpQueued - dt);
    b.jumpHeldBefore = cmd.jump;
    const bool usePressed = cmd.use && !b.useHeldBefore;
    b.useHeldBefore = cmd.use;
    b.ropeCooldown = std::max(0.0f, b.ropeCooldown - dt);
    b.sinceWallHit += dt;
    b.tapStrafeLeft = std::max(0.0f, b.tapStrafeLeft - dt);
    const int keys = moveKeys(cmd);
    const bool freshForward = (keys & 1) && !(b.moveKeysBefore & 1);
    b.moveKeysBefore = keys;
    if (b.grounded) {
        b.sinceGrounded = 0;
        b.jumpedSinceGround = false;
        b.bouncedSinceGround = false;
    } else {
        b.sinceGrounded += dt;
    }

    if (b.rope < 0 && tryGrabRope(b, cmd, usePressed, ropes, solids, t)) return;
    if (b.rope >= 0) {
        rideRope(b, cmd, jumpPressed, ropes, t, dt);
        b.groundedBefore = b.grounded = false;
        return;
    }

    if (b.mantling) {
        if (!(jumpPressed && jumpOutOfMantle(b, cmd, t))) {
            updateMantle(b, solids, t, dt);
            b.groundedBefore = b.grounded = false;
            return;
        }
    }

    updateStance(b, cmd, solids);
    updateSlide(b, cmd, t, dt);
    const bool wasGrounded = b.grounded;
    b.groundedBefore = b.grounded;

    // Coyote time: a few steps of grace after running off a ledge.
    const bool canJump = (b.grounded || b.sinceGrounded <= t.coyoteTime) && !b.jumpedSinceGround;
    const bool wantJump = jumpPressed || b.jumpQueued > 0;
    if (wantJump && canJump) {
        const bool hop = b.sliding && b.slideTime < 0.35f && speedNow(b) > t.sprintSpeed + 0.5f;
        b.velocity.y = t.jumpSpeed;
        b.grounded = false;  // counts as airborne straight away, so slide speed is kept
        b.sliding = false;
        b.jumpQueued = 0;
        b.jumpedSinceGround = true;
        b.rampUnder = -1;
        if (hop) markTech(b, Tech::SlideHop);
    } else if (wantJump && !b.grounded && b.sinceWallHit <= t.wallBounceWindow &&
               b.wallImpact >= t.wallBounceMinImpact && canBounceOff(b, b.wallNormal)) {
        wallBounce(b, b.wallNormal, b.wallImpact, cmd, t);
    }

    // A fresh press of forward in the air, at speed, while looking well away from where
    // you're flying, starts a tap strafe. (Only forward: A and D are for air strafing.)
    if (!b.grounded && freshForward && length(horizontal(b.velocity)) >= t.tapStrafeMinSpeed) {
        const Vec3 wish = normalize(forwardFrom(cmd.yaw, 0) * cmd.forward + rightFrom(cmd.yaw) * cmd.strafe);
        if (dot(wish, normalize(horizontal(b.velocity))) < std::cos(radians(20))) {
            if (b.tapStrafeLeft <= 0) markTech(b, Tech::TapStrafe);
            b.tapStrafeLeft = t.tapStrafeWindow;
            setHorizontalSpeed(b, length(horizontal(b.velocity)) * (1 - t.tapStrafeCost));
        }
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
    slipOffRamps(b, solids, ramps, t, dt);
    if (b.grounded) b.jumpedSinceGround = false;

    tryStartMantle(b, cmd, solids, t);
}

}  // namespace

Vec3 ropeHandhold(const Rope& rope, Vec3 eye) { return rope.at(rope.nearest(eye + Vec3{0, kHandAboveEye, 0})); }
Vec3 ropeHandhold(const Rope& rope, const Body& body) { return ropeHandhold(rope, body.eye()); }

void updateMovement(Body& b, const Command& cmd, const std::vector<Box>& solids,
                    const std::vector<Ramp>& ramps, const std::vector<Rope>& ropes,
                    const MoveTuning& t, float dt) {
    const Body before = b;
    move(b, cmd, solids, ramps, ropes, t, dt);

    // Whatever moved the eye at once is handed to eyeLag, so the eye itself stays put and
    // then catches up.
    b.eyeLag.y += before.height() - b.height();
    if (b.rope >= 0 && before.rope < 0) b.eyeLag += before.position - b.position;
    const float rise = b.position.y - before.position.y;
    if (b.grounded && before.grounded && b.rampUnder < 0 && before.rampUnder < 0 && rise > 0.05f) b.eyeLag.y -= rise;
    b.eyeLag = b.eyeLag * std::exp(-t.eyeLagRate * dt);
}

}  // namespace sim
