#pragma once
#include <array>
#include <vector>

#include "geometry.hpp"
#include "health.hpp"
#include "movement.hpp"
#include "weapon.hpp"

namespace sim {

// Every step advances the game by exactly this much, whatever the frame rate.
inline constexpr float kStep = 1.0f / 60.0f;

struct FighterStats {
    int shotsFired = 0, shotsHit = 0, headshots = 0, kills = 0, deaths = 0;
    float damageDealt = 0;
};

// A door that swings on a hinge. For collision it is one of three boxes: shut, or swung
// fully open to either side. Opening is instant for the rules and animated for the eye.
// Shots chip it, and enough damage breaks it off its hinges until the next round.
struct Door {
    Vec3 hinge;             // floor level, at the hinge edge, in the middle of the wall
    int along = 2;          // the axis the doorway spans: 0 = X, 2 = Z
    float width = 1.6f;     // signed: from the hinge towards the latch along `along`
    float height = 2.4f;
    float thickness = 0.12f;
    float maxHealth = 160;

    int open = 0;           // 0 shut, or +1 / -1: swung to that side
    float health = 160;
    float swing = 0;        // -1 to 1, follows `open` smoothly, for drawing
    float cooldown = 0;

    bool broken() const { return health <= 0; }
    int across() const { return along == 0 ? 2 : 0; }
    Box shutBox() const;
    Box openBox(int side) const;
    Box box() const { return open == 0 ? shutBox() : openBox(open); }
    Vec3 centre() const;
    void reset() { open = 0; health = maxHealth; swing = 0; cooldown = 0; }
};

// Where a fighter is and where they look. The game draws a mix of the last two steps, so
// motion is smooth on any monitor.
struct View {
    Vec3 position, eye;
    float height = Body::kStandHeight;
    float yaw = 0, pitch = 0, recoilYaw = 0, recoilPitch = 0;
};
View blend(const View& a, const View& b, float t);  // t = 0 gives a, 1 gives b

struct Fighter {
    int team = 0;
    Body body;
    View before;  // view() as it was one step ago
    Health health;
    float yaw = 0, pitch = 0;
    float recoilYaw = 0, recoilPitch = 0;  // added on top of aim, fades away
    float aim = 0;                         // 0 hip fire to 1 fully aimed down the sight
    std::array<WeaponState, kWeaponCount> guns;  // one per entry in weapons()
    // The inventory: one primary, one secondary, and the banana, always. The Longshot is a
    // primary while you hold it; your own waits in `stowedPrimary` and comes back after.
    int primary = kCarbine;
    int secondary = kPeashooter;
    int stowedPrimary = kCarbine;
    int lastGun = kPeashooter;         // what Q swaps back to
    int activeGun = kCarbine;
    float swapTimer = 0;               // above 0: hands busy, can't attack yet
    float sinceEquip = 1000;           // seconds since the weapon in hand was drawn
    int equippedFrom = -1;             // what was put away for it, or -1 at the start of a round
    int equips = 0, swings = 0;        // counts, so the game can notice a new one
    float sinceSwing = 1000;           // seconds since the last melee swing began
    bool swingLanded = true;           // this swing has already had its moment to hit
    bool useHeldBefore = false;
    FighterStats stats;

    const WeaponDef& weapon() const { return weaponAt(activeGun); }
    WeaponState& gun() { return guns[static_cast<std::size_t>(activeGun)]; }
    const WeaponState& gun() const { return guns[static_cast<std::size_t>(activeGun)]; }
    bool owns(int gun) const { return gun == primary || gun == secondary || gun == kBanana; }
    bool hasLongshot() const { return primary == kLongshot; }
    Vec3 viewDirection() const { return forwardFrom(yaw + recoilYaw, pitch + recoilPitch); }

    View view() const {
        return {body.position, body.eye(), body.visibleHeight(), yaw, pitch, recoilYaw, recoilPitch};
    }
    Box headBox() const;
    Box torsoBox() const;
};

// Being hit nudges your view up a little, so trading shots costs some aim: flinch. It fades
// away the same way recoil does. est.: no published figure for Apex's.
struct FlinchRules {
    float perDamage = 0.02f;   // degrees of kick for each point of damage taken
    float most = 1.5f;         // degrees, from one hit
};
inline constexpr FlinchRules kFlinch{};

// Coming back from the dead. Knocked out, you become a banana on the floor. A teammate picks it
// up, which takes their own banana out and both hands, and holds it in your team's spawn.
struct ReviveRules {
    float pickupSeconds = 0.5f;  // holding use beside it
    float reach = 1.7f;          // metres
    float holdSeconds = 3;       // standing in the spawn room with it
};
inline constexpr ReviveRules kRevive{};

// A knocked out fighter's banana.
struct Fallen {
    int owner = 0;
    Vec3 position, before;   // the underside, now and one step ago
    Vec3 velocity;
    float age = 0;           // seconds since the knock-out
    bool resting = false;    // it has stopped tumbling
    int picker = -1;         // who is picking it up, and for how long they have been at it
    float pickup = 0;
    int carrier = -1;        // who has it in their hands
    float held = 0;          // seconds held in the spawn room
};

struct Projectile {
    Vec3 position, previousPosition, velocity;
    int owner = 0;
    int weaponIndex = 0;
    const WeaponDef* weapon = nullptr;
    int pellet = 0;  // 0 for single-projectile guns and the centre pellet
    float travelled = 0, age = 0;
};

// Things that happened this step, so the game can show hit markers without the
// simulation knowing that hit markers exist.
struct HitEvent {
    int attacker = 0, victim = 0;
    Vec3 position;
    float damage = 0;
    bool headshot = false, killed = false;
    int weapon = 0;  // what hit them, which may no longer be in the attacker's hand
};

// A shot that hit the level, so the game can leave a mark where it landed. Shooting a
// wall is how players learn a spray pattern.
struct ImpactEvent {
    int owner = 0;
    Vec3 position;
};

class World {
public:
    explicit World(std::vector<Box> solids, std::uint64_t seed = 1);

    int addFighter(int team, Vec3 position, float yaw, int gun = 0);
    void respawn(int id, Vec3 position, float yaw);
    // Puts a full `gun` in its inventory slot, replacing what was there, and draws it.
    void give(int id, int gun);
    // Switches to a weapon the fighter owns. Takes kSwapSeconds before it can attack.
    void draw(Fighter& f, int gun);

    // commands[i] drives fighters[i].
    void step(const std::vector<Command>& commands);

    // Everything solid right now: the level plus doors that are shut or swung open.
    const std::vector<Box>& blockers() const;
    // True if no wall, ramp or door is in the way.
    bool canSee(Vec3 from, Vec3 to) const;
    // The door a fighter would open or close by pressing use, or -1.
    int doorInReach(int fighter) const;
    bool toggleDoor(int door, int fighter);
    void resetDoors();
    // Indexes into `fallen`, or -1: a teammate's banana this fighter could pick up from here,
    // and the one in their hands. To pick up, you must have your own banana out.
    int bananaInReach(int fighter) const;
    int carrying(int fighter) const;
    bool canPickUp(int fighter) const;
    const Fallen* fallenOf(int owner) const;  // null while they are alive

    std::vector<Box> solids;
    std::vector<Fighter> fighters;
    std::vector<Projectile> projectiles;
    std::vector<Fallen> fallen;  // one for each fighter who is out
    std::vector<Ramp> ramps;
    std::vector<Rope> ropes;
    std::vector<Door> doors;
    std::vector<HitEvent> hits;        // cleared at the start of each step
    std::vector<ImpactEvent> impacts;  // cleared at the start of each step
    MoveTuning tuning;

private:
    void updateFighter(int id, const Command& cmd);
    void fireShot(int id, bool ads);
    void updateMelee();
    void updateFallen();
    void tumble(Fallen& b) const;
    void updateProjectiles();
    bool advance(Projectile& p);  // false when the projectile is finished

    Rng rng_;
    mutable std::vector<Box> blockers_;
    mutable bool blockersDirty_ = true;
};

}  // namespace sim
