#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "../src/sim/arena.hpp"
#include "../src/sim/bot.hpp"

#include <utility>

using namespace sim;
using doctest::Approx;

namespace {

Command walk(bool sprint = false, bool crouch = false) {
    Command c;
    c.forward = 1;  // yaw 0, so this is -Z
    c.sprint = sprint;
    c.crouch = crouch;
    return c;
}

void run(Body& b, const Command& c, const std::vector<Box>& solids, float seconds) {
    const MoveTuning tuning;
    for (int i = 0; i < static_cast<int>(seconds / kStep + 0.5f); ++i) updateMovement(b, c, solids, tuning, kStep);
}

float speedOf(const Body& b) { return length(horizontal(b.velocity)); }

}  // namespace

TEST_CASE("geometry: a segment hits the near side of a box") {
    const Box box{{-1, -1, -1}, {1, 1, 1}};
    const auto t = segmentHit({-3, 0, 0}, {3, 0, 0}, box);
    REQUIRE(t);
    CHECK(*t == Approx(2.0f / 6.0f));
    CHECK_FALSE(segmentHit({-3, 2, 0}, {3, 2, 0}, box));
    CHECK_FALSE(segmentHit({-3, 0, 0}, {-2, 0, 0}, box));  // stops short
}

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

TEST_CASE("weapon: real fire rate matches the listed one") {
    for (WeaponDef def : weapons()) {
        def.magazine = 10000;
        WeaponState s;
        s.ammo = def.magazine;
        int shots = 0;
        // Semi-automatics need a fresh pull each shot: click every other step, far faster
        // than anyone can, and the gun's own limit still holds.
        for (int i = 0; i < 600; ++i) shots += updateWeapon(s, def, {!def.semiAuto || i % 2 == 0, false}, kStep);
        CHECK(shots == Approx(def.roundsPerMinute / 6).epsilon(0.04));  // 10 seconds
        CHECK(shots <= def.roundsPerMinute / 6 + 1);
    }
}

TEST_CASE("weapon: a semi-automatic fires once per pull, and a quick early pull still counts") {
    const WeaponDef& def = weapons()[kPeashooter];
    REQUIRE(def.semiAuto);
    WeaponState s;
    s.ammo = def.magazine;
    int shots = 0;
    for (int i = 0; i < 60; ++i) shots += updateWeapon(s, def, {true, false}, kStep);  // held a second
    CHECK(shots == 1);
    shots = updateWeapon(s, def, {false, false}, kStep);
    shots += updateWeapon(s, def, {true, false}, kStep);  // pulled again: fires at once
    CHECK(shots == 1);
    // Pulled again before the gun is ready: it fires when it is, without a second pull.
    updateWeapon(s, def, {false, false}, kStep);
    shots = 0;
    for (int i = 0; i < 12; ++i) shots += updateWeapon(s, def, {i == 0, false}, kStep);
    CHECK(shots == 1);
}

TEST_CASE("weapon: the Hand Cannon is exact standing still and wild on the move") {
    auto missBy = [](bool moving) {
        World w(makeDuelField(), 3);
        w.addFighter(0, {0, 0.01f, 0}, 0, kHandCannon);
        w.addFighter(1, {500, 0.01f, 0}, 0);
        std::vector<Command> commands(2);
        commands[0].ads = true;
        commands[0].strafe = moving ? 1.0f : 0.0f;
        for (int i = 0; i < 60; ++i) w.step(commands);
        float worst = 0;
        for (int shot = 0; shot < 6; ++shot) {
            commands[0].fire = true;
            w.step(commands);
            for (const Projectile& p : w.projectiles)
                if (p.age == kStep) worst = std::max(worst, std::fabs(pitchOf(p.velocity + Vec3{0, p.weapon->projectileGravity * kStep, 0})));
            commands[0].fire = false;
            for (int i = 0; i < 60; ++i) w.step(commands);  // let the recoil settle
        }
        return worst * 180 / kPi;
    };
    CHECK(missBy(false) < 0.05f);
    CHECK(missBy(true) > 0.3f);
}

TEST_CASE("weapon: an empty magazine reloads by itself") {
    const WeaponDef& def = weapons()[0];
    WeaponState s;
    s.ammo = 1;
    CHECK(updateWeapon(s, def, {true, false}, kStep) == 1);
    CHECK(updateWeapon(s, def, {true, false}, kStep) == 0);
    CHECK(s.reloadTimer > 0);
    for (float t = 0; t < def.reloadSeconds + 0.1f; t += kStep) updateWeapon(s, def, {}, kStep);
    CHECK(s.ammo == def.magazine);
}

TEST_CASE("weapon: theoretical time to kill") {
    WeaponDef def;
    def.damage = 25;
    def.roundsPerMinute = 600;  // 0.1 s apart
    def.magazine = 10;
    def.reloadSeconds = 2;
    CHECK(theoreticalTtk(def, 100, 1.0f) == Approx(0.3f));  // 4 shots, 3 gaps
    CHECK(theoreticalTtk(def, 100, 0.5f) == Approx(0.7f));  // 8 shots
    CHECK(theoreticalTtk(def, 100, 0.25f) == Approx(3.4f)); // 16 shots, one reload
}

TEST_CASE("health: 150 to start, no shield, and overkill is not counted") {
    Health h;
    CHECK(h.health == Approx(150));
    CHECK(applyDamage(h, 100) == Approx(100));
    CHECK(h.health == Approx(50));
    CHECK(applyDamage(h, 500) == Approx(50));
    CHECK_FALSE(h.alive());
}

TEST_CASE("health: comes back slowly after five seconds without a hit") {
    Health h;
    applyDamage(h, 100);  // 50 left
    auto wait = [&](float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kStep + 0.5f); ++i) updateHealthRegen(h, kStep);
    };
    wait(kRegenDelay - 0.2f);
    CHECK(h.health == Approx(50));
    wait(0.2f + 1.0f);
    CHECK(h.health == Approx(50 + kRegenRate).epsilon(0.05));
    applyDamage(h, 5);  // a hit starts the delay again
    const float interrupted = h.health;
    wait(1);
    CHECK(h.health == Approx(interrupted));
    wait(30);
    CHECK(h.health == h.maxHealth);

    applyDamage(h, 1000);
    wait(30);
    CHECK_FALSE(h.alive());  // the dead stay dead
}

TEST_CASE("world: fast projectiles do not pass through people or walls") {
    auto shoot = [](bool wall) {
        auto solids = makeDuelField();
        if (wall) solids.push_back(boxAt({0, 0, -10}, 10, 4, 0.05f));
        World w(solids);
        w.addFighter(0, {0, 0.01f, 0}, 0);
        w.addFighter(1, {0, 0.01f, -20}, kPi);
        std::vector<Command> commands(2);
        commands[0].fire = commands[0].ads = true;
        commands[0].pitch = -0.02f;
        for (int i = 0; i < 30; ++i) w.step(commands);
        return w.fighters[0].stats.shotsHit;
    };
    CHECK(shoot(false) > 0);
    CHECK(shoot(true) == 0);
}

TEST_CASE("world: the same seed always gives the same fight") {
    auto fight = [](std::uint64_t seed) {
        World w(makeArena(), seed);
        w.addFighter(0, arenaSpawns()[0], 0, 0);
        w.addFighter(1, arenaSpawns()[1], kPi, 1);
        Bot a({}, seed + 1), b({}, seed + 2);
        for (int i = 0; i < 60 * 20; ++i) w.step({a.think(w, 0), b.think(w, 1)});
        return w.fighters[0].body.position.x + w.fighters[1].body.position.z +
               w.fighters[0].health.total() + static_cast<float>(w.fighters[1].stats.shotsFired);
    };
    CHECK(fight(5) == fight(5));
    CHECK(fight(5) != fight(6));
}

// ---------------------------------------------------------------------------------------
// Movement: jumps, air control, slide-hops, mantling and ramps
// ---------------------------------------------------------------------------------------

namespace {

// Steps one body with a command chosen fresh each step.
template <typename Choose>
void drive(Body& b, const std::vector<Box>& solids, const std::vector<Ramp>& ramps, float seconds,
           Choose choose, const MoveTuning& tuning = {}) {
    for (int i = 0; i < static_cast<int>(seconds / kStep + 0.5f); ++i)
        updateMovement(b, choose(b), solids, ramps, tuning, kStep);
}

Body standingAt(Vec3 p) {
    Body b;
    b.position = p;
    run(b, Command{}, makeDuelField(), 0.1f);  // settle onto the floor
    return b;
}

}  // namespace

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

#include "../src/sim/map.hpp"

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

TEST_CASE("world: you can shoot while riding a rope") {
    std::vector<Box> solids = makeDuelField();
    World w(solids, 3);
    w.ropes = {Rope{{0, 0.3f, -0.6f}, {0, 20, -0.6f}, false, {}}};
    w.addFighter(0, {0, 0.01f, 0}, 0);
    w.addFighter(1, {500, 0.01f, 0}, 0);
    std::vector<Command> commands(2);
    commands[0].use = true;
    w.step(commands);
    REQUIRE(w.fighters[0].body.rope == 0);
    commands[0].use = false;
    commands[0].fire = true;
    commands[0].yaw = kPi / 2;  // turned away from the rope
    for (int i = 0; i < 30; ++i) w.step(commands);
    CHECK(w.fighters[0].body.rope == 0);
    CHECK(w.fighters[0].stats.shotsFired > 3);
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
    CHECK(tryClimb(3.0f, false).position.y < 0.1f);  // too high to reach
    CHECK(tryClimb(1.5f, true).position.y < 0.1f);   // no room to stand on top
}

TEST_CASE("movement: walking up a ramp gets you to the top, and onto the platform") {
    const auto solids = [] { auto s = makeDuelField(); s.push_back(boxAt({0, 0, 0}, 10, 1.9f, 6)); return s; }();
    const auto ramps = makeArenaRamps();  // the north ramp climbs towards z = -3
    Body b = standingAt({0, 0.01f, -12});
    Command c;
    c.yaw = kPi;  // face +Z, up the north ramp
    c.forward = 1;
    drive(b, solids, ramps, 2.2f, [&](const Body&) { return c; });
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

TEST_CASE("geometry: shots and sight lines stop at ramps") {
    const Ramp r = makeArenaRamps()[0];
    CHECK(segmentHit({0, 1.0f, -20}, {0, 1.0f, 0}, r));        // into the slope
    CHECK_FALSE(segmentHit({0, 2.5f, -20}, {0, 2.5f, 0}, r));  // over it
    CHECK(segmentHit({0, 5, -5}, {0, -1, -5}, r));             // straight down onto it
    CHECK_FALSE(lineOfSight({}, {r}, {0, 1.0f, -20}, {0, 1.0f, 0}));
}

// ---------------------------------------------------------------------------------------
// Gunplay: the spray pattern is fixed and repeats exactly
// ---------------------------------------------------------------------------------------

namespace {

struct ShotAngle {
    float yaw, pitch;  // degrees, relative to where the shooter aimed
};

// Fires `bursts` full magazines on an empty field, aiming at the same spot and not
// fighting the recoil, with `pause` seconds between bursts. Returns where each shot went.
std::vector<ShotAngle> spray(int gun, bool ads, std::uint64_t seed, int bursts = 1, float pause = 1) {
    World w(makeDuelField(), seed);
    w.addFighter(0, {0, 0.01f, 0}, 0, gun);
    w.addFighter(1, {500, 0.01f, 0}, 0);  // somewhere far away, out of the line of fire
    const WeaponDef& def = weapons()[static_cast<std::size_t>(gun)];
    std::vector<ShotAngle> shots;
    std::vector<Command> commands(2);
    commands[0].ads = ads;
    for (int i = 0; i < 6; ++i) w.step(commands);  // land and settle
    for (int burst = 0; burst < bursts; ++burst) {
        const int steps = static_cast<int>((def.shotInterval() * def.magazine + 0.2f) / kStep);
        for (int i = 0; i < steps; ++i) {
            commands[0].fire = !def.semiAuto || i % 2 == 0;  // click a semi-automatic as fast as it goes
            w.step(commands);
            for (const Projectile& p : w.projectiles) {
                if (p.age != kStep || p.owner != 0 || p.pellet != 0) continue;  // shots fired this step
                if (p.weapon != &def) continue;  // a dropped Longshot hands over to another gun
                const Vec3 dir = p.velocity + Vec3{0, p.weapon->projectileGravity * kStep, 0};
                shots.push_back({yawOf(dir) * 180 / kPi, pitchOf(dir) * 180 / kPi});
            }
        }
        commands[0].fire = false;
        commands[0].reload = true;
        for (int i = 0; i < static_cast<int>((pause + def.reloadSeconds) / kStep); ++i) w.step(commands);
        commands[0].reload = false;
    }
    return shots;
}

}  // namespace

TEST_CASE("gunplay: every pattern covers a whole magazine and starts on the crosshair") {
    for (const WeaponDef& def : weapons()) {
        if (def.melee) continue;
        CHECK(static_cast<int>(def.recoil.size()) >= def.magazine);
        CHECK(patternPoint(def, 0).pitch == 0);
        CHECK(patternPoint(def, 0).yaw == 0);
        CHECK(def.adsSpread == 0);
    }
}

TEST_CASE("gunplay: aimed shots follow the pattern exactly, whatever the random seed") {
    for (int gun = 0; gun < static_cast<int>(weapons().size()); ++gun) {
        const WeaponDef& def = weapons()[static_cast<std::size_t>(gun)];
        if (def.melee) continue;  // a swing has no magazine to empty
        CAPTURE(def.name);
        const auto a = spray(gun, true, 1), b = spray(gun, true, 987654321);
        REQUIRE(static_cast<int>(a.size()) == def.magazine);
        REQUIRE(a.size() == b.size());
        // A pump gun is slow enough that the view settles between shots, so every aimed blast
        // goes back on the crosshair instead of walking up a pattern.
        const bool settles = def.shotInterval() > def.recoveryDelay + 0.5f;
        for (std::size_t i = 0; i < a.size(); ++i) {
            const RecoilKick expected = settles ? RecoilKick{} : patternPoint(def, static_cast<int>(i));
            CHECK(a[i].yaw == Approx(expected.yaw).epsilon(1e-3).scale(settles ? 30 : 1));
            CHECK(a[i].pitch == Approx(expected.pitch).epsilon(1e-3).scale(settles ? 30 : 1));
            CHECK(a[i].yaw == b[i].yaw);  // bit-for-bit the same with a different seed
            CHECK(a[i].pitch == b[i].pitch);
        }
    }
}

TEST_CASE("gunplay: after you stop, the view recovers and the next spray is the same again") {
    const auto shots = spray(0, true, 3, 2, 1.0f);
    const auto n = static_cast<std::size_t>(weapons()[0].magazine);
    REQUIRE(shots.size() == 2 * n);
    for (std::size_t i = 0; i < n; ++i) {
        CHECK(shots[n + i].yaw == Approx(shots[i].yaw).epsilon(0).scale(1).epsilon(0.01));
        CHECK(shots[n + i].pitch == Approx(shots[i].pitch).epsilon(0).scale(1).epsilon(0.01));
    }
}

TEST_CASE("gunplay: each weapon has its own pattern") {
    const WeaponDef& carbine = weapons()[0];
    const WeaponDef& smg = weapons()[1];
    const RecoilKick a = patternPoint(carbine, 20), b = patternPoint(smg, 20);
    CHECK(std::fabs(a.pitch - b.pitch) + std::fabs(a.yaw - b.yaw) > 0.5f);
}

TEST_CASE("gunplay: hip fire is random, but the first shot is tighter") {
    const WeaponDef& def = weapons()[0];
    const auto shots = spray(0, false, 11);
    REQUIRE(shots.size() > 3);
    const float first = std::hypot(shots[0].yaw, shots[0].pitch);
    CHECK(first <= def.hipSpread * def.firstShotHipScale + 1e-3f);
    // Random on top of the pattern: at least one later shot is off the pattern line.
    bool offPattern = false;
    for (std::size_t i = 1; i < shots.size(); ++i) {
        const RecoilKick p = patternPoint(def, static_cast<int>(i));
        offPattern |= std::hypot(shots[i].yaw - p.yaw, shots[i].pitch - p.pitch) > 0.05f;
    }
    CHECK(offPattern);
}

// ---------------------------------------------------------------------------------------
// Exercises. These are skipped until you write the code they test. To run one:
//     tests --no-skip -tc="Exercise 1*"
// When it passes, delete `* doctest::skip()` so that it runs every time.
// ---------------------------------------------------------------------------------------

TEST_CASE("Exercise 2: damage falls off with distance" * doctest::skip()) {
    WeaponDef def;
    def.falloffStart = 10;
    def.falloffEnd = 30;
    def.falloffMinimum = 0.5f;
    CHECK(falloffMultiplier(def, 0) == Approx(1));
    CHECK(falloffMultiplier(def, 10) == Approx(1));
    CHECK(falloffMultiplier(def, 20) == Approx(0.75f));
    CHECK(falloffMultiplier(def, 30) == Approx(0.5f));
    CHECK(falloffMultiplier(def, 500) == Approx(0.5f));

    def.falloffEnd = def.falloffStart;  // must not divide by zero
    CHECK(falloffMultiplier(def, 5) == Approx(1));
    CHECK(falloffMultiplier(def, 10) >= 0.5f);
    CHECK(falloffMultiplier(def, 11) == Approx(0.5f));
}

TEST_CASE("Exercise 3: bots find cover" * doctest::skip()) {
    const Vec3 threatEye{0, 1.65f, -20};
    auto solids = makeDuelField();
    CHECK_FALSE(findCover(solids, {0, 0, 0}, threatEye, 20));  // nowhere to hide

    solids.push_back(boxAt({8, 0, 0}, 3, 1.0f, 1));  // nearest, but too low
    solids.push_back(boxAt({-6, 0, 4}, 4, 3, 1));    // good
    solids.push_back(boxAt({14, 0, 0}, 4, 3, 1));    // good but further
    const auto spot = findCover(solids, {0, 0, 0}, threatEye, 20);
    REQUIRE(spot);
    CHECK(spot->y == Approx(0));
    CHECK(length(*spot) <= 20);
    CHECK(spot->x < 0);
    CHECK_FALSE(lineOfSight(solids, threatEye, *spot + Vec3{0, 1.65f, 0}));
    CHECK_FALSE(lineOfSight(solids, threatEye, *spot + Vec3{0, 1.0f, 0}));
    const Box body = boxAt(*spot + Vec3{0, 0.01f, 0}, 0.8f, 1.8f, 0.8f);
    for (const Box& s : solids) CHECK_FALSE(overlaps(body, s));

    CHECK_FALSE(findCover(solids, {0, 0, 0}, threatEye, 2));  // all out of reach
}

// ---------------------------------------------------------------------------------------
// Doors
// ---------------------------------------------------------------------------------------

namespace {
// A wall across z = -4 with a doorway from x = -0.8 to 0.8, and its door.
World doorWorld() {
    auto solids = makeDuelField();
    solids.push_back({{-20, 0, -4.2f}, {-0.8f, 3, -3.8f}});
    solids.push_back({{0.8f, 0, -4.2f}, {20, 3, -3.8f}});
    solids.push_back({{-0.8f, 2.4f, -4.2f}, {0.8f, 3, -3.8f}});
    World w(solids, 1);
    Door d;
    d.hinge = {-0.8f, 0, -4};
    d.along = 0;
    d.width = 1.6f;
    d.reset();
    w.doors.push_back(d);
    return w;
}
}  // namespace

TEST_CASE("doors: a shut door blocks you and your shots; use swings it away from you") {
    World w = doorWorld();
    w.addFighter(0, {0, 0.01f, 0}, 0);
    w.addFighter(1, {0, 0.01f, -9}, kPi);
    CHECK_FALSE(w.canSee(w.fighters[0].body.eye(), w.fighters[1].body.eye()));

    Command walkIn = walk();
    for (int i = 0; i < 90; ++i) w.step({walkIn, Command{}});
    CHECK(w.fighters[0].body.position.z > w.doors[0].shutBox().max.z + Body::kHalfWidth - 0.05f);  // stopped

    REQUIRE(w.doorInReach(0) == 0);
    Command use;
    use.use = true;
    w.step({use, Command{}});
    CHECK(w.doors[0].open == -1);  // swung away from us, towards -Z
    CHECK(w.canSee(w.fighters[0].body.eye(), w.fighters[1].body.eye()));
    for (int i = 0; i < 90; ++i) w.step({walkIn, Command{}});
    CHECK(w.fighters[0].body.position.z < -5);  // walked through
}

TEST_CASE("doors: a door won't swing or shut into someone standing in its way") {
    World w = doorWorld();
    w.addFighter(0, {0, 0.01f, -2.5f}, 0);
    w.addFighter(1, {-0.5f, 0.01f, -5.0f}, 0);  // standing where it would swing
    CHECK(w.toggleDoor(0, 0));
    CHECK(w.doors[0].open == 1);  // so it swings towards us instead
    w.fighters[1].body.position = {0, 0.01f, -4.0f};  // now in the doorway
    w.doors[0].cooldown = 0;
    CHECK_FALSE(w.toggleDoor(0, 0));
}

TEST_CASE("doors: enough shots break a door off its hinges") {
    World w = doorWorld();
    w.addFighter(0, {0, 0.01f, 0}, 0);
    w.addFighter(1, {0, 0.01f, -9}, kPi);
    Command fire;
    fire.fire = true;
    fire.ads = true;
    fire.pitch = radians(-4);
    for (int i = 0; i < 60 * 3 && !w.doors[0].broken(); ++i) w.step({fire, Command{}});
    CHECK(w.doors[0].broken());
    CHECK(w.canSee(w.fighters[0].body.eye(), w.fighters[1].body.eye()));
    w.resetDoors();
    CHECK_FALSE(w.doors[0].broken());
}

// ---------------------------------------------------------------------------------------
// The arena map and the bots' map of it
// ---------------------------------------------------------------------------------------

#include "../src/sim/nav.hpp"

namespace {
const ArenaMap& bananaworks() {
    static const ArenaMap map = makeBananaworks();
    return map;
}
const NavGraph& bananaworksNav() {
    static const NavGraph nav = NavGraph::build(bananaworks());
    return nav;
}
bool sameBox(const Box& a, const Box& b) {
    return length(a.min - b.min) < 1e-3f && length(a.max - b.max) < 1e-3f;
}
}  // namespace

TEST_CASE("map: Bananaworks is the same for both teams (half-turn symmetry)") {
    const ArenaMap& m = bananaworks();
    for (const Box& b : m.solids) {
        const Box twin{{-b.max.x, b.min.y, -b.max.z}, {-b.min.x, b.max.y, -b.min.z}};
        bool found = false;
        for (const Box& other : m.solids) found = found || sameBox(other, twin);
        CHECK(found);
    }
    REQUIRE(m.spawns[0].size() == 3);
    REQUIRE(m.spawns[1].size() == 3);
}

TEST_CASE("map: spawns are clear, and doors fit their doorways") {
    const ArenaMap& m = bananaworks();
    for (const auto& team : m.spawns)
        for (const Vec3 p : team) {
            Body b;
            b.position = p;
            for (const Box& s : m.solids) CHECK_FALSE(overlaps(b.bounds(), s));
        }
    for (const Door& d : m.doors) {
        Box shut = d.shutBox();
        shut.min = shut.min + Vec3{0.01f, 0.01f, 0.01f};
        shut.max = shut.max - Vec3{0.01f, 0.01f, 0.01f};
        for (const Box& s : m.solids) CHECK_FALSE(overlaps(shut, s));
    }
}

TEST_CASE("nav: every floor and the roof can be reached from both spawns") {
    const ArenaMap& m = bananaworks();
    const NavGraph& nav = bananaworksNav();
    for (int team = 0; team < 2; ++team) {
        const int start = nav.nearest(m.spawns[static_cast<std::size_t>(team)][0]);
        REQUIRE(start >= 0);
        const auto seen = nav.reachable(start);
        for (const Vec3 goal : {Vec3{3, 3.7f, 3}, Vec3{0, 7.3f, 4}, Vec3{-6, 3.7f, -4.5f},
                                m.spawns[static_cast<std::size_t>(1 - team)][1], Vec3{6.5f, 3.7f, 4.5f}}) {
            const int node = nav.nearest(goal);
            REQUIRE(node >= 0);
            CHECK(std::fabs(nav.nodes[static_cast<std::size_t>(node)].position.y - goal.y) < 0.5f);
            CHECK(seen[static_cast<std::size_t>(node)]);
        }
    }
}

TEST_CASE("nav: paths use the ropes and the climbs when they are quicker") {
    const ArenaMap& m = bananaworks();
    const NavGraph& nav = bananaworksNav();
    const auto route = nav.path(nav.nearest({-2.5f, 0, 9}), nav.nearest({-2.5f, 7.3f, 5}));
    REQUIRE(route.size() >= 2);
    bool roped = false;
    for (std::size_t i = 0; i + 1 < route.size(); ++i)
        if (const NavLink* l = nav.link(route[i], route[i + 1])) roped = roped || l->move == NavMove::Rope;
    CHECK(roped);
    (void)m;
}

// ---------------------------------------------------------------------------------------
// 3v3 Arena
// ---------------------------------------------------------------------------------------

#include "../src/sim/match.hpp"

namespace {
std::shared_ptr<const NavGraph> sharedNav() {
    static const auto nav = std::make_shared<const NavGraph>(bananaworksNav());
    return nav;
}
}  // namespace

TEST_CASE("arena: in the buy phase you can walk about your spawn room but not leave it") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 1, std::vector<bool>(6, false));
    std::vector<Command> run(6, walk(true));
    for (std::size_t i = 0; i < 6; ++i) run[i].yaw = bananaworks().spawnYaw[i < 3 ? 0 : 1];  // at the Packhouse
    for (int i = 0; i < 60 * 3; ++i) m.step(run);
    CHECK(m.phase == Phase::Countdown);
    CHECK(length(m.world.fighters[0].body.position - bananaworks().spawns[0][0]) > 1);  // it moved
    for (int i = 0; i < 6; ++i) {
        const Fighter& f = m.world.fighters[static_cast<std::size_t>(i)];
        CHECK(bananaworks().inSpawnRoom(f.team, f.body.position));
    }
    while (m.phase == Phase::Countdown) m.step(run);
    for (int i = 0; i < 60 * 2; ++i) m.step(run);
    CHECK(m.phase == Phase::Live);
    CHECK_FALSE(bananaworks().inSpawnRoom(0, m.world.fighters[0].body.position));
}

TEST_CASE("arena: buying spends credits, a change of mind is free, and the dead lose their guns") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 1, std::vector<bool>(6, false));
    Fighter& f = m.world.fighters[0];
    CHECK(m.credits[0] == 800);
    CHECK(f.primary == -1);
    CHECK(f.secondary == kPeashooter);
    CHECK_FALSE(m.buy(0, kCarbine));             // too dear in the first round
    CHECK(m.buy(0, kHandCannon));
    CHECK(m.credits[0] == 0);
    CHECK(f.secondary == kHandCannon);
    CHECK(m.buy(0, kSawnOff));                   // swapped: the Hand Cannon is refunded
    CHECK(m.credits[0] == 500);
    CHECK(m.buy(0, kSawnOff));                   // bought again: sold back
    CHECK(m.credits[0] == 800);
    CHECK(f.secondary == kPeashooter);
    CHECK_FALSE(m.buy(0, kBanana));                // not for sale
    CHECK(m.buy(0, kHandCannon));

    // Team 0 loses the round with fighter 0 dead: back to the Peashooter, paid for the loss.
    while (m.phase == Phase::Countdown) m.step({});
    CHECK_FALSE(m.buy(0, kSawnOff));             // the buy phase is over
    for (int i = 0; i < 3; ++i) applyDamage(m.world.fighters[static_cast<std::size_t>(i)].health, 1000);
    m.step({});
    REQUIRE(m.phase == Phase::RoundOver);
    CHECK(m.credits[0] == 0 + m.config.lossCredits);
    CHECK(m.credits[3] == 800 + m.config.winCredits);
    while (m.phase == Phase::RoundOver) m.step({});
    CHECK(f.secondary == kPeashooter);
    CHECK(f.activeGun == kPeashooter);
    // A survivor keeps what it bought.
    CHECK(m.buy(3, kCarbine));
    CHECK(m.world.fighters[3].primary == kCarbine);
}

TEST_CASE("arena: bots buy what they can afford when the buy phase starts") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 2, {});
    // First round, 800 each: a secondary, no primary.
    for (const Fighter& f : m.world.fighters) {
        CHECK(f.primary == -1);
        CHECK(f.secondary != kPeashooter);
    }
    while (m.round == 1 && m.phase != Phase::MatchOver) m.step({});
    REQUIRE(m.round == 2);
    // The winners are rich enough for a primary each.
    const int winners = m.lastWinner;
    REQUIRE(winners >= 0);
    for (const Fighter& f : m.world.fighters)
        if (f.team == winners) CHECK(f.primary >= 0);
}

TEST_CASE("arena: a round ends when a team is out, and the next one starts fresh") {
    MatchConfig config;
    config.countdownSeconds = 0.1f;
    Match m(bananaworks(), sharedNav(), config, 1, std::vector<bool>(6, false));
    while (m.phase == Phase::Countdown) m.step({});
    m.world.doors[0].open = 1;
    for (int i = 3; i < 6; ++i) applyDamage(m.world.fighters[static_cast<std::size_t>(i)].health, 1000);
    m.step({});
    CHECK(m.phase == Phase::RoundOver);
    CHECK(m.lastEnd == RoundEnd::Elimination);
    CHECK(m.score[0] == 1);
    while (m.phase == Phase::RoundOver) m.step({});
    CHECK(m.round == 2);
    CHECK(m.world.doors[0].open == 0);
    CHECK(m.aliveOn(1) == 3);
}

TEST_CASE("arena: out of time, the team with more health left wins, and equal health is a draw") {
    for (const bool hurt : {true, false}) {
        MatchConfig config;
        config.countdownSeconds = 0.1f;
        config.roundSeconds = 1;
        Match m(bananaworks(), sharedNav(), config, 1, std::vector<bool>(6, false));
        while (m.phase == Phase::Countdown) m.step({});
        if (hurt) applyDamage(m.world.fighters[0].health, 20);
        while (m.phase == Phase::Live) m.step({});
        CHECK(m.lastEnd == (hurt ? RoundEnd::Time : RoundEnd::Draw));
        CHECK(m.lastWinner == (hurt ? 1 : -1));
    }
}

TEST_CASE("arena: bots play a whole match through the building and someone wins") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 3, {});
    int steps = 0;
    for (; steps < 60 * 60 * 10 && m.phase != Phase::MatchOver; ++steps) m.step({});
    REQUIRE(m.phase == Phase::MatchOver);
    CHECK(std::max(m.score[0], m.score[1]) == MatchConfig{}.roundsToWin);
    CHECK(m.feed.size() >= 4);
}

namespace {

// One Scattergun blast at a target `distance` metres away, aimed at the chest.
float scatterBlast(float distance, bool ads) {
    World w(makeDuelField(), 5);
    w.addFighter(0, {0, 0.01f, 0}, 0, 2);
    w.addFighter(1, {0, 0.01f, distance}, kPi);
    std::vector<Command> commands(2);
    commands[0].ads = ads;
    commands[1].yaw = kPi;
    for (int i = 0; i < 6; ++i) w.step(commands);
    const Vec3 eye = w.fighters[0].body.eye();
    const Vec3 chest = w.fighters[1].body.position + Vec3{0, 1.1f, 0};
    commands[0].yaw = yawOf(chest - eye);
    commands[0].pitch = pitchOf(chest - eye);
    commands[0].fire = true;
    w.step(commands);
    commands[0].fire = false;
    for (int i = 0; i < 60; ++i) w.step(commands);
    return kMaxHealth - w.fighters[1].health.total();
}

}  // namespace

TEST_CASE("gunplay: the Scattergun's pellets go out in the same ring every time") {
    const WeaponDef& def = weapons()[2];
    REQUIRE(def.pellets > 1);
    for (int i = 1; i < def.pellets; ++i) {
        const RecoilKick o = pelletOffset(def, i);
        const float r = std::hypot(o.pitch, o.yaw);
        CHECK(r <= def.pelletSpread + 1e-4f);
        CHECK(r >= def.pelletSpread * 0.5f);
    }
    CHECK(pelletOffset(def, 0).pitch == 0);
    CHECK(pelletOffset(weapons()[0], 3).yaw == 0);  // single-shot guns have no ring
}

TEST_CASE("gunplay: the Scattergun wins up close and fades with range") {
    // Not "near" and "far": windows.h, which doctest includes on Windows, defines both as macros.
    const float pointBlank = scatterBlast(2.5f, true), longRange = scatterBlast(22, true);
    CHECK(pointBlank >= 90);          // most of the 108 lands point blank
    CHECK(pointBlank < kMaxHealth);   // but one blast never kills from full health
    CHECK(longRange < pointBlank * 0.45f);
}

namespace {

Match longshotMatch() {
    static const ArenaMap map = makeBananaworks();
    static const auto nav = std::make_shared<const NavGraph>(NavGraph::build(map));
    MatchConfig config;
    config.countdownSeconds = 0.1f;
    return Match(map, nav, config, 3, std::vector<bool>(6, false));
}

}  // namespace

TEST_CASE("arena: the Longshot appears on the roof, is picked up, and is dropped when empty") {
    Match m = longshotMatch();
    std::vector<Command> idle(6);
    while (m.phase != Phase::Live) m.step(idle);
    CHECK(m.longshot == Match::Longshot::Waiting);
    // Nobody can pull it out before they have it.
    std::vector<Command> pick(6);
    pick[0].selectWeapon = kLongshot;
    m.step(pick);
    CHECK(m.world.fighters[0].activeGun != kLongshot);

    while (m.roundClock < m.config.longshotAt + 0.1f) m.step(idle);
    CHECK(m.longshot == Match::Longshot::Ready);
    Fighter& f = m.world.fighters[0];
    f.body.position = m.map.longshotSpot + Vec3{0.3f, 0.05f, 0};
    m.step(idle);
    REQUIRE(m.longshot == Match::Longshot::Taken);
    CHECK(m.longshotTakenBy == 0);
    CHECK(f.carryingLongshot);
    CHECK(f.activeGun == kLongshot);
    CHECK(m.feed.back().victim == -1);

    // Four shots, then it is gone and you are back on your own gun.
    std::vector<Command> fire(6);
    fire[0].fire = true;
    fire[0].pitch = radians(60);  // into the sky
    for (int i = 0; i < 60 * 8; ++i) m.step(fire);
    CHECK_FALSE(f.carryingLongshot);
    CHECK(f.activeGun != kLongshot);
    CHECK(f.stats.shotsFired > 4);  // kept shooting with the next gun

    // Coming back for a new round, nobody holds it, even if they died with it out.
    m.world.give(1, kLongshot);
    m.world.respawn(1, {0, 1, 30}, 0);
    CHECK_FALSE(m.world.fighters[1].carryingLongshot);
    CHECK(m.world.fighters[1].activeGun != kLongshot);
}

TEST_CASE("nav: the Longshot spot on the roof can be reached from both spawns") {
    const ArenaMap map = makeBananaworks();
    const NavGraph nav = NavGraph::build(map);
    const int goal = nav.nearest(map.longshotSpot);
    REQUIRE(goal >= 0);
    for (int team = 0; team < 2; ++team) {
        const int from = nav.nearest(map.spawns[static_cast<std::size_t>(team)][0]);
        CHECK_FALSE(nav.path(from, goal).empty());
    }
}

// ---------------------------------------------------------------------------------------
// Bot tactics
// ---------------------------------------------------------------------------------------

namespace {
Plan bestPlan(const Situation& s, Plan current = Plan::Hunt) { return choosePlan(scorePlans(s), current, 10); }

Situation outnumbered() {
    Situation s;
    s.enemyVisible = true;
    s.enemyDistance = 12;
    s.enemiesSeen = 2;
    s.health = 0.4f;
    s.sinceHurt = 0.2f;
    s.coverKnown = true;
    return s;
}
}  // namespace

TEST_CASE("tactics: with nothing going on, hunt; with an enemy in view, fight") {
    Situation s;
    s.alliesClose = 1;
    CHECK(bestPlan(s) == Plan::Hunt);
    s.enemyVisible = true;
    s.enemiesSeen = 1;
    s.enemyDistance = 15;
    CHECK(bestPlan(s) == Plan::Fight);
}

TEST_CASE("tactics: retreat when outnumbered and hurt, with cover close by") {
    CHECK(bestPlan(outnumbered(), Plan::Fight) == Plan::Retreat);
    Situation s = outnumbered();
    s.coverKnown = false;
    CHECK(bestPlan(s, Plan::Fight) == Plan::Fight);  // nowhere to go
    s = outnumbered();
    s.enemiesSeen = 1;
    CHECK(bestPlan(s, Plan::Fight) == Plan::Fight);  // an even fight: stay in it
    s = outnumbered();
    s.enemyHurt = true;
    CHECK(bestPlan(s, Plan::Fight) == Plan::Fight);  // they are as hurt as you: finish it
    s = outnumbered();
    s.retreatReady = false;
    CHECK(bestPlan(s, Plan::Fight) == Plan::Fight);  // only just came out of cover
}

TEST_CASE("tactics: a bot on its own goes back to its team, unless it is the last one") {
    Situation s;
    s.aliveUs = 2;
    CHECK(bestPlan(s) == Plan::Regroup);
    s.aliveUs = 1;
    CHECK(bestPlan(s) == Plan::Hunt);
}

TEST_CASE("tactics: a plan is kept when a rival is only slightly better") {
    PlanScores scores{};
    scores[static_cast<std::size_t>(Plan::Hunt)] = 0.50f;
    scores[static_cast<std::size_t>(Plan::Pickup)] = 0.54f;
    CHECK(choosePlan(scores, Plan::Hunt, 5) == Plan::Hunt);
    CHECK(choosePlan(scores, Plan::Pickup, 5) == Plan::Pickup);
    scores[static_cast<std::size_t>(Plan::Pickup)] = 0.70f;
    CHECK(choosePlan(scores, Plan::Hunt, 5) == Plan::Pickup);
    CHECK(choosePlan(scores, Plan::Hunt, 0.1f) == Plan::Hunt);  // only just chosen: give it a moment
}

TEST_CASE("tactics: a hiding spot is close, reachable and out of sight") {
    World w = bananaworks().makeWorld(1);
    const Vec3 feet{-16, 0, 0}, threat{-28, 1.65f, 0};
    const auto spot = findHidingSpot(w, bananaworksNav(), feet, {threat}, 20);
    REQUIRE(spot);
    CHECK_FALSE(w.canSee(threat, *spot + Vec3{0, 1.65f, 0}));
    CHECK_FALSE(w.canSee(threat, *spot + Vec3{0, 0.9f, 0}));
    CHECK_FALSE(bananaworksNav().path(bananaworksNav().nearest(feet), bananaworksNav().nearest(*spot)).empty());
    CHECK_FALSE(findHidingSpot(w, bananaworksNav(), feet, {}, 20));  // nobody to hide from
}

TEST_CASE("tactics: bots still use the whole map, not one favourite spot") {
    // A guard for a real mistake: a tactic that raised the win rate sent everyone to the roof.
    int roof = 0, deaths = 0;
    for (std::uint64_t seed = 1; seed <= 4; ++seed) {
        Match m(bananaworks(), sharedNav(), MatchConfig{}, seed, {});
        std::size_t seen = 0;
        for (int i = 0; i < 60 * 60 * 5 && m.phase != Phase::MatchOver; ++i) {
            m.step({});
            for (; seen < m.feed.size(); ++seen) {
                if (m.feed[seen].victim < 0) continue;
                ++deaths;
                roof += m.world.fighters[static_cast<std::size_t>(m.feed[seen].victim)].body.position.y > 7 ? 1 : 0;
            }
        }
    }
    REQUIRE(deaths > 40);
    CHECK(roof < deaths * 0.6f);
}

TEST_CASE("arena: waiting out the buy phase is not being stuck") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 4, {});
    while (m.phase == Phase::Countdown) m.step({});
    for (int i = 0; i < 6; ++i) CHECK(m.bot(i)->timesStuck() == 0);
}

// ---------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------

#include "../src/game/settings.hpp"

TEST_CASE("settings: saving and loading gives the same settings back") {
    Settings s;
    s.sensitivity = 1.35f;
    s.fov = 104;
    s.volume = 0.25f;
    s.difficulty = 2;
    s.fullscreen = true;
    s.help = true;
    s.effectsVolume = 0.4f;
    s.interfaceVolume = 0.65f;
    s.keys[static_cast<std::size_t>(Action::Jump)] = 70;  // F
    s.keys[static_cast<std::size_t>(Action::BuyMenu)] = 0;  // unbound
    CHECK(fromText(toText(s)) == s);
}

TEST_CASE("settings: an older file without key bindings keeps the default keys") {
    const Settings s = fromText("sensitivity = 1.5\nvolume = 0.5\n");
    CHECK(s.keys == defaultKeys());
    CHECK(s.effectsVolume == 1);
    CHECK(fromText("key_jump = 99999\n").key(Action::Jump) == 0);  // nonsense is unbound, not a crash
}

TEST_CASE("settings: a damaged file falls back to safe values") {
    CHECK(fromText("") == Settings{});
    CHECK(fromText("sensitivity = banana\nnonsense\n\nfuture_option = 3\n") == Settings{});
    const Settings s = fromText("fov = 9999\nvolume = -4\ndifficulty = 1e30\nsensitivity = 0\n");
    CHECK(s.fov == 110);
    CHECK(s.volume == 0);
    CHECK(s.difficulty == 2);
    CHECK(s.sensitivity == Approx(0.2f));
}

// ---------------------------------------------------------------------------------------
// Inventory, the banana, sights and animations
// ---------------------------------------------------------------------------------------

#include "../src/game/viewmodel.hpp"

namespace {
// Two fighters `distance` metres apart, facing each other, the first holding the banana.
World bananaDuel(float distance) {
    World w(makeDuelField(), 3);
    w.addFighter(0, {0, 0.01f, 0}, 0);
    w.addFighter(1, {0, 0.01f, -distance}, kPi);
    std::vector<Command> c(2);
    c[1].yaw = kPi;
    c[0].selectWeapon = kBanana;
    w.step(c);
    c[0].selectWeapon = -1;
    for (int i = 0; i < 40; ++i) w.step(c);
    return w;
}
std::vector<Command> swing() {
    std::vector<Command> c(2);
    c[0].fire = true;
    c[1].yaw = kPi;
    return c;
}
}  // namespace

TEST_CASE("inventory: you can hold your two guns and the banana, and nothing else") {
    World w(makeDuelField(), 1);
    w.addFighter(0, {0, 0.01f, 0}, 0, kScattergun);
    CHECK(w.fighters[0].activeGun == kScattergun);
    const auto pick = [&](int weapon) {
        std::vector<Command> c(1);
        c[0].selectWeapon = weapon;
        w.step(c);
        return w.fighters[0].activeGun;
    };
    CHECK(pick(kPeashooter) == kPeashooter);
    CHECK(pick(kSmg) == kPeashooter);       // nobody bought an SMG
    CHECK(pick(kLongshot) == kPeashooter);  // and nobody handed over the Longshot
    CHECK(pick(kBanana) == kBanana);
    CHECK(w.fighters[0].lastGun == kPeashooter);
    w.give(0, kLongshot);
    CHECK(pick(kScattergun) == kScattergun);
    CHECK(pick(kLongshot) == kLongshot);
}

TEST_CASE("banana: three swings finish a fresh opponent, one at a time") {
    World w = bananaDuel(1.5f);
    int steps = 0;
    for (; steps < 60 * 5 && w.fighters[1].health.alive(); ++steps) w.step(swing());
    CHECK_FALSE(w.fighters[1].health.alive());
    CHECK(w.fighters[0].swings == 3);
    CHECK(static_cast<float>(steps) * kStep == Approx(2 * kMelee.interval + kMelee.windup).epsilon(0.05));
    CHECK(w.hits.back().weapon == kBanana);
    CHECK(w.fighters[0].stats.shotsFired == 0);
}

TEST_CASE("banana: it needs reach, aim and a clear path") {
    World far_ = bananaDuel(4);
    for (int i = 0; i < 60; ++i) far_.step(swing());
    CHECK(far_.fighters[1].health.total() == Approx(kMaxHealth));

    World behind = bananaDuel(1.5f);
    auto away = swing();
    away[0].yaw = kPi;
    for (int i = 0; i < 60; ++i) behind.step(away);
    CHECK(behind.fighters[1].health.total() == Approx(kMaxHealth));

    World walled = bananaDuel(1.5f);
    walled.solids.push_back(boxAt({0, 0, -0.75f}, 4, 3, 0.05f));
    for (int i = 0; i < 60; ++i) walled.step(swing());
    CHECK(walled.fighters[1].health.total() == Approx(kMaxHealth));
}

TEST_CASE("banana: two fighters swinging at once hit each other") {
    World w = bananaDuel(1.5f);
    auto both = swing();
    both[1].selectWeapon = kBanana;
    std::vector<Command> draw(2);
    draw[1] = both[1];
    w.step(draw);
    draw[1].selectWeapon = -1;
    for (int i = 0; i < 40; ++i) w.step(draw);
    both[1].selectWeapon = -1;
    both[1].fire = true;
    for (int i = 0; i < 60 * 3; ++i) w.step(both);
    CHECK_FALSE(w.fighters[0].health.alive());
    CHECK_FALSE(w.fighters[1].health.alive());
}

TEST_CASE("equip: nothing can attack while it is being drawn") {
    World w(makeDuelField(), 1);
    w.addFighter(0, {0, 0.01f, 0}, 0);
    std::vector<Command> c(1);
    w.give(0, kSmg);  // draws it
    c[0].fire = true;
    for (int i = 0; i < 20; ++i) w.step(c);
    CHECK(w.fighters[0].stats.shotsFired == 0);
    CHECK(w.fighters[0].equippedFrom == kCarbine);
    for (int i = 0; i < 10; ++i) w.step(c);
    CHECK(w.fighters[0].stats.shotsFired > 0);
}

TEST_CASE("sights: zoom is what it says, and only the Longshot has a scope") {
    for (const float base : {80.0f, 95.0f, 110.0f}) {
        const float scoped = viewmodel::zoomedFov(base, viewmodel::sightOf(kLongshot).zoom);
        CHECK(std::tan(radians(base) / 2) / std::tan(radians(scoped) / 2) == Approx(3));
        CHECK(viewmodel::zoomedFov(base, 1) == Approx(base));
    }
    for (int gun = 0; gun < kWeaponCount; ++gun) CHECK(viewmodel::sightOf(gun).scope == (gun == kLongshot));
}

TEST_CASE("animations: every draw starts out of view and settles into the normal hold") {
    const auto size = [](const viewmodel::Hold& h) {
        return std::fabs(h.right) + std::fabs(h.up) + std::fabs(h.forward) +
               (std::fabs(h.yaw) + std::fabs(h.pitch) + std::fabs(h.roll) + std::fabs(h.spin)) / 100 + std::fabs(h.pump);
    };
    for (int weapon = 0; weapon < kWeaponCount; ++weapon) {
        const float end = viewmodel::equipSeconds(weapon);
        CHECK(viewmodel::equipHold(weapon, 0).up < -0.2f);
        CHECK(size(viewmodel::equipHold(weapon, end - 0.001f)) < 0.05f);  // no jump at the end
        CHECK(size(viewmodel::equipHold(weapon, end)) == 0);
        // And no jumps on the way: a 60th of a second never moves it more than a hand could.
        for (float t = 0; t < end; t += kStep) {
            const auto a = viewmodel::equipHold(weapon, t), b = viewmodel::equipHold(weapon, t + kStep);
            CHECK(std::fabs(a.up - b.up) < 0.08f);
            CHECK(std::fabs(a.roll - b.roll) < 25);
        }
    }
    CHECK(viewmodel::equipHold(kBanana, 0).spin == Approx(720));  // two full turns
    CHECK(size(viewmodel::swingHold(0.42f, true)) == 0);
    CHECK(viewmodel::pumpAfterShot(0.1f) == 0);
    CHECK(viewmodel::pumpAfterShot(0.49f) > 0.9f);
}
