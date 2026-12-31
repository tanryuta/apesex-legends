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

struct Fighter {
    int team = 0;
    Body body;
    Vec3 previousPosition;  // lets the renderer draw between two steps
    Health health;
    float yaw = 0, pitch = 0;
    float recoilYaw = 0, recoilPitch = 0;  // added on top of aim, fades away
    std::array<WeaponState, 2> guns;
    int activeGun = 0;
    float swapTimer = 0;
    FighterStats stats;

    const WeaponDef& weapon() const { return weapons()[static_cast<std::size_t>(activeGun)]; }
    WeaponState& gun() { return guns[static_cast<std::size_t>(activeGun)]; }
    const WeaponState& gun() const { return guns[static_cast<std::size_t>(activeGun)]; }
    Vec3 viewDirection() const { return forwardFrom(yaw + recoilYaw, pitch + recoilPitch); }

    Box headBox() const;
    Box torsoBox() const;
};

struct Projectile {
    Vec3 position, previousPosition, velocity;
    int owner = 0;
    const WeaponDef* weapon = nullptr;
    float travelled = 0, age = 0;
};

// Things that happened this step, so the game can show hit markers without the
// simulation knowing that hit markers exist.
struct HitEvent {
    int attacker = 0, victim = 0;
    Vec3 position;
    float damage = 0;
    bool headshot = false, killed = false;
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

    // commands[i] drives fighters[i].
    void step(const std::vector<Command>& commands);

    std::vector<Box> solids;
    std::vector<Fighter> fighters;
    std::vector<Projectile> projectiles;
    std::vector<Ramp> ramps;
    std::vector<HitEvent> hits;        // cleared at the start of each step
    std::vector<ImpactEvent> impacts;  // cleared at the start of each step
    MoveTuning tuning;

private:
    void updateFighter(int id, const Command& cmd);
    void fireShot(int id, bool ads);
    void updateProjectiles();
    bool advance(Projectile& p);  // false when the projectile is finished

    Rng rng_;
};

}  // namespace sim
