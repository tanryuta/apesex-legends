// Inventory, the banana, sights and draw animations.
#include "helpers.hpp"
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

TEST_CASE("inventory: one primary, one secondary and the banana, and nothing else") {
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
    CHECK(pick(kSmg) == kPeashooter);       // not carried
    CHECK(pick(kLongshot) == kPeashooter);  // and nobody handed over the Longshot
    CHECK(pick(kBanana) == kBanana);
    CHECK(w.fighters[0].lastGun == kPeashooter);
    w.give(0, kLongshot);
    CHECK(w.fighters[0].activeGun == kLongshot);
    CHECK(pick(kScattergun) == kLongshot);  // it took the Scattergun's place
    CHECK(pick(kPeashooter) == kPeashooter);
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
