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

// Which inventory slot a weapon goes in. You carry one primary and one secondary, and the
// melee weapon always. The power weapon is a pickup that takes the primary's place.
enum class Slot { Primary, Secondary, Melee, Power };

// Everything that makes one gun different from another. It is plain data, so a new
// weapon is a new entry in weapons() and needs no new code.
struct WeaponDef {
    std::string name;
    Slot slot = Slot::Primary;
    float damage = 0;
    float headMultiplier = 1.5f;
    float roundsPerMinute = 600;
    int magazine = 30;
    float reloadSeconds = 2;
    // How fast you walk, sprint and crouch with it in your hands, against MoveTuning's speeds.
    float runSpeed = 1;
    float projectileSpeed = 300;    // m/s
    float projectileGravity = 9.8f; // m/s^2, how quickly shots drop

    // Accuracy. Aiming down sights is exact: every shot goes where the crosshair plus the
    // recoil pattern says, so the pattern is the same every time and can be learned.
    // Hip fire adds a random cone on top, as it does in most shooters.
    float hipSpread = 2;            // degrees, half-angle of the cone
    float adsSpread = 0;            // keep at 0 for a fully learnable spray
    float firstShotHipScale = 0.5f; // the first hip-fire shot of a burst is tighter
    float airborneSpreadScale = 1.6f;
    // Seconds to bring the sight up to the eye. On the way, the hip-fire cone shrinks to
    // adsSpread, as it does in Apex Legends: a shot taken half way up is half way accurate.
    float adsSeconds = 0.22f;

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

    // A semi-automatic gun fires once per pull of the trigger: hold it and nothing more
    // happens. A pull made a moment before the gun is ready still counts.
    bool semiAuto = false;
    // Melee never fires a projectile: World::updateMelee swings it, using kMelee below.
    bool melee = false;
    // Extra spread in degrees for every m/s you are moving on the ground, aimed or not.
    // It makes a gun accurate only while you stand still.
    float moveSpread = 0;

    // Damage by distance: all of it up to falloffStart, falloffMinimum of it from falloffEnd
    // on, and a straight line between. In metres; set with falloff() in weapon.cpp.
    float falloffStart = 1000, falloffEnd = 1000;
    float falloffMinimum = 1;

    float shotInterval() const { return 60.0f / roundsPerMinute; }
};

// The long side of Bananaworks in metres. Falloff distances are written as shares of it, so
// they still fit if the arena changes size. A test checks it against the map.
inline constexpr float kArenaLength = 76;

const std::vector<WeaponDef>& weapons();
// weapons()[index], without the cast at every use.
const WeaponDef& weaponAt(int index);
// Indexes into weapons().
inline constexpr int kCarbine = 0, kSmg = 1, kScattergun = 2;  // primaries
inline constexpr int kLongshot = 3;                             // the power weapon
inline constexpr int kPeashooter = 4, kSawnOff = 5, kHandCannon = 6;  // secondaries
inline constexpr int kBanana = 7;                               // melee
inline constexpr int kWeaponCount = 8;
inline constexpr int kNoGun = -1;                               // nothing chosen

// The banana. Three hits from full health, so it finishes fights, not starts them.
struct MeleeDef {
    float damage = 60;
    float range = 2.1f;       // metres from the eye to the nearest part of the target
    float halfAngle = 40;     // degrees either side of where you look
    float windup = 0.12f;     // seconds from the press to the hit
    float interval = 0.6f;    // seconds between swings
    float doorDamage = 1000;  // far more than a door has, so one swing breaks it
};
inline constexpr MeleeDef kMelee{};

struct WeaponState {
    int ammo = 0;
    float cooldown = 0;      // seconds until the next shot is allowed
    float reloadTimer = 0;   // above 0 while reloading
    int burstIndex = 0;      // position in the recoil pattern
    float sinceShot = 1000;
    bool triggerHeld = false;   // the trigger was down last step (for semi-automatics)
    float pullPending = 0;      // seconds a fresh pull waits for the gun to be ready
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

// What a shot that has flown `distance` metres keeps of its damage, from falloffMinimum to 1.
float falloffMultiplier(const WeaponDef& def, float distance);

}  // namespace sim
