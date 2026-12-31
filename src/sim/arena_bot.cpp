#include "arena_bot.hpp"

#include <algorithm>
#include <limits>

namespace sim {

void ArenaBot::reset() {
    variety_ = rng_.next() | 1;  // a new taste in routes each round
    swapWait_ = 0;
    target_ = -1;
    visibleFor_ = 0;
    route_.clear();
    next_ = 0;
    goalNode_ = -1;
    replanTimer_ = progressTimer_ = 0;
    bestDistance_ = 1e9f;
    stuckCount_ = 0;
}

void ArenaBot::aim(const Fighter& me, const Fighter& target, Command& cmd) {
    const WeaponDef& def = me.weapon();
    // Lead the target, and aim above it by as much as the shot will drop.
    const float flight = length(target.body.position - me.body.eye()) / def.projectileSpeed;
    const Vec3 point = target.body.position + Vec3{0, target.body.height() * 0.68f, 0} +
                       horizontal(target.body.velocity) * flight +
                       Vec3{0, 0.5f * def.projectileGravity * flight * flight, 0};

    // Aim error drifts smoothly, as a hand does. Targets moving fast are harder to track.
    const float keep = std::exp(-4.0f * kStep);
    const float speed = length(horizontal(target.body.velocity));
    const float error = config_.aimError * (1 + std::max(0.0f, speed - 6) * 0.12f);
    const float jitter = radians(error) * std::sqrt(1 - keep * keep);
    errorYaw_ = errorYaw_ * keep + rng_.bell() * jitter;
    errorPitch_ = errorPitch_ * keep + rng_.bell() * jitter;

    const Vec3 dir = point - me.body.eye();
    const float wantYaw = yawOf(dir) + errorYaw_ - me.recoilYaw * config_.recoilControl;
    const float wantPitch = pitchOf(dir) + errorPitch_ - me.recoilPitch * config_.recoilControl;
    const float maxTurn = config_.turnRate * kStep;
    const float turn = wrapAngle(wantYaw - me.yaw);
    cmd.yaw = me.yaw + std::clamp(turn, -maxTurn, maxTurn);
    cmd.pitch = me.pitch + std::clamp(wantPitch - me.pitch, -maxTurn, maxTurn);
    cmd.fire = visibleFor_ > config_.reactionSeconds && std::fabs(turn) < radians(5);
}

void ArenaBot::lookAlong(const Fighter& me, Vec3 direction, Command& cmd) {
    if (length(direction) < 0.1f) return;
    const float maxTurn = config_.turnRate * 1.3f * kStep;
    cmd.yaw = me.yaw + std::clamp(wrapAngle(yawOf(direction) - me.yaw), -maxTurn, maxTurn);
    cmd.pitch = me.pitch * 0.9f;
}

Vec3 ArenaBot::follow(const World& world, const Fighter& me, const NavGraph& nav, Vec3 goal, Command& cmd) {
    const Body& body = me.body;
    const Vec3 feet = body.position;
    if (body.rope >= 0 || body.mantling) {
        route_.clear();  // plan again from wherever it lets go
        return {};
    }

    replanTimer_ -= kStep;
    const int goalNode = nav.nearest(goal);
    if (route_.empty() || replanTimer_ <= 0 || goalNode != goalNode_) {
        goalNode_ = goalNode;
        route_ = nav.path(nav.nearest(feet), goalNode, variety_);
        next_ = route_.size() > 1 ? 1 : 0;
        replanTimer_ = 1.2f + rng_.range(0, 0.4f);
        bestDistance_ = 1e9f;
        progressTimer_ = 0;
    }
    if (route_.empty() || next_ >= route_.size()) {
        const Vec3 to = horizontal(goal - feet);
        return length(to) > 0.6f ? normalize(to) : Vec3{};
    }
    const auto node = [&](std::size_t k) { return nav.nodes[static_cast<std::size_t>(route_[k])].position; };

    // Reached a waypoint: move on to the next.
    while (next_ < route_.size()) {
        const Vec3 wp = node(next_);
        const float d = length(horizontal(wp - feet)), dy = feet.y - wp.y;
        if (d < 0.6f && dy > -0.5f && dy < 1.2f) {
            ++next_;
            bestDistance_ = 1e9f;
        } else {
            break;
        }
    }
    if (next_ >= route_.size()) return {};

    // Cut corners: run straight at a later waypoint when nothing is in the way.
    if (body.grounded && next_ >= 1) {
        for (std::size_t k = std::min(next_ + 4, route_.size() - 1); k > next_; --k) {
            bool walking = true;
            for (std::size_t j = next_ - 1; j < k && walking; ++j) {
                const NavLink* l = nav.link(route_[j], route_[j + 1]);
                walking = l && l->move == NavMove::Walk;
            }
            if (walking && nav.canWalk(feet, node(k))) {
                next_ = k;
                bestDistance_ = 1e9f;
                break;
            }
        }
    }

    const Vec3 wp = node(next_);
    const NavLink* link = next_ >= 1 ? nav.link(route_[next_ - 1], route_[next_]) : nullptr;
    const float d = length(horizontal(wp - feet));
    Vec3 dir = normalize(horizontal(wp - feet));
    const bool tap = pulse_ > 0.3f;

    if (link && link->move == NavMove::Climb && d < 1.6f && body.grounded && tap) {
        cmd.jump = true;  // run at the ledge and jump: the mantle does the rest
        pulse_ = 0;
    }
    if (link && link->move == NavMove::Rope && tap) {
        const Rope& rope = world.ropes[static_cast<std::size_t>(link->rope)];
        const Vec3 base = horizontal(rope.a - feet);
        if (length(base) < 1.2f) {
            dir = normalize(base);
            cmd.use = true;
            pulse_ = 0;
        } else {
            dir = normalize(base);
        }
    }
    // A shut door in the way: open it.
    for (const Door& door : world.doors) {
        if (door.broken() || door.open != 0 || length(horizontal(door.centre() - feet)) > 2.2f) continue;
        if (segmentHit(feet + Vec3{0, 1.0f, 0}, wp + Vec3{0, 1.0f, 0}, door.shutBox()) && tap) {
            cmd.use = true;
            pulse_ = 0;
        }
    }

    // Slide-hop down a long, flat, straight run, like a player would.
    const float speed = length(horizontal(body.velocity));
    if (next_ + 4 < route_.size() && speed > 6.5f) {
        bool straight = true;
        const Vec3 a = feet, b = node(next_ + 4);
        for (std::size_t k = next_; k <= next_ + 4 && straight; ++k) {
            const Vec3 p = node(k);
            const Vec3 ab = normalize(horizontal(b - a));
            const Vec3 ap = horizontal(p - a);
            straight = std::fabs(ap.x * ab.z - ap.z * ab.x) < 0.5f && std::fabs(p.y - a.y) < 0.2f;
        }
        if (straight) {
            cmd.crouch = true;
            if (body.sliding && body.slideTime > 0.3f) cmd.jump = true;
        }
    }

    // Not getting any closer: jump, and plan again.
    if (d < bestDistance_ - 0.2f) {
        bestDistance_ = d;
        progressTimer_ = 0;
    } else {
        progressTimer_ += kStep;
    }
    if (progressTimer_ > 1.2f) {
        ++stuckCount_;
        route_.clear();
        cmd.jump = true;
        progressTimer_ = 0;
        // Shuffle sideways a little so the same corner doesn't catch it again.
        dir = normalize(dir + Vec3{-dir.z, 0, dir.x} * (rng_.unit() < 0.5f ? -1.0f : 1.0f));
    }
    return dir;
}

Command ArenaBot::think(const World& world, int self, const NavGraph& nav, const BotOrders& orders) {
    const Fighter& me = world.fighters[static_cast<std::size_t>(self)];
    Command cmd;
    cmd.yaw = me.yaw;
    cmd.pitch = me.pitch;
    if (!me.health.alive()) return cmd;
    pulse_ += kStep;
    swapWait_ = std::max(0.0f, swapWait_ - kStep);

    // The nearest enemy it can see, keeping the current one while it stays in view.
    int target = -1;
    float best = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        const Fighter& f = world.fighters[i];
        if (f.team == me.team || !f.health.alive()) continue;
        if (!world.canSee(me.body.eye(), f.body.eye()) &&
            !world.canSee(me.body.eye(), f.body.position + Vec3{0, 1.0f, 0}))
            continue;
        float d = length(f.body.position - me.body.position);
        if (static_cast<int>(i) == target_) d *= 0.7f;
        if (d < best) {
            best = d;
            target = static_cast<int>(i);
        }
    }
    visibleFor_ = target >= 0 && target == target_ ? visibleFor_ + kStep : 0;
    target_ = target;

    Vec3 move;
    if (target >= 0) {
        const Fighter& enemy = world.fighters[static_cast<std::size_t>(target)];
        const float distance = length(enemy.body.position - me.body.position);
        // The Scattergun point blank, the SMG up close, the Carbine further out, with gaps and
        // a pause between changes so it doesn't flip-flop between enemies at different ranges.
        int want = distance < 5 ? 2 : distance > 7.5f && distance < 11 ? 1 : distance > 16 ? 0
                   : preferredGun_ == 2 && distance > 7.5f ? 1 : preferredGun_;
        if (me.carryingLongshot && distance > 6) want = kLongshot;
        if (preferredGun_ == kLongshot && !me.carryingLongshot) preferredGun_ = me.activeGun;
        if (want == kLongshot && preferredGun_ != kLongshot) {
            preferredGun_ = kLongshot;  // always worth pulling out
        } else if (want != preferredGun_ && swapWait_ <= 0) {
            preferredGun_ = want;
            swapWait_ = 2.5f;
        }
        aim(me, enemy, cmd);
        cmd.ads = distance > 7;

        strafeTimer_ -= kStep;
        if (strafeTimer_ <= 0) {
            strafeSign_ = rng_.unit() < 0.5f ? -1.0f : 1.0f;
            strafeTimer_ = rng_.range(0.3f, 0.8f);
            if (rng_.unit() < 0.15f) cmd.jump = true;
        }
        const Vec3 ahead = normalize(horizontal(enemy.body.position - me.body.position));
        const Vec3 side{-ahead.z, 0, ahead.x};
        Vec3 approach;
        if (distance > config_.preferredRange + 3) approach = follow(world, me, nav, enemy.body.position, cmd);
        move = normalize(approach + side * strafeSign_ * 0.8f);
        cmd.sprint = false;
    } else {
        if (me.gun().ammo < me.weapon().magazine / 2) cmd.reload = true;
        Vec3 goal = orders.push;
        if (orders.pickup) {
            goal = *orders.pickup;
        } else if (orders.zone) {
            goal = *orders.zone;
        } else if (orders.intel) {
            float closest = 1e9f;
            for (const Sighting& s : *orders.intel)
                if (s.age < 8 && length(s.position - me.body.position) < closest) {
                    closest = length(s.position - me.body.position);
                    goal = s.position;
                }
        }
        move = follow(world, me, nav, goal, cmd);
        lookAlong(me, move, cmd);
        cmd.sprint = true;
    }
    // Holding the Longshot between fights: keep it out for the next one.
    if (target < 0 && me.carryingLongshot) preferredGun_ = kLongshot;
    // Swap only with a full enough magazine to be worth it, never mid-spray.
    if (preferredGun_ != me.activeGun && !cmd.fire && me.gun().burstIndex == 0) cmd.selectWeapon = preferredGun_;

    cmd.forward = dot(move, forwardFrom(cmd.yaw, 0));
    cmd.strafe = dot(move, rightFrom(cmd.yaw));
    return cmd;
}

}  // namespace sim
