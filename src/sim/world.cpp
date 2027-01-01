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

View blend(const View& a, const View& b, float t) {
    const auto mix = [t](float x, float y) { return x + (y - x) * t; };
    return {lerp(a.position, b.position, t),        lerp(a.eye, b.eye, t),
            mix(a.height, b.height),                a.yaw + wrapAngle(b.yaw - a.yaw) * t,
            mix(a.pitch, b.pitch),                  mix(a.recoilYaw, b.recoilYaw),
            mix(a.recoilPitch, b.recoilPitch)};
}

Box Fighter::headBox() const {
    return boxAt(body.position + Vec3{0, body.visibleHeight() - kHeadHeight, 0}, kHeadWidth, kHeadHeight,
                 kHeadWidth);
}
Box Fighter::torsoBox() const {
    return boxAt(body.position, 0.7f, body.visibleHeight() - kHeadHeight, 0.7f);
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

namespace {
// Q must never point at something that is no longer carried.
void forgetLostGun(Fighter& f) {
    if (!f.owns(f.lastGun) || f.lastGun == f.activeGun) f.lastGun = f.activeGun == f.secondary ? f.primary : f.secondary;
}
}  // namespace

void World::give(int id, int gun) {
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    const Slot slot = weaponAt(gun).slot;
    if (slot == Slot::Primary) f.primary = f.stowedPrimary = gun;
    if (slot == Slot::Secondary) f.secondary = gun;
    if (slot == Slot::Power) f.primary = gun;
    WeaponState& state = f.guns[static_cast<std::size_t>(gun)];
    state = WeaponState{};
    state.ammo = weaponAt(gun).magazine;
    if (gun != f.activeGun) draw(f, gun);
    forgetLostGun(f);
}

void World::draw(Fighter& f, int gun) {
    f.gun().reloadTimer = 0;  // putting a gun away cancels its reload
    f.equippedFrom = f.lastGun = f.activeGun;
    f.activeGun = gun;
    f.swapTimer = kSwapSeconds;
    f.sinceEquip = 0;
    f.sinceSwing = 1000;
    f.swingLanded = true;
    ++f.equips;
}

int World::addFighter(int team, Vec3 position, float yaw, int gun) {
    Fighter f;
    f.team = team;
    fighters.push_back(f);
    const int id = static_cast<int>(fighters.size()) - 1;
    const Slot slot = weaponAt(gun).slot;
    if (slot == Slot::Primary) fighters.back().primary = fighters.back().stowedPrimary = gun;
    if (slot == Slot::Secondary) fighters.back().secondary = gun;
    respawn(id, position, yaw);
    // Asked for something that isn't what a round starts with: hold it from the first step.
    if (slot == Slot::Power) give(id, gun);
    fighters.back().activeGun = gun;
    fighters.back().swapTimer = 0;
    return id;
}

void World::respawn(int id, Vec3 position, float yaw) {
    std::erase_if(fallen, [id](const Fallen& b) { return b.owner == id; });
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    f.body = Body{};
    f.body.position = position;
    f.health = Health{};
    f.yaw = yaw;
    f.pitch = f.recoilYaw = f.recoilPitch = f.swapTimer = 0;
    for (std::size_t i = 0; i < f.guns.size(); ++i) {
        f.guns[i] = WeaponState{};
        f.guns[i].ammo = weaponAt(static_cast<int>(i)).magazine;
    }
    // Nobody comes back holding the power weapon.
    f.activeGun = f.primary = f.stowedPrimary;
    f.lastGun = f.secondary;
    f.equippedFrom = -1;
    f.aim = 0;
    f.sinceEquip = 0;
    f.sinceSwing = 1000;
    f.swingLanded = true;
    ++f.equips;
    f.before = f.view();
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
    updateMelee();
    updateProjectiles();
    updateFallen();
}

int World::bananaInReach(int id) const {
    const Fighter& f = fighters[static_cast<std::size_t>(id)];
    int best = -1;
    float nearest = kRevive.reach;
    for (std::size_t i = 0; i < fallen.size(); ++i) {
        const Fallen& b = fallen[i];
        const Vec3 to = b.position - f.body.position;
        const float distance = length(horizontal(to));
        if (b.carrier >= 0 || fighters[static_cast<std::size_t>(b.owner)].team != f.team || b.owner == id) continue;
        if (distance > nearest || std::fabs(to.y) > 1.6f || !canSee(f.body.eye(), b.position + Vec3{0, 0.15f, 0})) continue;
        nearest = distance;
        best = static_cast<int>(i);
    }
    return best;
}

int World::carrying(int id) const {
    for (std::size_t i = 0; i < fallen.size(); ++i)
        if (fallen[i].carrier == id) return static_cast<int>(i);
    return -1;
}

bool World::canPickUp(int id) const {
    const Fighter& f = fighters[static_cast<std::size_t>(id)];
    return f.health.alive() && f.weapon().melee && f.swapTimer <= 0 && carrying(id) < 0;
}

const Fallen* World::fallenOf(int owner) const {
    for (const Fallen& b : fallen)
        if (b.owner == owner) return &b;
    return nullptr;
}

// Thrown, bounced and slid to a stop, one axis at a time like a body.
void World::tumble(Fallen& b) const {
    constexpr float kBounce = 0.38f, kSize = 0.34f, kHeight = 0.18f;
    b.velocity.y -= tuning.gravity * kStep;
    bool floor = false;
    for (float Vec3::*axis : {&Vec3::x, &Vec3::z, &Vec3::y}) {
        const float from = b.position.*axis;
        b.position.*axis += b.velocity.*axis * kStep;
        for (const Box& s : solids) {
            if (!overlaps(boxAt(b.position, kSize, kHeight, kSize), s)) continue;
            const bool landing = axis == &Vec3::y && b.velocity.y < 0;
            b.position.*axis = landing ? s.max.y + 0.001f : from;
            b.velocity.*axis *= -kBounce;
            floor = floor || landing;
        }
    }
    for (const Ramp& r : ramps) {
        if (!r.inside(b.position) || b.position.y > r.surfaceAt(b.position) || b.position.y < r.min.y - 0.01f) continue;
        b.position.y = r.surfaceAt(b.position);
        b.velocity.y = std::fabs(b.velocity.y) * kBounce;
        floor = true;
    }
    if (!floor) return;
    b.velocity.x *= 0.72f;
    b.velocity.z *= 0.72f;
    if (b.velocity.y < 0.9f && length(horizontal(b.velocity)) < 0.4f) {
        b.velocity = {};
        b.resting = true;
    }
}

void World::updateFallen() {
    // Anyone newly out becomes a banana, thrown the way the blow was going.
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        const int id = static_cast<int>(i);
        const Fighter& f = fighters[i];
        if (f.health.alive() || fallenOf(id)) continue;
        Fallen b;
        b.owner = id;
        b.position = b.before = f.body.position + Vec3{0, 0.6f, 0};
        b.velocity = horizontal(f.body.velocity) * 0.5f + Vec3{0, 3.4f, 0};
        for (const HitEvent& hit : hits)
            if (hit.killed && hit.victim == id)
                b.velocity += normalize(horizontal(f.body.position - fighters[static_cast<std::size_t>(hit.attacker)].body.position)) * 2.0f;
        fallen.push_back(b);
    }

    for (Fallen& b : fallen) {
        b.before = b.position;
        b.age += kStep;
        if (b.carrier >= 0) {
            const Fighter& c = fighters[static_cast<std::size_t>(b.carrier)];
            b.position = c.body.position + Vec3{0, 0.9f, 0};
            if (c.health.alive() && c.weapon().melee) continue;
            // Dropped: they were knocked out, or reached for a gun.
            b.carrier = -1;
            b.held = 0;
            b.resting = false;
            b.velocity = horizontal(c.body.velocity) * 0.5f + Vec3{0, 2, 0};
        }
        if (!b.resting) tumble(b);
    }

    // Picking up. Everyone who is holding use beside a banana is found first, and the closest
    // gets it, so the order of the fighters makes no difference.
    std::vector<int> wants(fighters.size(), -1);
    for (std::size_t i = 0; i < fighters.size(); ++i)
        if (fighters[i].useHeldBefore && canPickUp(static_cast<int>(i))) wants[i] = bananaInReach(static_cast<int>(i));
    for (std::size_t k = 0; k < fallen.size(); ++k) {
        Fallen& b = fallen[k];
        int picker = -1;
        float nearest = 1e9f;
        for (std::size_t i = 0; i < fighters.size(); ++i) {
            if (wants[i] != static_cast<int>(k)) continue;
            const float distance = static_cast<int>(i) == b.picker ? 0 : length(fighters[i].body.position - b.position);
            if (distance >= nearest) continue;
            nearest = distance;
            picker = static_cast<int>(i);
        }
        b.pickup = picker >= 0 && picker == b.picker ? b.pickup + kStep : 0;
        b.picker = picker;
        if (picker < 0 || b.pickup < kRevive.pickupSeconds) continue;
        b.carrier = picker;
        b.picker = -1;
        b.pickup = b.held = 0;
    }
}

// Swings land after everyone has moved, and all at once, so two fighters can trade blows
// and being first in the list is no advantage.
void World::updateMelee() {
    std::vector<std::pair<int, int>> landed;  // attacker, victim
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        Fighter& f = fighters[i];
        if (!f.health.alive() || f.swingLanded || f.sinceSwing < kMelee.windup) continue;
        f.swingLanded = true;
        const Vec3 eye = f.body.eye(), look = f.viewDirection();
        int victim = -1;
        float nearest = kMelee.range;
        for (std::size_t j = 0; j < fighters.size(); ++j) {
            const Fighter& other = fighters[j];
            if (other.team == f.team || !other.health.alive()) continue;
            const Box b = other.body.bounds();
            const Vec3 closest{std::clamp(eye.x, b.min.x, b.max.x), std::clamp(eye.y, b.min.y, b.max.y),
                               std::clamp(eye.z, b.min.z, b.max.z)};
            const float distance = length(closest - eye);
            const Vec3 middle = (b.min + b.max) * 0.5f;
            const Vec3 towards = normalize(Vec3{middle.x, closest.y, middle.z} - eye);
            if (distance > nearest || dot(towards, look) < std::cos(radians(kMelee.halfAngle))) continue;
            if (!canSee(eye, {middle.x, closest.y, middle.z})) continue;
            nearest = distance;
            victim = static_cast<int>(j);
        }
        if (victim >= 0) {
            landed.push_back({static_cast<int>(i), victim});
            continue;
        }
        // Nobody there: the nearest door you are looking at takes the blow.
        Door* target = nullptr;
        float along = 1;
        for (Door& d : doors)
            if (const auto t = segmentHit(eye, eye + look * kMelee.range, d.box()); t && !d.broken() && *t < along) {
                along = *t;
                target = &d;
            }
        if (target && lineOfSight(solids, ramps, eye, eye + look * (kMelee.range * along))) {
            target->health -= kMelee.doorDamage;
            if (target->broken()) blockersDirty_ = true;
        }
    }
    for (const auto& [attacker, victim] : landed) {
        Fighter& target = fighters[static_cast<std::size_t>(victim)];
        FighterStats& stats = fighters[static_cast<std::size_t>(attacker)].stats;
        const float damage = applyDamage(target.health, kMelee.damage);
        if (damage <= 0) continue;  // someone else's swing got there first
        target.recoilPitch += radians(std::min(kFlinch.most, damage * kFlinch.perDamage));
        const bool killed = !target.health.alive();
        stats.damageDealt += damage;
        stats.kills += killed ? 1 : 0;
        target.stats.deaths += killed ? 1 : 0;
        hits.push_back({attacker, victim, target.body.position + Vec3{0, 1.2f, 0}, damage, false, killed, kBanana});
    }
}

void World::updateFighter(int id, const Command& cmd) {
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    f.before = f.view();
    if (!f.health.alive()) return;

    f.yaw = wrapAngle(cmd.yaw);
    f.pitch = std::clamp(cmd.pitch, radians(-89), radians(89));
    // Use opens a door if one is in reach; otherwise it is left for grabbing ropes.
    Command move = cmd;
    if (cmd.use && canPickUp(id) && bananaInReach(id) >= 0) {
        move.use = false;  // a teammate comes before a door
    } else if (cmd.use && !f.useHeldBefore) {
        const int door = doorInReach(id);
        if (door >= 0) {
            toggleDoor(door, id);
            move.use = false;
        }
    }
    f.useHeldBefore = cmd.use;
    // A light weapon only makes you faster once it is in your hands; a heavy one slows you as
    // soon as you reach for it. So flicking between weapons gains nothing.
    f.body.speedScale = f.weapon().runSpeed;
    if (f.swapTimer > 0 && f.equippedFrom >= 0)
        f.body.speedScale = std::min(f.body.speedScale, weaponAt(f.equippedFrom).runSpeed);
    updateMovement(f.body, move, blockers(), ramps, ropes, tuning, kStep);
    updateHealthRegen(f.health, kStep);

    f.sinceEquip += kStep;
    f.sinceSwing += kStep;
    if (cmd.selectWeapon >= 0 && cmd.selectWeapon != f.activeGun && f.owns(cmd.selectWeapon)) draw(f, cmd.selectWeapon);
    f.swapTimer = std::max(0.0f, f.swapTimer - kStep);
    // Raising the sight takes the weapon's adsSeconds; lowering it, two thirds of that.
    const bool raising = cmd.ads && !f.weapon().melee && f.swapTimer <= 0 && !f.body.mantling;
    const float rate = kStep / std::max(0.01f, f.weapon().adsSeconds);
    f.aim = std::clamp(f.aim + (raising ? rate : -1.5f * rate), 0.0f, 1.0f);

    // Recoil only drifts back once you stop shooting. While the trigger is held nothing
    // pulls the view back, so the n-th shot of a spray always lands at the same place
    // relative to where you aimed (see patternPoint).
    if (f.gun().sinceShot > f.weapon().recoveryDelay) {
        const float keep = std::exp(-f.weapon().recoveryRate * kStep);
        f.recoilYaw *= keep;
        f.recoilPitch *= keep;
    }

    if (f.weapon().melee) {
        if (cmd.fire && f.swapTimer <= 0 && !f.body.mantling && f.sinceSwing >= kMelee.interval) {
            f.sinceSwing = 0;
            f.swingLanded = false;
            f.health.guard = 0;  // attacking gives up a respawn guard
            ++f.swings;
        }
        return;
    }

    // No shooting with your hands on a ledge.
    const TriggerInput trigger{cmd.fire && f.swapTimer <= 0 && !f.body.mantling, cmd.reload};
    const int shots = updateWeapon(f.gun(), f.weapon(), trigger, kStep);
    for (int i = 0; i < shots; ++i) fireShot(id, cmd.ads);
    if (shots > 0) f.health.guard = 0;  // shooting gives up a respawn guard
    // A power weapon is thrown away when it runs dry.
    if (f.weapon().pickup && f.gun().ammo == 0) {
        f.primary = f.stowedPrimary;
        draw(f, f.primary);
        forgetLostGun(f);
    }
}

void World::fireShot(int id, bool ads) {
    Fighter& f = fighters[static_cast<std::size_t>(id)];
    const WeaponDef& def = f.weapon();

    // Hip fire is a random cone: tighter for the first shot of a burst, wider in the air.
    // sqrt() spreads shots evenly over the circle; without it they bunch in the middle.
    float hip = def.hipSpread;
    if (f.gun().burstIndex == 0) hip *= def.firstShotHipScale;
    float spread = ads ? hip + (def.adsSpread - hip) * f.aim : hip;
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
        p.weaponIndex = f.activeGun;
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
    if (nearest <= 1.0f) {
        const float falloff = falloffMultiplier(*p.weapon, p.travelled + distance * nearest);
        if (victim >= 0) {
            Fighter& target = fighters[static_cast<std::size_t>(victim)];
            FighterStats& attacker = fighters[static_cast<std::size_t>(p.owner)].stats;
            float damage = p.weapon->damage * (headshot ? p.weapon->headMultiplier : 1.0f) * falloff;
            damage = applyDamage(target.health, damage);
            if (damage <= 0) return false;  // guarded: the shot stops, and does nothing
            target.recoilPitch += radians(std::min(kFlinch.most, damage * kFlinch.perDamage));
            const bool killed = !target.health.alive();
            attacker.damageDealt += damage;
            ++attacker.shotsHit;
            attacker.headshots += headshot ? 1 : 0;
            attacker.kills += killed ? 1 : 0;
            target.stats.deaths += killed ? 1 : 0;
            hits.push_back({p.owner, victim, lerp(p.position, next, nearest), damage, headshot, killed, p.weaponIndex});
        } else {
            impacts.push_back({p.owner, lerp(p.position, next, nearest)});
            if (door >= 0) {
                Door& d = doors[static_cast<std::size_t>(door)];
                d.health -= p.weapon->damage * falloff;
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
