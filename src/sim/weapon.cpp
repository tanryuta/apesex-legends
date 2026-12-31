#include "weapon.hpp"

namespace sim {

std::vector<RecoilKick> buildPattern(const std::vector<RecoilStroke>& strokes) {
    std::vector<RecoilKick> kicks;
    for (const RecoilStroke& s : strokes)
        for (int i = 0; i < s.shots; ++i) kicks.push_back({s.pitch, s.yaw});
    return kicks;
}

const std::vector<WeaponDef>& weapons() {
    static const std::vector<WeaponDef> defs = [] {
        WeaponDef carbine;
        carbine.name = "Carbine";
        carbine.price = 2900;
        carbine.damage = 20;
        carbine.roundsPerMinute = 640;
        carbine.magazine = 28;
        carbine.reloadSeconds = 2.3f;
        carbine.projectileSpeed = 320;
        carbine.hipSpread = 2.2f;
        // "The hook": a hard climb, a drift right, a swing back left past the centre,
        // then a gentle settle. Shots: 7 + 7 + 7 + 7 = the whole 28-round magazine.
        carbine.recoil = buildPattern({{7, 0.55f, 0.04f},
                                       {7, 0.35f, 0.22f},
                                       {7, 0.25f, -0.38f},
                                       {7, 0.15f, 0.12f}});
        carbine.falloffStart = 40;
        carbine.falloffEnd = 80;
        carbine.falloffMinimum = 0.8f;

        WeaponDef smg;
        smg.name = "SMG";
        smg.price = 1600;
        smg.damage = 13;
        smg.roundsPerMinute = 1000;
        smg.magazine = 27;
        smg.reloadSeconds = 1.8f;
        smg.projectileSpeed = 220;
        smg.hipSpread = 1.4f;
        // "The zigzag": a short climb, then left-right-left-right with less climb each time.
        // Shots: 5 + 5 + 6 + 6 + 5 = 27.
        smg.recoil = buildPattern({{5, 0.45f, 0.0f},
                                   {5, 0.30f, -0.36f},
                                   {6, 0.26f, 0.42f},
                                   {6, 0.22f, -0.40f},
                                   {5, 0.18f, 0.34f}});
        smg.falloffStart = 12;
        smg.falloffEnd = 35;
        smg.falloffMinimum = 0.6f;

        WeaponDef scatter;
        scatter.name = "Scattergun";
        scatter.price = 1850;
        scatter.damage = 12;  // per pellet: 9 pellets, 108 for a point-blank blast
        scatter.headMultiplier = 1.25f;
        scatter.pellets = 9;
        scatter.pelletSpread = 3.2f;
        scatter.roundsPerMinute = 72;
        scatter.magazine = 5;
        scatter.reloadSeconds = 2.6f;
        scatter.projectileSpeed = 170;
        scatter.projectileGravity = 6;
        scatter.hipSpread = 0.6f;
        scatter.firstShotHipScale = 1;
        scatter.airborneSpreadScale = 1.3f;
        // One big kick per blast that has time to settle before the next.
        scatter.recoil = buildPattern({{5, 2.6f, 0.0f}});
        scatter.recoveryDelay = 0.08f;
        scatter.recoveryRate = 7;
        scatter.patternReset = 0.9f;
        scatter.falloffStart = 8;
        scatter.falloffEnd = 20;
        scatter.falloffMinimum = 0.5f;

        // The power weapon on the Packhouse roof. Two body shots or one headshot kills, but
        // hip fire is wild and it holds four rounds, so it has to be taken and then used well.
        WeaponDef longshot;
        longshot.name = "Longshot";
        longshot.pickup = true;
        longshot.slot = Slot::Power;
        longshot.damage = 95;
        longshot.headMultiplier = 1.9f;
        longshot.roundsPerMinute = 48;
        longshot.magazine = 4;
        longshot.reloadSeconds = 3;
        longshot.projectileSpeed = 600;
        longshot.projectileGravity = 3;
        longshot.hipSpread = 5;
        longshot.firstShotHipScale = 1;
        longshot.airborneSpreadScale = 1.5f;
        longshot.recoil = buildPattern({{4, 3.5f, 0.0f}});
        longshot.recoveryDelay = 0.1f;
        longshot.recoveryRate = 6;
        longshot.patternReset = 1.5f;

        // ---- Secondaries. Everyone starts with the Peashooter; the other two are bought.

        // The free sidearm: one shot per click, light kick, three headshots kill.
        WeaponDef pea;
        pea.name = "Peashooter";
        pea.slot = Slot::Secondary;
        pea.price = 0;
        pea.semiAuto = true;
        pea.damage = 26;
        pea.headMultiplier = 2.0f;
        pea.roundsPerMinute = 400;
        pea.magazine = 12;
        pea.reloadSeconds = 1.75f;
        pea.projectileSpeed = 260;
        pea.hipSpread = 1.0f;
        pea.airborneSpreadScale = 2.0f;
        // Each shot climbs a little and leans right, then left: tap it slowly and the
        // pattern resets, click as fast as you can and it walks up.
        pea.recoil = buildPattern({{4, 0.6f, 0.06f}, {4, 0.5f, -0.1f}, {4, 0.45f, 0.08f}});
        pea.recoveryDelay = 0.2f;  // longer than the gap between shots, so the pattern holds
        pea.recoveryRate = 10;
        pea.patternReset = 0.35f;
        pea.falloffStart = 20;
        pea.falloffEnd = 45;
        pea.falloffMinimum = 0.7f;

        // A double-barrel cut short: two blasts with a wide spread, then a long reload.
        WeaponDef sawn;
        sawn.name = "Sawn-Off";
        sawn.slot = Slot::Secondary;
        sawn.price = 300;
        sawn.semiAuto = true;
        sawn.pellets = 12;
        sawn.damage = 10;  // per pellet: 120 point blank, so two blasts to kill
        sawn.headMultiplier = 1.25f;
        sawn.pelletSpread = 6.5f;
        sawn.roundsPerMinute = 240;  // both barrels can go quickly
        sawn.magazine = 2;
        sawn.reloadSeconds = 2.2f;
        sawn.projectileSpeed = 150;
        sawn.projectileGravity = 6;
        sawn.hipSpread = 0.8f;
        sawn.firstShotHipScale = 1;
        sawn.airborneSpreadScale = 1.2f;
        sawn.recoil = buildPattern({{2, 4.0f, 0.0f}});
        sawn.recoveryDelay = 0.3f;
        sawn.recoveryRate = 8;
        sawn.patternReset = 0.6f;
        sawn.falloffStart = 4;
        sawn.falloffEnd = 12;
        sawn.falloffMinimum = 0.4f;

        // A heavy revolver-style pistol. One headshot kills from full health and three body
        // shots do, but it is only accurate while you stand still: every m/s you move adds
        // spread, aimed or not.
        WeaponDef cannon;
        cannon.name = "Hand Cannon";
        cannon.slot = Slot::Secondary;
        cannon.price = 800;
        cannon.semiAuto = true;
        cannon.damage = 55;
        cannon.headMultiplier = 2.75f;  // 151: just over full health
        cannon.roundsPerMinute = 140;
        cannon.magazine = 6;
        cannon.reloadSeconds = 2.4f;
        cannon.projectileSpeed = 380;
        cannon.projectileGravity = 4;
        cannon.hipSpread = 1.4f;
        cannon.firstShotHipScale = 0.25f;
        cannon.airborneSpreadScale = 4;
        cannon.moveSpread = 0.55f;  // walking (4.8 m/s) adds 2.6 degrees, sprinting about 4
        cannon.recoil = buildPattern({{6, 3.2f, 0.3f}});
        cannon.recoveryDelay = 0.5f;
        cannon.recoveryRate = 9;
        cannon.patternReset = 0.7f;
        cannon.falloffStart = 30;
        cannon.falloffEnd = 60;
        cannon.falloffMinimum = 0.75f;

        // ---- Melee. Always carried, never runs out.
        WeaponDef club;
        club.name = "Coconut Club";
        club.slot = Slot::Melee;
        club.melee = true;
        club.damage = 50;
        club.headMultiplier = 1.5f;
        club.roundsPerMinute = 100;
        club.magazine = 1;
        club.reloadSeconds = 0;
        club.projectileSpeed = 140;
        club.projectileGravity = 0;
        club.range = 2.3f;
        club.hipSpread = 0;
        club.firstShotHipScale = 1;
        club.airborneSpreadScale = 1;
        club.recoil = buildPattern({{1, 0.0f, 0.0f}});

        return std::vector<WeaponDef>{carbine, smg, scatter, longshot, pea, sawn, cannon, club};
    }();
    return defs;
}

int updateWeapon(WeaponState& s, const WeaponDef& def, TriggerInput input, float dt) {
    s.cooldown -= dt;
    s.sinceShot += dt;
    if (s.sinceShot > def.patternReset) s.burstIndex = 0;
    // A semi-automatic remembers a fresh pull for a moment, so a click made just before the
    // gun is ready still fires instead of being lost.
    const bool freshPull = input.fire && !s.triggerHeld;
    s.triggerHeld = input.fire;
    s.pullPending = freshPull ? 0.15f : std::max(0.0f, s.pullPending - dt);

    if (!def.melee) {
        if (s.reloadTimer > 0) {
            s.reloadTimer -= dt;
            if (s.reloadTimer <= 0) {
                s.reloadTimer = 0;
                s.ammo = def.magazine;
            }
        } else if ((input.reload && s.ammo < def.magazine) || s.ammo == 0) {
            s.reloadTimer = def.reloadSeconds;
        }
    }

    int shots = 0;
    const bool wants = def.semiAuto ? s.pullPending > 0 : input.fire;
    if (wants && s.reloadTimer <= 0) {
        // The leftover (negative) cooldown carries over to the next shot. Setting it to
        // the full interval instead would round every gun down to a multiple of the
        // step length: a 1000 RPM gun at 60 steps per second would really fire at 900.
        while (s.cooldown <= 0 && (def.melee || s.ammo > 0)) {
            s.cooldown += def.shotInterval();
            if (!def.melee) --s.ammo;
            ++shots;
            if (def.semiAuto) {
                s.pullPending = 0;  // one shot per pull
                break;
            }
        }
        if (shots > 0) s.sinceShot = 0;
    }
    // Time spent not shooting must not be saved up and released as a burst.
    s.cooldown = std::max(s.cooldown, wants ? -dt : 0.0f);
    return shots;
}

RecoilKick recoilForShot(const WeaponDef& def, int shotIndex) {
    if (def.recoil.empty()) return {};
    const auto last = static_cast<int>(def.recoil.size()) - 1;
    return def.recoil[static_cast<std::size_t>(std::min(shotIndex, last))];
}

RecoilKick pelletOffset(const WeaponDef& def, int pellet) {
    if (pellet <= 0 || def.pellets <= 1) return {};
    const int ring = def.pellets - 1;
    const bool inner = pellet % 2 == 0;
    const float angle = 2 * kPi * static_cast<float>(pellet - 1) / static_cast<float>(ring);
    const float r = def.pelletSpread * (inner ? 0.55f : 1.0f);
    return {r * std::sin(angle), r * std::cos(angle)};
}

RecoilKick patternPoint(const WeaponDef& def, int shotIndex) {
    RecoilKick sum;
    for (int i = 0; i < shotIndex; ++i) {
        const RecoilKick k = recoilForShot(def, i);
        sum.pitch += k.pitch;
        sum.yaw += k.yaw;
    }
    return sum;
}

float theoreticalTtk(const WeaponDef& def, float hitPoints, float accuracy) {
    const int hits = static_cast<int>(std::ceil(hitPoints / def.damage));
    const int shots = static_cast<int>(std::ceil(static_cast<float>(hits) / accuracy - 1e-4f));
    const int reloads = (shots - 1) / def.magazine;
    return static_cast<float>(shots - 1 - reloads) * def.shotInterval() +
           static_cast<float>(reloads) * def.reloadSeconds;
}

// EXERCISE 2: make shots weaker at long range.
//
// Return a multiplier for a shot that has travelled `distance` metres:
//   - 1.0 up to falloffStart
//   - def.falloffMinimum from falloffEnd onwards
//   - a straight line between the two
// Think about: what happens if falloffStart == falloffEnd?
float falloffMultiplier(const WeaponDef& def, float distance) {
    (void)def;
    (void)distance;
    return 1.0f;
}

}  // namespace sim
