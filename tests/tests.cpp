#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "../src/sim/arena.hpp"
#include "../src/sim/bot.hpp"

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
        for (int i = 0; i < 600; ++i) shots += updateWeapon(s, def, {true, false}, kStep);
        CHECK(shots == Approx(def.roundsPerMinute / 6).epsilon(0.01));  // 10 seconds
    }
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

TEST_CASE("health: shield absorbs first and overkill is not counted") {
    Health h;
    CHECK(applyDamage(h, 100) == Approx(100));
    CHECK(h.shield == Approx(0));
    CHECK(h.health == Approx(75));
    CHECK(applyDamage(h, 500) == Approx(75));
    CHECK_FALSE(h.alive());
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
// Exercises. These are skipped until you write the code they test. To run one:
//     tests --no-skip -tc="Exercise 1*"
// When it passes, delete `* doctest::skip()` so that it runs every time.
// ---------------------------------------------------------------------------------------

TEST_CASE("Exercise 1: shields recharge after a delay" * doctest::skip()) {
    Health h;
    applyDamage(h, 90);  // shield 0, health 85
    auto wait = [&](float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kStep + 0.5f); ++i) updateShieldRecharge(h, kStep);
    };
    wait(kShieldRechargeDelay - 0.2f);
    CHECK(h.shield == Approx(0));
    wait(0.2f + 1.0f);
    CHECK(h.shield == Approx(kShieldRechargeRate).epsilon(0.05));
    applyDamage(h, 5);  // a hit starts the delay again
    const float interrupted = h.shield;
    wait(1);
    CHECK(h.shield == Approx(interrupted));
    wait(20);
    CHECK(h.shield == h.maxShield);
    CHECK(h.health == Approx(85));  // health does not recharge

    applyDamage(h, 1000);
    wait(20);
    CHECK(h.shield == Approx(0));
}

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
