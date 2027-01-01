// Guns: fire rate, reloads, spray patterns and spread.
#include "helpers.hpp"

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
    for (int i = 0; i < 30; ++i) w.step(commands);  // land, settle and raise the sight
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

TEST_CASE("weapon: damage falls off with distance, in a straight line between two points") {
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

TEST_CASE("weapon: falloff fits the arena, and every gun hits hardest up close") {
    const Box& floor = bananaworks().bounds;
    CHECK(floor.max.x - floor.min.x == Approx(kArenaLength));  // or every falloff distance is off
    for (const WeaponDef& def : weapons()) {
        if (def.melee || def.pickup) continue;
        CAPTURE(def.name);
        CHECK(def.falloffStart < def.falloffEnd);
        CHECK(def.falloffEnd < kArenaLength);
        CHECK(def.falloffMinimum < 1);
        CHECK(def.falloffMinimum > 0.2f);
    }
}

TEST_CASE("weapon: a far hit does less damage than a near one") {
    const auto hitFrom = [](float distance) {
        World w({boxAt({0, -1, 0}, 200, 1, 200)}, 1);
        w.addFighter(0, {0, 0.01f, distance}, 0, kSmg);
        w.addFighter(1, {0, 0.01f, 0}, 0, kSmg);
        std::vector<Command> c(2);
        c[0].ads = c[0].fire = true;
        c[0].pitch = -radians(0.3f);
        for (int i = 0; i < 60; ++i) {
            w.step(c);
            if (!w.hits.empty()) return w.hits[0].damage / (w.hits[0].headshot ? w.fighters[0].weapon().headMultiplier : 1);
        }
        return 0.0f;
    };
    CHECK(hitFrom(4) == Approx(13));
    CHECK(hitFrom(30) == Approx(13 * 0.55f));
}

TEST_CASE("weapon: what you hold sets how fast you run, and switching can't cheat it") {
    const auto topSpeed = [](int gun) {
        World w({boxAt({0, -1, 0}, 200, 1, 200)}, 1);
        w.addFighter(0, {0, 0.01f, 60}, 0, gun);
        for (int i = 0; i < 90; ++i) w.step({walk(true)});
        return speedOf(w.fighters[0].body);
    };
    const float sprint = MoveTuning{}.sprintSpeed;
    for (int gun = 0; gun < kWeaponCount; ++gun) CHECK(topSpeed(gun) == Approx(sprint * weaponAt(gun).runSpeed).epsilon(0.01));
    CHECK(topSpeed(kBanana) > topSpeed(kPeashooter));
    CHECK(topSpeed(kPeashooter) > topSpeed(kCarbine));
    CHECK(topSpeed(kCarbine) > topSpeed(kLongshot));

    // The banana's speed only comes once it is out.
    World w({boxAt({0, -1, 0}, 200, 1, 200)}, 1);
    w.addFighter(0, {0, 0.01f, 60}, 0, kCarbine);
    for (int i = 0; i < 90; ++i) w.step({walk(true)});
    Command c = walk(true);
    c.selectWeapon = kBanana;
    w.step({c});
    w.step({c});
    CHECK(speedOf(w.fighters[0].body) == Approx(sprint * weaponAt(kCarbine).runSpeed).epsilon(0.01));
    for (int i = 0; i < 60; ++i) w.step({c});
    CHECK(speedOf(w.fighters[0].body) == Approx(sprint * weaponAt(kBanana).runSpeed).epsilon(0.01));
}

TEST_CASE("gunplay: raising the sight takes the weapon's ADS time, and lowering it is quicker") {
    World w(makeDuelField(), 1);
    w.addFighter(0, {0, 0.01f, 0}, 0, kCarbine);
    std::vector<Command> c(1);
    for (int i = 0; i < 30; ++i) w.step(c);  // land, and finish drawing
    c[0].ads = true;
    const float ads = weaponAt(kCarbine).adsSeconds;
    const int half = static_cast<int>(ads / 2 / kStep + 0.5f);
    for (int i = 0; i < half; ++i) w.step(c);
    CHECK(w.fighters[0].aim == Approx(0.5f).epsilon(0.1));
    for (int i = 0; i < half + 1; ++i) w.step(c);
    CHECK(w.fighters[0].aim == 1);
    c[0].ads = false;
    for (int i = 0; i < static_cast<int>(ads / 1.5f / kStep) + 1; ++i) w.step(c);
    CHECK(w.fighters[0].aim == 0);
    // The banana has no sight.
    w.draw(w.fighters[0], kBanana);
    c[0].ads = true;
    for (int i = 0; i < 60; ++i) w.step(c);
    CHECK(w.fighters[0].aim == 0);
}

TEST_CASE("gunplay: being hit nudges your view up (flinch), and it settles again") {
    World w(makeDuelField(), 1);
    w.addFighter(0, {0, 0.01f, 0}, 0, kCarbine);
    w.addFighter(1, {0, 0.01f, -6}, 0, kCarbine);  // in front of fighter 0, facing away
    std::vector<Command> c(2);
    c[0].yaw = 0;  // facing -Z, at fighter 1
    for (int i = 0; i < 30; ++i) w.step(c);
    CHECK(w.fighters[1].recoilPitch == 0);
    c[0].fire = true;
    c[0].ads = true;
    bool hit = false;
    for (int i = 0; i < 60 && !hit; ++i) {
        w.step(c);
        hit = !w.hits.empty();
    }
    REQUIRE(hit);
    const float kick = w.fighters[1].recoilPitch;
    CHECK(kick > 0);
    CHECK(kick <= radians(kFlinch.most) + 1e-5f);
    c[0].fire = false;
    for (int i = 0; i < 120; ++i) w.step(c);
    CHECK(std::fabs(w.fighters[1].recoilPitch) < kick * 0.05f);
}
