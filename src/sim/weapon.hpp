#pragma once
#include <string>
#include <vector>

#include "math.hpp"

namespace sim {

struct RecoilKick {
    float pitch = 0, yaw = 0;  // degrees
};

// Everything that makes one gun different from another. It is plain data, so a new
// weapon is a new entry in weapons() and needs no new code.
struct WeaponDef {
    std::string name;
    float damage = 0;
    float headMultiplier = 1.5f;
    float roundsPerMinute = 600;
    int magazine = 30;
    float reloadSeconds = 2;
    float projectileSpeed = 300;    // m/s
    float projectileGravity = 9.8f; // m/s^2, how quickly shots drop
    float hipSpread = 2;            // degrees, half-angle of the cone
    float adsSpread = 0.2f;
    std::vector<RecoilKick> recoil; // one per shot; the last entry repeats

    // Used by Exercise 2.
    float falloffStart = 1000, falloffEnd = 1000;  // metres
    float falloffMinimum = 1;                      // damage multiplier at falloffEnd

    float shotInterval() const { return 60.0f / roundsPerMinute; }
};

const std::vector<WeaponDef>& weapons();

struct WeaponState {
    int ammo = 0;
    float cooldown = 0;      // seconds until the next shot is allowed
    float reloadTimer = 0;   // above 0 while reloading
    int burstIndex = 0;      // position in the recoil pattern
    float sinceShot = 1000;
};

struct TriggerInput {
    bool fire = false, reload = false;
};

// Advances timers and returns how many shots leave the barrel this step (usually 0 or 1).
int updateWeapon(WeaponState& state, const WeaponDef& def, TriggerInput input, float dt);

RecoilKick recoilForShot(const WeaponDef& def, int shotIndex);

// On-paper time to kill: every `accuracy` fraction of shots lands on the body.
// The clock starts at the first shot, so one-shot kills take 0 seconds.
float theoreticalTtk(const WeaponDef& def, float hitPoints, float accuracy);

// EXERCISE 2. See docs/LEARNING_PATH.md.
float falloffMultiplier(const WeaponDef& def, float distance);

}  // namespace sim
