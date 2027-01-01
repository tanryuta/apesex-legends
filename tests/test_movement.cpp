// Movement: running, jumping, sliding, climbing, ropes and ramps.
#include "helpers.hpp"

TEST_CASE("movement: walking and sprinting reach their top speeds") {
    const MoveTuning t;
    Body b;
    run(b, walk(), makeDuelField(), 1);
    CHECK(speedOf(b) == Approx(t.walkSpeed).epsilon(0.01));
    run(b, walk(true), makeDuelField(), 1);
    CHECK(speedOf(b) == Approx(t.sprintSpeed).epsilon(0.01));
}

TEST_CASE("movement: diagonal movement is not faster") {
    Body b;
    Command c = walk();
    c.strafe = 1;
    run(b, c, makeDuelField(), 1);
    CHECK(speedOf(b) == Approx(MoveTuning{}.walkSpeed).epsilon(0.01));
}

TEST_CASE("movement: walls stop you, and you slide along them") {
    auto solids = makeDuelField();
    solids.push_back(boxAt({0, 0, -5}, 100, 4, 1));  // near face at z = -4.5
    Body b;
    Command c = walk(true);
    c.strafe = 1;
    run(b, c, solids, 3);
    CHECK(b.position.z == Approx(-4.5f + Body::kHalfWidth).epsilon(0.01));
    CHECK(b.position.x > 5);
    CHECK(b.position.y < 0.05f);  // not pushed up on top of the wall
}

TEST_CASE("movement: a slide is faster than a sprint, then runs out") {
    Body b;
    run(b, walk(true), makeDuelField(), 1);
    run(b, walk(true, true), makeDuelField(), 0.1f);
    CHECK(b.sliding);
    CHECK(speedOf(b) > MoveTuning{}.sprintSpeed + 1);
    run(b, walk(true, true), makeDuelField(), 4);
    CHECK_FALSE(b.sliding);
}

TEST_CASE("movement: the eye never jumps when you slide or stand up, and settles quickly") {
    Body b;
    run(b, walk(true), makeDuelField(), 1);
    const auto largestDrop = [&](bool crouch) {
        float worst = 0, last = b.eye().y;
        for (int i = 0; i < 15; ++i) {
            updateMovement(b, walk(true, crouch), makeDuelField(), MoveTuning{}, kStep);
            worst = std::max(worst, std::fabs(b.eye().y - last));
            last = b.eye().y;
        }
        return worst;
    };
    CHECK(largestDrop(true) < 0.2f);  // it was 0.65 m in one step
    CHECK(b.eye().y == Approx(Body::kCrouchHeight - 0.15f).epsilon(0.02));
    CHECK(largestDrop(false) < 0.2f);
}

TEST_CASE("movement: jumping out of a slide keeps its speed") {
    Body b;
    run(b, walk(true), makeDuelField(), 1);
    run(b, walk(true, true), makeDuelField(), 0.1f);
    const float before = speedOf(b);
    Command c = walk(true, true);
    c.jump = true;
    run(b, c, makeDuelField(), 0.2f);
    CHECK_FALSE(b.grounded);
    CHECK(speedOf(b) == Approx(before).epsilon(0.05));
}

TEST_CASE("movement: you cannot stand up under a low ceiling") {
    auto solids = makeDuelField();
    solids.push_back({{-5, 1.4f, -5}, {5, 2, 5}});
    Body b;
    b.crouched = true;
    run(b, Command{}, solids, 0.5f);
    CHECK(b.crouched);
}

TEST_CASE("movement: holding jump jumps once, it does not bunny-hop for you") {
    Body b = standingAt({});
    int takeoffs = 0;
    bool wasGrounded = true;
    Command c;
    c.jump = true;
    drive(b, makeDuelField(), {}, 3, [&](const Body& body) {
        if (wasGrounded && !body.grounded && body.velocity.y > 0) ++takeoffs;
        wasGrounded = body.grounded;
        return c;
    });
    CHECK(takeoffs <= 1);
}

TEST_CASE("movement: a jump pressed just before landing still happens (jump buffer)") {
    auto landAndCheck = [](float pressHeight) {
        Body b;
        b.position = {0, 2.0f, 0};
        bool pressed = false, jumpedAfterLanding = false, landed = false;
        drive(b, makeDuelField(), {}, 1.5f, [&](const Body& body) {
            Command c;
            if (!pressed && body.position.y < pressHeight) pressed = true;
            c.jump = pressed && !landed && body.position.y < pressHeight;
            if (body.grounded) landed = true;
            if (landed && body.velocity.y > 0) jumpedAfterLanding = true;
            c.jump = c.jump && !landed;  // let go once on the ground
            return c;
        });
        return jumpedAfterLanding;
    };
    // Falling at about 5 m/s, 0.3 m is roughly 0.06 s before landing: inside the buffer.
    CHECK(landAndCheck(0.3f));
    // 1.9 m up is roughly 0.5 s before landing: too early, so it is ignored.
    CHECK_FALSE(landAndCheck(1.9f));
}

TEST_CASE("movement: you can still jump just after running off a ledge (coyote time)") {
    auto jumpAfterLeaving = [](float delay) {
        auto solids = makeDuelField();
        solids.push_back(boxAt({0, 0, 0}, 20, 2, 20));  // a platform 2 m high, edge at z = -10
        Body b;
        b.position = {0, 2.01f, -8};
        float offFor = 0;
        drive(b, solids, {}, 1.0f, [&](const Body& body) {
            Command c = walk(true);
            if (!body.grounded) offFor += kStep;
            c.jump = !body.grounded && offFor >= delay && offFor < delay + 2 * kStep;
            return c;
        });
        return b.position.y;  // a successful jump keeps you higher for longer
    };
    CHECK(jumpAfterLeaving(0.05f) > jumpAfterLeaving(0.25f) + 0.3f);
}

TEST_CASE("movement: pressing forward in the air cannot speed you up (Source air control)") {
    Body b;
    b.position = {0, 50, 0};
    b.velocity = {0, 0, -9};  // flying forward faster than a sprint
    b.moveKeysBefore = 1;     // forward already held, so this is not a tap strafe
    run(b, walk(), makeDuelField(), 0.5f);
    CHECK(speedOf(b) == Approx(9.0f).epsilon(0.001));

    Body still;
    still.position = {0, 50, 0};
    run(still, walk(), makeDuelField(), 2);
    CHECK(speedOf(still) <= MoveTuning{}.airWishSpeed + 1e-3f);
}

TEST_CASE("movement: strafing in the air without turning bends your path, barely adds speed") {
    Body b;
    b.position = {0, 50, 0};
    b.velocity = {0, 0, -9};
    b.moveKeysBefore = 4;  // strafe already held
    Command c;
    c.strafe = 1;
    run(b, c, makeDuelField(), 0.6f);
    CHECK(b.velocity.x > 0.5f);  // it did turn to the right
    CHECK(speedOf(b) < 9.2f);
}

namespace {
// Holds strafe right and turns the mouse right to keep the strafe key just ahead of
// 90 degrees from the velocity: what a good air strafer does with their hand.
float airStrafe(Body& b, float seconds, float wishAngle) {
    b.moveKeysBefore = 4;  // strafe already held: no tap strafe
    drive(b, makeDuelField(), {}, seconds, [&](const Body& body) {
        Command c;
        c.strafe = 1;
        c.yaw = yawOf(body.velocity) + wishAngle - kPi / 2;  // the strafe key points at yaw + 90
        return c;
    });
    return speedOf(b);
}
}  // namespace

TEST_CASE("movement: air strafing with the mouse builds speed, with diminishing returns") {
    Body b;
    b.position = {0, 1000, 0};  // high enough not to land
    b.velocity = {0, 0, -8};
    const float afterOneJump = airStrafe(b, 0.75f, radians(87));
    CHECK(afterOneJump > 9.5f);  // a jump's worth of air time gains real speed
    const float later = airStrafe(b, 6, radians(88));
    CHECK(later > MoveTuning{}.airSoftCap);
    CHECK(later <= MoveTuning{}.absoluteMaxSpeed);

    // Turning the wrong way (the key behind the velocity) gains nothing.
    Body wrong;
    wrong.position = {0, 200, 0};
    wrong.velocity = {0, 0, -8};
    CHECK(airStrafe(wrong, 0.75f, radians(120)) < 8.01f);
}

TEST_CASE("movement: a fresh key tap in the air swings your momentum where you look (tap strafe)") {
    auto turnRight = [](bool tap) {
        Body b;
        b.position = {0, 50, 0};
        b.velocity = {0, 0, -9};  // heading -Z, yaw 0
        b.moveKeysBefore = tap ? 0 : 1;  // without a tap, forward was already held
        Command c = walk();
        c.yaw = kPi / 2;  // already looking right (+X)
        run(b, c, makeDuelField(), 0.2f);
        return b;
    };
    const Body tapped = turnRight(true);
    CHECK(tapped.velocity.x > 8.0f);  // now heading mostly right
    CHECK(speedOf(tapped) == Approx(9.0f * (1 - MoveTuning{}.tapStrafeCost)).epsilon(0.01));
    CHECK(tapped.lastTech == Tech::TapStrafe);

    const Body held = turnRight(false);
    CHECK(held.velocity.x < 1.5f);  // plain air control barely turns you
}

namespace {
// Flies at a wall 6 m high (too high to mantle), heading -Z, and jumps `delay` seconds
// after the hit.
Body flyAtWall(float speed, float delay, bool holdForward, int jumps = 1) {
    auto solids = makeDuelField();
    solids.push_back(boxAt({0, 0, -6}, 20, 6, 2));  // near face at z = -5
    Body b;
    b.position = {0, 2, -3};
    b.velocity = {0, 0, -speed};
    float since = -1;
    int done = 0;
    drive(b, solids, {}, 0.6f, [&](const Body& body) {
        Command c;
        c.forward = holdForward ? 1.0f : 0.0f;
        if (since < 0 && body.sinceWallHit < 0.5f) since = 0;
        else if (since >= 0) since += kStep;
        c.jump = since >= delay && done < jumps && !body.jumpHeldBefore;
        if (c.jump) ++done;
        if (since >= delay + 0.1f) since = delay - 0.05f;  // ready to try a second jump
        return c;
    });
    return b;
}
}  // namespace

TEST_CASE("movement: jumping just after hitting a wall bounces you off it (wall bounce)") {
    const Body bounced = flyAtWall(8, 0.05f, false);
    CHECK(bounced.velocity.z > MoveTuning{}.wallBounceOut - 0.5f);  // away from the wall, +Z
    CHECK(bounced.lastTech == Tech::WallBounce);
    CHECK(bounced.position.y > 2.0f);

    CHECK(flyAtWall(8, 0.4f, false).lastTech != Tech::WallBounce);  // too late
    CHECK(flyAtWall(0.5f, 0.05f, false).lastTech != Tech::WallBounce);  // too gentle a hit
    CHECK(flyAtWall(8, 0.05f, true).lastTech == Tech::WallBounce);  // holding W is fine too

    // The same wall twice in a row doesn't bounce: you'd climb any wall otherwise.
    Body twice = flyAtWall(8, 0.05f, false, 3);
    CHECK(twice.techCount == 1);
}

namespace {
// Runs at a 1.5 m ledge (near face at z = -3), jumps to mantle, then presses jump again
// once the climb has gone on for `climbSeconds`, with or without forward held.
Body mantleThenJump(float climbSeconds, bool holdForward) {
    auto solids = makeDuelField();
    solids.push_back(boxAt({0, 0, -8}, 6, 1.5f, 10));
    Body b = standingAt({});
    bool jumped = false, pressed = false;
    float climbing = 0;
    drive(b, solids, {}, 1.2f, [&](const Body& body) {
        Command c = walk(true);
        if (body.mantling) climbing += kStep;
        c.jump = !jumped && body.position.z < -2.2f;
        jumped = jumped || c.jump;
        if (climbing >= climbSeconds && !pressed) {
            pressed = true;
            c.jump = true;
            c.forward = holdForward ? 1.0f : 0.0f;
        } else if (pressed) {
            c.forward = holdForward ? 1.0f : 0.0f;
        }
        return c;
    });
    return b;
}
}  // namespace

TEST_CASE("movement: jumping near the top of a mantle launches you over (mantle jump)") {
    const Body launched = mantleThenJump(0.3f, true);
    CHECK(launched.lastTech == Tech::MantleJump);
    CHECK(launched.position.z < -6);  // carried well past the ledge
    CHECK(launched.position.y >= 1.5f - 0.01f);
}

namespace {
// As mantleThenJump, holding forward, with crouch pressed `crouchAfter` steps after the jump
// (negative: before it). `launch` is the fastest it went over the ground afterwards.
Body mantleThenSuperglide(int crouchAfter, float* launch = nullptr) {
    auto solids = makeDuelField();
    solids.push_back(boxAt({0, 0, -8}, 6, 1.5f, 10));
    Body b = standingAt({});
    bool jumped = false;
    int jumpStep = -1000, step = 0;
    float climbing = 0;
    drive(b, solids, {}, 1.2f, [&](const Body& body) {
        Command c = walk(true);
        if (body.mantling) climbing += kStep;
        c.jump = !jumped && body.position.z < -2.2f;
        jumped = jumped || c.jump;
        if (climbing >= 0.3f - static_cast<float>(std::max(0, -crouchAfter)) * kStep && jumpStep < 0 && climbing > 0)
            jumpStep = step + std::max(0, -crouchAfter);
        if (step == jumpStep) c.jump = true;
        c.crouch = jumpStep >= 0 && step == jumpStep + crouchAfter;
        ++step;
        if (launch && !body.mantling && jumpStep >= 0) *launch = std::max(*launch, speedOf(body));
        return c;
    });
    return b;
}
}  // namespace

TEST_CASE("movement: jump and crouch together at the top of a climb is a superglide") {
    for (const int after : {-1, 0, 1}) {
        float launch = 0;
        const Body glided = mantleThenSuperglide(after, &launch);
        CHECK(glided.lastTech == Tech::Superglide);
        CHECK(launch == Approx(MoveTuning{}.superglideSpeed).epsilon(0.02));
    }
    // Crouch too long after the jump is only a mantle jump, at little more than half the speed.
    float launch = 0;
    CHECK(mantleThenSuperglide(4, &launch).lastTech == Tech::MantleJump);
    CHECK(launch < MoveTuning{}.superglideSpeed * 0.6f);
}

TEST_CASE("movement: ground speeds are Apex Legends', with a gun out and put away") {
    const MoveTuning t;
    constexpr float kInch = 0.0254f;  // Apex measures in units of an inch
    CHECK(t.walkSpeed == Approx(173.5f * kInch).epsilon(0.005));
    CHECK(t.sprintSpeed == Approx(260 * kInch).epsilon(0.005));
    CHECK(t.crouchSpeed == Approx(80 * kInch).epsilon(0.005));
    CHECK(t.jumpSpeed == Approx(285 * kInch).epsilon(0.005));
    CHECK(t.superglideSpeed == Approx(540 * kInch).epsilon(0.005));
    // Holstered is 15% faster: 299 units a second sprinting.
    CHECK(t.sprintSpeed * weaponAt(kBanana).runSpeed == Approx(299 * kInch).epsilon(0.005));

    Body b = standingAt({});
    run(b, walk(true), makeDuelField(), 2);
    CHECK(speedOf(b) == Approx(t.sprintSpeed).epsilon(0.02));
    run(b, walk(false), makeDuelField(), 2);
    CHECK(speedOf(b) == Approx(t.walkSpeed).epsilon(0.02));
}

TEST_CASE("movement: a wall bounce is never slower or faster than Apex's") {
    int bounces = 0;
    for (const float speed : {2.0f, 8.0f, 15.0f}) {
        auto solids = makeDuelField();
        solids.push_back(boxAt({0, 0, -6}, 20, 6, 2));  // near face at z = -5
        Body b;
        b.position = {0, 2, -3};
        b.velocity = {0, 0, -speed};
        bool jumped = false;
        const MoveTuning t;
        for (int i = 0; i < 40; ++i) {
            Command c;
            c.jump = !jumped && b.sinceWallHit < 0.1f;
            jumped = jumped || c.jump;
            const int before = b.techCount;
            updateMovement(b, c, solids, {}, t, kStep);
            if (b.techCount == before || b.lastTech != Tech::WallBounce) continue;
            ++bounces;
            // One step of gravity has already acted on it.
            const float whole = length(b.velocity + Vec3{0, t.gravity * kStep, 0});
            CHECK(whole >= t.wallBounceMinSpeed - 0.05f);
            CHECK(whole <= t.wallBounceMaxSpeed + 0.05f);
            break;
        }
    }
    CHECK(bounces >= 2);
}

TEST_CASE("movement: letting go of forward and jumping early in a mantle wall bounces") {
    const Body bounced = mantleThenJump(0.02f, false);
    CHECK(bounced.lastTech == Tech::WallBounce);
    CHECK(bounced.position.z > -2);  // pushed back off the ledge
}

TEST_CASE("movement: a climbing rope carries you up and steps you off at the top") {
    auto solids = makeDuelField();
    solids.push_back(boxAt({0, 0, -8}, 10, 7, 10));  // a 7 m block, near face at z = -3
    Rope rope{{0, 0.3f, -2.4f}, {0, 8.1f, -2.4f}, true, {0, 7, -4}};
    Body b = standingAt({0, 0.01f, -1.6f});
    int steps = 0;
    for (; steps < 60 * 4; ++steps) {
        Command c;
        c.use = steps == 0;
        updateMovement(b, c, solids, {}, {rope}, MoveTuning{}, kStep);
        if (steps == 30) CHECK(b.rope == 0);
    }
    CHECK(b.rope == -1);
    CHECK(b.grounded);
    CHECK(b.position.y == Approx(7.0f).epsilon(0.01));
    CHECK(b.position.z < -3.3f);
}

TEST_CASE("movement: jumping off a rope pushes you where you look") {
    Rope rope{{0, 0.3f, 0}, {0, 20, 0}, false, {}};
    Body b = standingAt({0, 0.01f, 0.6f});
    Command grab;
    grab.use = true;
    updateMovement(b, grab, makeDuelField(), {}, {rope}, MoveTuning{}, kStep);
    REQUIRE(b.rope == 0);
    for (int i = 0; i < 30; ++i) updateMovement(b, Command{}, makeDuelField(), {}, {rope}, MoveTuning{}, kStep);
    Command jump;
    jump.jump = true;
    jump.yaw = kPi / 2;  // look +X
    updateMovement(b, jump, makeDuelField(), {}, {rope}, MoveTuning{}, kStep);
    CHECK(b.rope == -1);
    CHECK(b.velocity.x > 5);
    CHECK(b.velocity.y > 4);
    CHECK(b.lastTech == Tech::RopeJump);
}

TEST_CASE("movement: a zipline carries you towards the end you face") {
    Rope zip{{-10, 4, 0}, {10, 3, 0}, false, {}};
    auto rideFacing = [&](float yaw) {
        Body b;
        b.position = {0, 3.5f - MoveTuning{}.ropeHang, 0};
        Command c;
        c.use = true;
        c.yaw = yaw;
        for (int i = 0; i < 30; ++i) {
            updateMovement(b, c, makeDuelField(), {}, {zip}, MoveTuning{}, kStep);
            c.use = false;
        }
        return b;
    };
    CHECK(rideFacing(kPi / 2).position.x > 4);   // facing +X
    CHECK(rideFacing(-kPi / 2).position.x < -4);  // facing -X
}

namespace {

// How far your eyes are from a vertical rope's line, across.
float eyeFromRope(const Body& b, const Rope& r) { return length(horizontal(b.eye() - r.a)); }

bool inSolids(const Body& b, const std::vector<Box>& solids) {
    for (const Box& s : solids)
        if (overlaps(b.bounds(), s)) return true;
    return false;
}

}  // namespace

TEST_CASE("movement: on a climbing rope you hang beside it, so the camera is never inside it") {
    Rope rope{{0, 0.3f, 0}, {0, 20, 0}, false, {}};
    Body b = standingAt({0, 0.01f, 0.6f});  // reaching it from +Z
    Command c;
    c.use = true;
    updateMovement(b, c, makeDuelField(), {}, {rope}, MoveTuning{}, kStep);
    REQUIRE(b.rope == 0);
    CHECK(b.ropeSide.z == Approx(1.0f));  // the side you came from
    // Turn all the way round and look up and down while climbing: the eyes stay clear of the
    // rope (and its knots, 6 cm across) the whole way, so every direction can be seen.
    c.use = false;
    for (int i = 0; i < 120; ++i) {
        c.yaw = static_cast<float>(i) * 0.1f;
        c.pitch = std::sin(static_cast<float>(i) * 0.2f) * 1.4f;
        updateMovement(b, c, makeDuelField(), {}, {rope}, MoveTuning{}, kStep);
        REQUIRE(b.rope == 0);
        CHECK(eyeFromRope(b, rope) > 0.3f);
    }
    CHECK(b.position.y > 5);  // and it still climbs
}

TEST_CASE("movement: a wall on your side of a rope moves you round it, not into the wall") {
    auto solids = makeDuelField();
    solids.push_back(Box{{-5, 0, -4}, {5, 10, -0.5f}});  // wall face 0.5 m behind the rope
    Rope rope{{0, 0.3f, 0}, {0, 8, 0}, false, {}};
    Body b = standingAt({0, 0.01f, 0});  // right under it, so you hang where you face away from
    Command c;
    c.use = true;
    c.yaw = kPi;  // facing +Z, which would put you against the wall
    updateMovement(b, c, solids, {}, {rope}, MoveTuning{}, kStep);
    REQUIRE(b.rope == 0);
    CHECK(std::fabs(b.ropeSide.x) == Approx(1.0f));
    c.use = false;
    for (int i = 0; i < 60; ++i) {
        updateMovement(b, c, solids, {}, {rope}, MoveTuning{}, kStep);
        CHECK_FALSE(inSolids(b, solids));
        CHECK(eyeFromRope(b, rope) > 0.3f);
    }
}

TEST_CASE("movement: the Packhouse ropes keep your view clear and still reach the roof") {
    static const ArenaMap map = makeBananaworks();
    const Rope& rope = map.ropes[0];  // the north wall's rope
    REQUIRE(rope.climbing());
    // From the yard straight out from the wall, and from either side along it.
    for (const Vec3 from : {Vec3{0, 0, 0.7f}, Vec3{0.7f, 0, 0.1f}, Vec3{-0.7f, 0, 0.1f}}) {
        CAPTURE(from.x);
        Body b = standingAt(Vec3{rope.a.x, 0.01f, rope.a.z} + from);
        int rode = 0;
        for (int step = 0; step < 60 * 4; ++step) {
            Command c;
            c.use = step == 0;
            c.yaw = static_cast<float>(step) * 0.05f;  // looking round as you go
            updateMovement(b, c, map.solids, map.ramps, map.ropes, MoveTuning{}, kStep);
            if (b.rope < 0) continue;
            ++rode;
            CHECK(eyeFromRope(b, rope) > 0.3f);
            CHECK_FALSE(inSolids(b, map.solids));
        }
        CHECK(rode > 60);
        CHECK(b.rope == -1);
        CHECK(b.position.y == Approx(7.3f).epsilon(0.01));  // on the roof
        CHECK(b.position.z < 7);
    }
}

TEST_CASE("movement: on the Packhouse vine your off-hand can always reach it, just above your eyes") {
    static const ArenaMap map = makeBananaworks();
    const Rope& rope = map.ropes[0];
    for (const Vec3 from : {Vec3{0, 0, 0.7f}, Vec3{0.7f, 0, 0.1f}, Vec3{-0.7f, 0, 0.1f}}) {
        CAPTURE(from.x);
        Body b = standingAt(Vec3{rope.a.x, 0.01f, rope.a.z} + from);
        int held = 0;
        for (int step = 0; step < 60 * 2; ++step) {
            Command c;
            c.use = step == 0;
            c.yaw = static_cast<float>(step) * 0.07f;  // turning all the way round
            updateMovement(b, c, map.solids, map.ramps, map.ropes, MoveTuning{}, kStep);
            // Once you hang beside it and the view has glided over, and below the top, where
            // the hand stays on the anchor as you step off.
            if (b.rope < 0 || step < 2 || length(b.eyeLag) > 0.05f || b.eye().y + kHandAboveEye > rope.b.y) continue;
            ++held;
            const Vec3 hand = ropeHandhold(rope, b);
            // On the vine, a little above the eyes, and close enough for either shoulder.
            CHECK(length(hand - rope.at(rope.nearest(hand))) < 1e-3f);
            CHECK(hand.y == Approx(b.eye().y + kHandAboveEye).epsilon(0.01));
            for (const float side : {-1.0f, 1.0f}) {
                const Vec3 shoulder = b.position + Vec3{0, 1.33f, 0} + rightFrom(c.yaw) * (0.25f * side);
                CHECK(length(hand - shoulder) < 0.8f);
            }
        }
        CHECK(held > 30);
    }
}

TEST_CASE("movement: landing fast keeps the speed for a moment instead of stopping dead") {
    Body b = standingAt({});
    b.velocity = {0, 0, -11};
    run(b, walk(true), makeDuelField(), kStep);
    CHECK(speedOf(b) > 10.5f);
    run(b, walk(true), makeDuelField(), 1.5f);
    CHECK(speedOf(b) == Approx(MoveTuning{}.sprintSpeed).epsilon(0.02));
}

TEST_CASE("movement: slide-hopping holds more speed than sprinting") {
    Body b = standingAt({});
    run(b, walk(true), makeDuelField(), 1);
    float distanceStart = b.position.z;
    bool jumpHeld = false;
    drive(b, makeDuelField(), {}, 3, [&](const Body& body) {
        Command c = walk(true, true);
        // Press jump on the first step back on the ground, release it in the air.
        c.jump = body.grounded && !jumpHeld;
        jumpHeld = c.jump;
        return c;
    });
    const float average = (distanceStart - b.position.z) / 3;
    CHECK(average > MoveTuning{}.sprintSpeed + 0.7f);
    CHECK(speedOf(b) <= MoveTuning{}.absoluteMaxSpeed);
}

TEST_CASE("movement: jumping at a ledge you can reach climbs onto it (mantle)") {
    auto tryClimb = [](float height, bool lowCeiling) {
        auto solids = makeDuelField();
        solids.push_back(boxAt({0, 0, -8}, 6, height, 10));  // near face at z = -3
        if (lowCeiling) solids.push_back(boxAt({0, height + 1.0f, -6}, 6, 1, 6));
        Body b = standingAt({});
        bool jumped = false;
        drive(b, solids, {}, 1.5f, [&](const Body& body) {
            Command c = walk(true);
            c.jump = !jumped && body.position.z < -2.2f;
            jumped = jumped || c.jump;
            return c;
        });
        return b;
    };
    const Body climbed = tryClimb(1.5f, false);
    CHECK(climbed.position.y == Approx(1.5f).epsilon(0.01));
    CHECK_FALSE(climbed.mantling);
    CHECK(tryClimb(3.5f, false).position.y < 0.1f);  // too high to reach
    CHECK(tryClimb(1.5f, true).position.y < 0.1f);   // no room to stand on top
}

TEST_CASE("movement: walking up a ramp gets you to the top, and onto the platform") {
    const auto solids = [] { auto s = makeDuelField(); s.push_back(boxAt({0, 0, 0}, 10, 1.9f, 6)); return s; }();
    const auto ramps = makeArenaRamps();  // the north ramp climbs towards z = -3
    Body b = standingAt({0, 0.01f, -12});
    Command c;
    c.yaw = kPi;  // face +Z, up the north ramp
    c.forward = 1;
    drive(b, solids, ramps, 2.6f, [&](const Body&) { return c; });
    CHECK(b.position.z > -2);                       // made it past the top of the ramp
    CHECK(b.position.y == Approx(1.9f).epsilon(0.01));  // and is standing on the platform
}

TEST_CASE("movement: sliding downhill speeds you up, uphill slows you down") {
    const auto ramps = makeArenaRamps();
    auto slideFrom = [&](Vec3 start, float yaw) {
        Body b;
        b.position = start;
        b.velocity = forwardFrom(yaw, 0) * 8;
        b.grounded = true;
        Command c;
        c.yaw = yaw;
        c.crouch = true;
        float slid = 0;
        drive(b, makeDuelField(), ramps, 0.4f, [&](const Body& body) {
            if (body.sliding) slid += kStep;
            return c;
        });
        return std::pair{speedOf(b), slid};
    };
    // North ramp: 1.9 m high at z = -3, 0 at z = -8. Facing -Z goes downhill.
    const auto [down, slidDown] = slideFrom({0, 1.89f, -3.2f}, 0);
    const auto [flat, slidFlat] = slideFrom({20, 0.0f, 0}, 0);
    const auto [up, slidUp] = slideFrom({0, 0.0f, -7.9f}, kPi);
    CHECK(slidDown > 0.2f);
    CHECK(down > flat + 1);
    CHECK(up < flat - 1);
}

TEST_CASE("movement: the tall side of a ramp is a wall") {
    const auto ramps = makeArenaRamps();
    Body b = standingAt({-5, 0.01f, -4});  // beside the north ramp, where it is 1.5 m tall
    Command c;
    c.yaw = kPi / 2;  // face +X, into the ramp's side
    c.forward = 1;
    drive(b, makeDuelField(), ramps, 1, [&](const Body&) { return c; });
    CHECK(b.position.x < -2 + 0.01f);
    CHECK(b.position.y < 0.1f);
}

TEST_CASE("movement: stepping off the side of a ramp doesn't wedge you against it") {
    const auto ramps = makeArenaRamps();
    Command c;
    c.yaw = -kPi / 2;  // face -X, off the side
    c.forward = 1;
    Body b = standingAt({-3.6f, 1.6f, -4});
    drive(b, makeDuelField(), ramps, 1, [&](const Body&) { return c; });
    CHECK(b.position.y < 0.1f);
    CHECK(b.position.x < -6);  // walked straight on, at walking speed

    // And letting go just past the edge, you slip down beside it, free to move.
    b = standingAt({ramps[0].min.x - 0.1f, 1.6f, -4});
    drive(b, makeDuelField(), ramps, 1, [&](const Body&) { return Command{}; });
    CHECK(b.position.y < 0.1f);
    CHECK(b.bounds().max.x <= ramps[0].min.x + 0.01f);
}
