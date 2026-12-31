#include "weapon.hpp"

namespace sim {

const std::vector<WeaponDef>& weapons() {
    static const std::vector<WeaponDef> defs = [] {
        WeaponDef carbine;
        carbine.name = "Carbine";
        carbine.damage = 18;
        carbine.roundsPerMinute = 640;
        carbine.magazine = 28;
        carbine.reloadSeconds = 2.3f;
        carbine.projectileSpeed = 320;
        carbine.hipSpread = 2.2f;
        carbine.adsSpread = 0.15f;
        carbine.recoil = {{0.45f, 0.05f}, {0.5f, 0.1f}, {0.5f, 0.15f}, {0.4f, 0.2f},
                          {0.35f, -0.1f}, {0.3f, -0.25f}, {0.3f, -0.25f}, {0.25f, 0.15f}};
        carbine.falloffStart = 40;
        carbine.falloffEnd = 80;
        carbine.falloffMinimum = 0.8f;

        WeaponDef smg;
        smg.name = "SMG";
        smg.damage = 13;
        smg.roundsPerMinute = 1000;
        smg.magazine = 27;
        smg.reloadSeconds = 1.8f;
        smg.projectileSpeed = 220;
        smg.hipSpread = 1.4f;
        smg.adsSpread = 0.4f;
        smg.recoil = {{0.3f, 0.1f}, {0.35f, -0.15f}, {0.4f, 0.25f}, {0.4f, -0.3f},
                      {0.35f, 0.35f}, {0.35f, -0.35f}};
        smg.falloffStart = 12;
        smg.falloffEnd = 35;
        smg.falloffMinimum = 0.6f;

        return std::vector<WeaponDef>{carbine, smg};
    }();
    return defs;
}

int updateWeapon(WeaponState& s, const WeaponDef& def, TriggerInput input, float dt) {
    constexpr float kBurstReset = 0.25f;

    s.cooldown -= dt;
    s.sinceShot += dt;
    if (s.sinceShot > kBurstReset) s.burstIndex = 0;

    if (s.reloadTimer > 0) {
        s.reloadTimer -= dt;
        if (s.reloadTimer <= 0) {
            s.reloadTimer = 0;
            s.ammo = def.magazine;
        }
    } else if ((input.reload && s.ammo < def.magazine) || s.ammo == 0) {
        s.reloadTimer = def.reloadSeconds;
    }

    int shots = 0;
    if (input.fire && s.reloadTimer <= 0) {
        // The leftover (negative) cooldown carries over to the next shot. Setting it to
        // the full interval instead would round every gun down to a multiple of the
        // step length: a 1000 RPM gun at 60 steps per second would really fire at 900.
        while (s.cooldown <= 0 && s.ammo > 0) {
            s.cooldown += def.shotInterval();
            --s.ammo;
            ++shots;
        }
        if (shots > 0) s.sinceShot = 0;
    }
    // Time spent not shooting must not be saved up and released as a burst.
    s.cooldown = std::max(s.cooldown, input.fire ? -dt : 0.0f);
    return shots;
}

RecoilKick recoilForShot(const WeaponDef& def, int shotIndex) {
    if (def.recoil.empty()) return {};
    const auto last = static_cast<int>(def.recoil.size()) - 1;
    return def.recoil[static_cast<std::size_t>(std::min(shotIndex, last))];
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
