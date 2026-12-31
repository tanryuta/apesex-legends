#include "world.hpp"

#include <algorithm>
#include <cassert>
#include <utility>

namespace sim {
namespace {
constexpr float kHeadHeight = 0.32f;
constexpr float kHeadWidth = 0.32f;
constexpr float kSwapSeconds = 0.4f;
constexpr float kProjectileLifetime = 3.0f;
}  // namespace

Box Fighter::headBox() const {
    return boxAt(body.position + Vec3{0, body.height() - kHeadHeight, 0}, kHeadWidth, kHeadHeight,
                 kHeadWidth);
}
Box Fighter::torsoBox() const {
    return boxAt(body.position, 0.7f, body.height() - kHeadHeight, 0.7f);
}

World::World(std::vector<Box> s, std::uint64_t seed) : solids(std::move(s)), rng_(seed) {}

int World::addFighter(int team, Vec3 position, float yaw, int gun) {
    Fighter f;
    f.team = team;
    f.activeGun = gun;
    fighters.push_back(f);
    const int id = static_cast<int>(fighters.size()) - 1;
    respawn(id, position, yaw);
    return id;
}

void World::respawn(int id, Vec3 position, float yaw) {
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    f.body = Body{};
    f.body.position = f.previousPosition = position;
    f.health = Health{};
    f.yaw = yaw;
    f.pitch = f.recoilYaw = f.recoilPitch = f.swapTimer = 0;
    for (std::size_t i = 0; i < f.guns.size(); ++i) {
        f.guns[i] = WeaponState{};
        f.guns[i].ammo = weapons()[i].magazine;
    }
}

void World::step(const std::vector<Command>& commands) {
    assert(commands.size() == fighters.size());
    hits.clear();
    impacts.clear();
    // Everyone moves and shoots before any projectile lands, so being first in the
    // list gives no advantage. The balance simulator depends on this.
    for (std::size_t i = 0; i < fighters.size(); ++i)
        updateFighter(static_cast<int>(i), commands[i]);
    updateProjectiles();
}

void World::updateFighter(int id, const Command& cmd) {
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    f.previousPosition = f.body.position;
    if (!f.health.alive()) return;

    f.yaw = wrapAngle(cmd.yaw);
    f.pitch = std::clamp(cmd.pitch, radians(-89), radians(89));
    updateMovement(f.body, cmd, solids, ramps, tuning, kStep);
    updateShieldRecharge(f.health, kStep);

    if (cmd.selectWeapon >= 0 && cmd.selectWeapon < static_cast<int>(f.guns.size()) &&
        cmd.selectWeapon != f.activeGun) {
        f.gun().reloadTimer = 0;  // putting a gun away cancels its reload
        f.activeGun = cmd.selectWeapon;
        f.swapTimer = kSwapSeconds;
    }
    f.swapTimer = std::max(0.0f, f.swapTimer - kStep);

    // Recoil only drifts back once you stop shooting. While the trigger is held nothing
    // pulls the view back, so the n-th shot of a spray always lands at the same place
    // relative to where you aimed (see patternPoint).
    if (f.gun().sinceShot > f.weapon().recoveryDelay) {
        const float keep = std::exp(-f.weapon().recoveryRate * kStep);
        f.recoilYaw *= keep;
        f.recoilPitch *= keep;
    }

    // No shooting with your hands on a ledge.
    const TriggerInput trigger{cmd.fire && f.swapTimer <= 0 && !f.body.mantling, cmd.reload};
    const int shots = updateWeapon(f.gun(), f.weapon(), trigger, kStep);
    for (int i = 0; i < shots; ++i) fireShot(id, cmd.ads);
}

void World::fireShot(int id, bool ads) {
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    const WeaponDef& def = f.weapon();

    // Hip fire is a random cone: tighter for the first shot of a burst, wider in the air.
    // sqrt() spreads shots evenly over the circle; without it they bunch in the middle.
    float spread = ads ? def.adsSpread : def.hipSpread;
    if (!ads && f.gun().burstIndex == 0) spread *= def.firstShotHipScale;
    if (!f.body.grounded) spread *= def.airborneSpreadScale;
    const float radius = radians(spread) * std::sqrt(rng_.unit());
    const float angle = rng_.range(0, 2 * kPi);

    Projectile p;
    p.position = p.previousPosition = f.body.eye();
    p.velocity = forwardFrom(f.yaw + f.recoilYaw + radius * std::cos(angle),
                             f.pitch + f.recoilPitch + radius * std::sin(angle)) *
                 def.projectileSpeed;
    p.owner = id;
    p.weapon = &def;
    projectiles.push_back(p);

    const RecoilKick kick = recoilForShot(def, f.gun().burstIndex++);
    f.recoilPitch += radians(kick.pitch);
    f.recoilYaw += radians(kick.yaw);
    ++f.stats.shotsFired;
}

void World::updateProjectiles() {
    projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(),
                                     [this](Projectile& p) { return !advance(p); }),
                      projectiles.end());
}

bool World::advance(Projectile& p) {
    p.previousPosition = p.position;
    p.velocity.y -= p.weapon->projectileGravity * kStep;
    const Vec3 next = p.position + p.velocity * kStep;

    // A shot covers about 5 m per step. Checking only its end point would let it pass
    // straight through a person, so test the whole segment and keep the nearest hit.
    float nearest = 2.0f;
    int victim = -1;
    bool headshot = false;
    for (const Box& s : solids)
        if (const auto t = segmentHit(p.position, next, s); t && *t < nearest) nearest = *t;
    for (const Ramp& r : ramps)
        if (const auto t = segmentHit(p.position, next, r); t && *t < nearest) nearest = *t;
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        const Fighter& f = fighters[i];
        if (!f.health.alive() || f.team == fighters[static_cast<std::size_t>(p.owner)].team) continue;
        for (const bool head : {true, false}) {
            const auto t = segmentHit(p.position, next, head ? f.headBox() : f.torsoBox());
            if (t && *t < nearest) {
                nearest = *t;
                victim = static_cast<int>(i);
                headshot = head;
            }
        }
    }

    const float distance = length(next - p.position);
    if (nearest <= 1.0f) {
        if (victim >= 0) {
            Fighter& target = fighters[static_cast<std::size_t>(victim)];
            FighterStats& attacker = fighters[static_cast<std::size_t>(p.owner)].stats;
            float damage = p.weapon->damage * (headshot ? p.weapon->headMultiplier : 1.0f) *
                           falloffMultiplier(*p.weapon, p.travelled + distance * nearest);
            damage = applyDamage(target.health, damage);
            const bool killed = !target.health.alive();
            attacker.damageDealt += damage;
            ++attacker.shotsHit;
            attacker.headshots += headshot ? 1 : 0;
            attacker.kills += killed ? 1 : 0;
            target.stats.deaths += killed ? 1 : 0;
            hits.push_back({p.owner, victim, lerp(p.position, next, nearest), damage, headshot, killed});
        } else {
            impacts.push_back({p.owner, lerp(p.position, next, nearest)});
        }
        return false;
    }
    p.position = next;
    p.travelled += distance;
    p.age += kStep;
    return p.age < kProjectileLifetime;
}

}  // namespace sim
