#pragma once
#include <string>
#include <vector>

#include "math.hpp"

namespace sim {

struct RecoilKick {
    float pitch = 0, yaw = 0;  // degrees; pitch up, yaw to the right
};

// A recoil pattern is written as a few strokes, the way you would describe it out loud:
// "seven shots straight up, then seven drifting right, then it swings back left".
// buildPattern() turns the strokes into one kick per shot.
struct RecoilStroke {
    int shots = 1;
    float pitch = 0, yaw = 0;  // degrees per shot
};
std::vector<RecoilKick> buildPattern(const std::vector<RecoilStroke>& strokes);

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

    // Accuracy. Aiming down sights is exact: every shot goes where the crosshair plus the
    // recoil pattern says, so the pattern is the same every time and can be learned.
    // Hip fire adds a random cone on top, as it does in most shooters.
    float hipSpread = 2;            // degrees, half-angle of the cone
    float adsSpread = 0;            // keep at 0 for a fully learnable spray
    float firstShotHipScale = 0.5f; // the first hip-fire shot of a burst is tighter
    float airborneSpreadScale = 1.6f;

    // Recoil. The pattern only plays while you hold the trigger; nothing random touches it.
    std::vector<RecoilKick> recoil; // one kick per shot; the last one repeats if you run out
    float recoveryDelay = 0.15f;    // seconds after a shot before the view drifts back
    float recoveryRate = 9;         // per second; how fast it drifts back after that
    float patternReset = 0.3f;      // stop firing this long and the pattern starts again

    // Pellet guns fire several projectiles per shot in a fixed ring, the same every time,
    // so a close blast can be learned as well as a spray. damage is per pellet.
    int pellets = 1;
    // A power weapon is picked up, not carried: one magazine, no reload, dropped when empty.
    bool pickup = false;
    float pelletSpread = 0;  // degrees from the centre to the ring

    // Used by Exercise 2.
    float falloffStart = 1000, falloffEnd = 1000;  // metres
    float falloffMinimum = 1;                      // damage multiplier at falloffEnd

    float shotInterval() const { return 60.0f / roundsPerMinute; }
};

const std::vector<WeaponDef>& weapons();
inline constexpr int kLongshot = 3;  // the index of the power weapon in weapons()
inline constexpr int kBanana = 4;    // the melee weapon, which is not a gun and not in weapons()
inline constexpr int kWeaponSlots = 5;
// Any weapon a fighter can hold, the banana included.
const WeaponDef& weaponAt(int index);

// What a fighter brings to a round: two different guns from the first three. Everyone also
// has the banana, and can pick up the Longshot.
struct Loadout {
    int main = 0, secondary = 1;
    bool operator==(const Loadout&) const = default;
};

// The banana. Three hits from full health and shield, so it finishes fights, not starts them.
struct MeleeDef {
    float damage = 60;
    float range = 2.1f;       // metres from the eye to the nearest part of the target
    float halfAngle = 40;     // degrees either side of where you look
    float windup = 0.12f;     // seconds from the press to the hit
    float interval = 0.6f;    // seconds between swings
};
inline constexpr MeleeDef kMelee{};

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

// Where pellet `pellet` of a shot goes relative to the shot's aim, in degrees: pellet 0 in
// the middle, the rest evenly round a ring that is turned a little for the inner half.
RecoilKick pelletOffset(const WeaponDef& def, int pellet);

// Where shot `shotIndex` (0 = first) lands relative to the crosshair, in degrees, if you
// don't pull against the recoil: the sum of every kick before it. The first shot is at
// (0, 0). The game draws this as the pattern overlay, and the tests check that real
// sprays follow it exactly.
RecoilKick patternPoint(const WeaponDef& def, int shotIndex);

// On-paper time to kill: every `accuracy` fraction of shots lands on the body.
// The clock starts at the first shot, so one-shot kills take 0 seconds.
float theoreticalTtk(const WeaponDef& def, float hitPoints, float accuracy);

// EXERCISE 2. See docs/LEARNING_PATH.md.
float falloffMultiplier(const WeaponDef& def, float distance);

}  // namespace sim
