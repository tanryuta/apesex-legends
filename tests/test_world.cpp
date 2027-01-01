// The world: shapes, health, projectiles and doors.
#include "helpers.hpp"

TEST_CASE("geometry: a segment hits the near side of a box") {
    const Box box{{-1, -1, -1}, {1, 1, 1}};
    const auto t = segmentHit({-3, 0, 0}, {3, 0, 0}, box);
    REQUIRE(t);
    CHECK(*t == Approx(2.0f / 6.0f));
    CHECK_FALSE(segmentHit({-3, 2, 0}, {3, 2, 0}, box));
    CHECK_FALSE(segmentHit({-3, 0, 0}, {-2, 0, 0}, box));  // stops short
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

TEST_CASE("geometry: shots and sight lines stop at ramps") {
    const Ramp r = makeArenaRamps()[0];
    CHECK(segmentHit({0, 1.0f, -20}, {0, 1.0f, 0}, r));        // into the slope
    CHECK_FALSE(segmentHit({0, 2.5f, -20}, {0, 2.5f, 0}, r));  // over it
    CHECK(segmentHit({0, 5, -5}, {0, -1, -5}, r));             // straight down onto it
    CHECK_FALSE(lineOfSight({}, {r}, {0, 1.0f, -20}, {0, 1.0f, 0}));
}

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

TEST_CASE("doors: one swing of the banana breaks a door, shut or open, but not through a wall") {
    const auto swingAt = [](Vec3 position, float yaw, int open) {
        World w = doorWorld();
        w.resetDoors();
        w.doors[0].open = open;
        w.addFighter(0, position, yaw, kBanana);
        Command c;
        c.yaw = yaw;
        c.fire = true;
        for (int i = 0; i < 20; ++i) w.step({c});
        CHECK(w.fighters[0].swings == 1);
        return w.doors[0].broken();
    };
    CHECK(swingAt({0, 0.01f, -2.5f}, 0, 0));                // in front of it
    CHECK(swingAt({0.6f, 0.01f, -3.2f}, -kPi / 2, 1));      // its open leaf, from the side
    CHECK_FALSE(swingAt({0, 0.01f, -1.0f}, 0, 0));          // out of reach
    CHECK_FALSE(swingAt({0, 0.01f, -2.5f}, kPi, 0));        // facing away
    CHECK_FALSE(swingAt({-1.6f, 0.01f, -3.0f}, 0, 0));      // at the wall beside it
}

TEST_CASE("doors: a shot from far away damages a door less") {
    const auto damageFrom = [](float distance) {
        World w = doorWorld();
        w.solids.resize(1);  // just the ground, so nothing else is in the way
        w.addFighter(0, {0, 0.01f, -4 + distance}, 0, kSmg);
        Command c;
        c.fire = c.ads = true;
        c.pitch = radians(-0.5f);
        w.step({c});
        for (int i = 0; i < 30; ++i) w.step({Command{}});
        return w.doors[0].maxHealth - w.doors[0].health;
    };
    CHECK(damageFrom(3) == Approx(13));
    CHECK(damageFrom(30) == Approx(13 * 0.55f));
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
