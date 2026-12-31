#include "bot.hpp"

#include <algorithm>
#include <limits>

namespace sim {
namespace {

const Fighter* nearestEnemy(const World& world, const Fighter& me) {
    const Fighter* best = nullptr;
    float bestDistance = std::numeric_limits<float>::max();
    for (const Fighter& f : world.fighters) {
        if (f.team == me.team || !f.health.alive()) continue;
        const float d = length(f.body.position - me.body.position);
        if (d < bestDistance) {
            bestDistance = d;
            best = &f;
        }
    }
    return best;
}

}  // namespace

// EXERCISE 3: find somewhere to hide.
//
// Return a spot on the ground (y = self.y) where `threatEye` cannot see a standing
// fighter's chest or head, or std::nullopt if there isn't one.
//   - no further than maxDistance from self
//   - not inside a solid box: a fighter must fit there (see boxAt and overlaps)
//   - the nearest such spot, so the bot spends less time exposed
//   - lineOfSight() tells you whether two points can see each other
// Think about: which candidate spots are worth testing? Every box has four sides.
// The first solid is the floor, which is no use as cover.
std::optional<Vec3> findCover(const std::vector<Box>& solids, Vec3 self, Vec3 threatEye,
                              float maxDistance) {
    (void)solids;
    (void)self;
    (void)threatEye;
    (void)maxDistance;
    return std::nullopt;
}

void Bot::reset() {
    visibleFor_ = stuckTimer_ = sidestepTimer_ = retreatTimer_ = retreatCooldown_ = 0;
    lastSeen_.reset();
}

Command Bot::think(const World& world, int self) {
    const Fighter& me = world.fighters[static_cast<std::size_t>(self)];
    Command cmd;
    cmd.yaw = me.yaw;
    cmd.pitch = me.pitch;
    const Fighter* target = nearestEnemy(world, me);
    if (!me.health.alive() || !target) return cmd;

    const bool visible = world.canSee(me.body.eye(), target->body.eye());
    visibleFor_ = visible ? visibleFor_ + kStep : 0;
    if (visible || !lastSeen_) lastSeen_ = target->body.position;

    aim(me, *target, visible, cmd);

    const Vec3 move = chooseMove(world, me, *target, visible);
    // Turn a world direction into "how much forward, how much right".
    cmd.forward = dot(move, forwardFrom(cmd.yaw, 0));
    cmd.strafe = dot(move, rightFrom(cmd.yaw));
    cmd.sprint = !visible;
    return cmd;
}

void Bot::aim(const Fighter& me, const Fighter& target, bool visible, Command& cmd) {
    const WeaponDef& def = me.weapon();
    Vec3 point = *lastSeen_ + Vec3{0, 1.2f, 0};
    if (visible) {
        // Lead the target, and aim above it by as much as the shot will drop.
        const float flight = length(target.body.position - me.body.eye()) / def.projectileSpeed;
        point = target.body.position + Vec3{0, target.body.height() * 0.65f, 0} +
                horizontal(target.body.velocity) * flight +
                Vec3{0, 0.5f * def.projectileGravity * flight * flight, 0};
    }

    // Aim error drifts smoothly instead of jumping, as a hand does. The second factor
    // keeps the long-run spread equal to aimError.
    const float keep = std::exp(-4.0f * kStep);
    const float jitter = radians(config_.aimError) * std::sqrt(1 - keep * keep);
    errorYaw_ = errorYaw_ * keep + rng_.bell() * jitter;
    errorPitch_ = errorPitch_ * keep + rng_.bell() * jitter;

    const Vec3 dir = point - me.body.eye();
    const float wantYaw = yawOf(dir) + errorYaw_ - me.recoilYaw * config_.recoilControl;
    const float wantPitch = pitchOf(dir) + errorPitch_ - me.recoilPitch * config_.recoilControl;
    const float maxTurn = config_.turnRate * kStep;
    const float turn = wrapAngle(wantYaw - me.yaw);
    cmd.yaw = me.yaw + std::clamp(turn, -maxTurn, maxTurn);
    cmd.pitch = me.pitch + std::clamp(wantPitch - me.pitch, -maxTurn, maxTurn);

    cmd.ads = visible;
    cmd.fire = visible && visibleFor_ > config_.reactionSeconds && std::fabs(turn) < radians(6);
    cmd.reload = !visible && me.gun().ammo < def.magazine / 2;
    if (def.semiAuto && me.gun().triggerHeld) cmd.fire = false;  // let go between shots
}

Vec3 Bot::chooseMove(const World& world, const Fighter& me, const Fighter& target, bool visible) {
    retreatTimer_ = std::max(0.0f, retreatTimer_ - kStep);
    retreatCooldown_ = std::max(0.0f, retreatCooldown_ - kStep);

    // Badly hurt: run for cover, wait there to heal, then come back. Does nothing until
    // Exercise 3. Health comes back by itself after kRegenDelay seconds without a hit.
    if (!config_.holdPosition && me.health.fraction() < 0.5f && retreatCooldown_ <= 0) {
        if (const auto spot = findCover(world.solids, me.body.position, target.body.eye(), 20)) {
            cover_ = *spot;
            retreatTimer_ = 9;
            retreatCooldown_ = 14;
        }
    }
    if (me.health.health >= me.health.maxHealth) retreatTimer_ = 0;
    if (retreating()) {
        const Vec3 toCover = horizontal(cover_ - me.body.position);
        return length(toCover) > 0.3f ? normalize(toCover) : Vec3{};
    }

    const Vec3 toTarget = horizontal(*lastSeen_ - me.body.position);
    const Vec3 ahead = normalize(toTarget);
    const Vec3 side{-ahead.z, 0, ahead.x};

    strafeTimer_ -= kStep;
    if (strafeTimer_ <= 0) {
        strafeSign_ = rng_.unit() < 0.5f ? -1.0f : 1.0f;
        strafeTimer_ = rng_.range(0.35f, 0.9f);
    }
    if (config_.holdPosition) return side * strafeSign_;

    if (visible) {
        const float gap = length(toTarget) - config_.preferredRange;
        const float push = gap > 4 ? 1.0f : gap < -4 ? -1.0f : 0.0f;
        return normalize(ahead * push + side * strafeSign_);
    }

    // Can't see anyone: walk straight at where they were last seen, and sidestep when
    // stuck on something. Simple and a bit dumb; Milestone 5 replaces it with A*.
    if (length(toTarget) < 1.5f) lastSeen_ = target.body.position;
    sidestepTimer_ -= kStep;
    if (sidestepTimer_ > 0) return normalize(ahead * 0.3f + side * strafeSign_);
    stuckTimer_ = length(horizontal(me.body.velocity)) < 1.0f ? stuckTimer_ + kStep : 0;
    if (stuckTimer_ > 0.25f) {
        stuckTimer_ = 0;
        sidestepTimer_ = 1.1f;
        strafeTimer_ = 1.1f;
    }
    return ahead;
}

}  // namespace sim
