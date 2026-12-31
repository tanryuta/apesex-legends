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

Box Door::shutBox() const {
    const float a0 = along == 0 ? hinge.x : hinge.z, a1 = a0 + width;
    const float c = along == 0 ? hinge.z : hinge.x;
    const float alo = std::min(a0, a1), ahi = std::max(a0, a1);
    if (along == 0) return {{alo, hinge.y, c - thickness / 2}, {ahi, hinge.y + height, c + thickness / 2}};
    return {{c - thickness / 2, hinge.y, alo}, {c + thickness / 2, hinge.y + height, ahi}};
}

Box Door::openBox(int side) const {
    // Swung 90 degrees: thin along the doorway, a door's width across it.
    const float a0 = along == 0 ? hinge.x : hinge.z;
    const float a1 = a0 + (width > 0 ? thickness : -thickness);
    const float c0 = along == 0 ? hinge.z : hinge.x;
    const float c1 = c0 + static_cast<float>(side) * std::fabs(width);
    const float alo = std::min(a0, a1), ahi = std::max(a0, a1);
    const float clo = std::min(c0, c1), chi = std::max(c0, c1);
    if (along == 0) return {{alo, hinge.y, clo}, {ahi, hinge.y + height, chi}};
    return {{clo, hinge.y, alo}, {chi, hinge.y + height, ahi}};
}

Vec3 Door::centre() const {
    const Box b = shutBox();
    return (b.min + b.max) * 0.5f;
}

World::World(std::vector<Box> s, std::uint64_t seed) : solids(std::move(s)), rng_(seed) {}

const std::vector<Box>& World::blockers() const {
    if (doors.empty()) return solids;
    if (blockersDirty_) {
        blockers_ = solids;
        for (const Door& d : doors)
            if (!d.broken()) blockers_.push_back(d.box());
        blockersDirty_ = false;
    }
    return blockers_;
}

bool World::canSee(Vec3 from, Vec3 to) const {
    if (!lineOfSight(solids, ramps, from, to)) return false;
    for (const Door& d : doors)
        if (!d.broken() && segmentHit(from, to, d.box())) return false;
    return true;
}

int World::doorInReach(int id) const {
    const Fighter& f = fighters[static_cast<std::size_t>(id)];
    const Vec3 eye = f.body.eye(), look = normalize(horizontal(f.viewDirection()));
    int best = -1;
    float bestDistance = 2.0f;
    for (std::size_t i = 0; i < doors.size(); ++i) {
        const Door& d = doors[i];
        if (d.broken()) continue;
        const Vec3 to = d.centre() - eye;
        const float distance = length(horizontal(to));
        if (std::fabs(to.y) > 1.8f || distance > bestDistance) continue;
        if (distance > 0.6f && dot(normalize(horizontal(to)), look) < 0.2f) continue;
        best = static_cast<int>(i);
        bestDistance = distance;
    }
    return best;
}

bool World::toggleDoor(int index, int id) {
    Door& d = doors[static_cast<std::size_t>(index)];
    if (d.broken() || d.cooldown > 0) return false;
    const auto hitsSomeone = [&](const Box& box) {
        for (const Fighter& f : fighters)
            if (f.health.alive() && overlaps(box, f.body.bounds())) return true;
        return false;
    };
    if (d.open != 0) {
        if (hitsSomeone(d.shutBox())) return false;
        d.open = 0;
    } else {
        // Swing away from whoever opens it, or the other way if someone is standing there.
        const Fighter& f = fighters[static_cast<std::size_t>(id)];
        const float mine = d.across() == 0 ? f.body.position.x - d.hinge.x : f.body.position.z - d.hinge.z;
        int side = mine >= 0 ? -1 : 1;
        if (hitsSomeone(d.openBox(side))) side = -side;
        if (hitsSomeone(d.openBox(side))) return false;
        d.open = side;
    }
    d.cooldown = 0.3f;
    blockersDirty_ = true;
    return true;
}

void World::resetDoors() {
    for (Door& d : doors) d.reset();
    blockersDirty_ = true;
}

void Fighter::equip(int gun) {
    const Slot slot = weapons()[static_cast<std::size_t>(gun)].slot;
    if (slot == Slot::Primary) primary = gun;
    if (slot == Slot::Secondary) secondary = gun;
    guns[static_cast<std::size_t>(gun)] = WeaponState{};
    guns[static_cast<std::size_t>(gun)].ammo = weapons()[static_cast<std::size_t>(gun)].magazine;
    if (gun != activeGun) {
        lastGun = activeGun;
        activeGun = gun;
        swapTimer = kSwapSeconds;
    }
}

int World::addFighter(int team, Vec3 position, float yaw, int gun) {
    Fighter f;
    f.team = team;
    if (gun != kLongshot) f.equip(gun);
    fighters.push_back(f);
    const int id = static_cast<int>(fighters.size()) - 1;
    respawn(id, position, yaw);
    Fighter& added = fighters.back();
    if (gun == kLongshot) added.carryingLongshot = true;  // for tests: start already holding it
    added.activeGun = gun;
    added.lastGun = gun == added.secondary ? added.bestGun() : added.secondary;
    if (added.lastGun == gun) added.lastGun = kClub;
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
    // Nobody comes back holding the power weapon, and you come back holding your best gun.
    f.carryingLongshot = false;
    f.activeGun = f.bestGun();
    f.lastGun = f.activeGun == f.secondary ? kClub : f.secondary;
}

void World::step(const std::vector<Command>& commands) {
    assert(commands.size() == fighters.size());
    hits.clear();
    impacts.clear();
    for (Door& d : doors) {
        d.cooldown = std::max(0.0f, d.cooldown - kStep);
        const auto target = static_cast<float>(d.open);
        d.swing += std::clamp(target - d.swing, -7 * kStep, 7 * kStep);
    }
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
    // Use opens a door if one is in reach; otherwise it is left for grabbing ropes.
    Command move = cmd;
    if (cmd.use && !f.useHeldBefore) {
        const int door = doorInReach(id);
        if (door >= 0) {
            toggleDoor(door, id);
            move.use = false;
        }
    }
    f.useHeldBefore = cmd.use;
    updateMovement(f.body, move, blockers(), ramps, ropes, tuning, kStep);
    updateHealthRegen(f.health, kStep);

    if (cmd.selectWeapon >= 0 && cmd.selectWeapon < static_cast<int>(f.guns.size()) &&
        cmd.selectWeapon != f.activeGun && f.owns(cmd.selectWeapon)) {
        f.gun().reloadTimer = 0;  // putting a gun away cancels its reload
        f.lastGun = f.activeGun;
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
    // A power weapon is thrown away when it runs dry.
    if (f.weapon().pickup && f.gun().ammo == 0) {
        f.gun().reloadTimer = 0;
        f.carryingLongshot = false;
        f.activeGun = f.owns(f.lastGun) && f.lastGun != kLongshot ? f.lastGun : f.bestGun();
        f.lastGun = f.activeGun == f.secondary ? f.bestGun() : f.secondary;
        if (f.lastGun == f.activeGun) f.lastGun = kClub;
        f.swapTimer = kSwapSeconds;
    }
}

void World::giveLongshot(int id) {
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    f.carryingLongshot = true;
    f.guns[static_cast<std::size_t>(kLongshot)] = WeaponState{};
    f.guns[static_cast<std::size_t>(kLongshot)].ammo = weapons()[static_cast<std::size_t>(kLongshot)].magazine;
    if (f.activeGun != kLongshot) {
        f.gun().reloadTimer = 0;
        f.lastGun = f.activeGun;
        f.activeGun = kLongshot;
        f.swapTimer = kSwapSeconds;
    }
}

void World::fireShot(int id, bool ads) {
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    const WeaponDef& def = f.weapon();

    // Hip fire is a random cone: tighter for the first shot of a burst, wider in the air.
    // sqrt() spreads shots evenly over the circle; without it they bunch in the middle.
    float spread = ads ? def.adsSpread : def.hipSpread;
    if (!ads && f.gun().burstIndex == 0) spread *= def.firstShotHipScale;
    if (!f.body.grounded) spread *= def.airborneSpreadScale;
    if (f.body.grounded) spread += def.moveSpread * length(horizontal(f.body.velocity));
    const float radius = radians(spread) * std::sqrt(rng_.unit());
    const float angle = rng_.range(0, 2 * kPi);

    for (int pellet = 0; pellet < def.pellets; ++pellet) {
        const RecoilKick offset = pelletOffset(def, pellet);
        Projectile p;
        p.position = p.previousPosition = f.body.eye();
        p.velocity = forwardFrom(f.yaw + f.recoilYaw + radius * std::cos(angle) + radians(offset.yaw),
                                 f.pitch + f.recoilPitch + radius * std::sin(angle) + radians(offset.pitch)) *
                     def.projectileSpeed;
        p.owner = id;
        p.weapon = &def;
        p.pellet = pellet;
        projectiles.push_back(p);
    }

    const RecoilKick kick = recoilForShot(def, f.gun().burstIndex++);
    f.recoilPitch += radians(kick.pitch);
    f.recoilYaw += radians(kick.yaw);
    f.stats.shotsFired += def.pellets;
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
    int door = -1;
    for (std::size_t i = 0; i < doors.size(); ++i)
        if (!doors[i].broken())
            if (const auto t = segmentHit(p.position, next, doors[i].box()); t && *t < nearest) {
                nearest = *t;
                door = static_cast<int>(i);
            }
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        const Fighter& f = fighters[i];
        if (!f.health.alive() || f.team == fighters[static_cast<std::size_t>(p.owner)].team) continue;
        for (const bool head : {true, false}) {
            const auto t = segmentHit(p.position, next, head ? f.headBox() : f.torsoBox());
            if (t && *t < nearest) {
                nearest = *t;
                victim = static_cast<int>(i);
                headshot = head;
                door = -1;
            }
        }
    }

    const float distance = length(next - p.position);
    // A swing reaches only so far: a hit beyond the end of its reach is a miss.
    const float reach = p.weapon->range > 0 ? (p.weapon->range - p.travelled) / std::max(distance, 1e-6f) : 2.0f;
    if (nearest > reach) {
        if (reach <= 1.0f) return false;
        nearest = 2.0f;
    }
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
            if (door >= 0) {
                Door& d = doors[static_cast<std::size_t>(door)];
                d.health -= p.weapon->damage;
                if (d.broken()) blockersDirty_ = true;
            }
        }
        return false;
    }
    p.position = next;
    p.travelled += distance;
    p.age += kStep;
    return p.age < kProjectileLifetime;
}

}  // namespace sim
