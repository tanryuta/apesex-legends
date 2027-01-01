#include "arena_bot.hpp"

#include <algorithm>
#include <limits>

namespace sim {

void ArenaBot::reset() {
    variety_ = rng_.next() | 1;  // a new taste in routes each round
    swapWait_ = 0;
    preferredGun_ = kNoGun;  // not decided: chooseGun starts from what it holds
    target_ = -1;
    visibleFor_ = 0;
    route_.clear();
    next_ = 0;
    goalNode_ = -1;
    replanTimer_ = progressTimer_ = 0;
    bestDistance_ = 1e9f;
    plan_ = Plan::Hunt;
    planAge_ = retreatCooldown_ = 0;
    thinkTimer_ = rng_.range(0, 0.2f);  // so six bots don't all decide on the same step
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

    // Dropping on purpose: steer gently. Pushing back at the edge would grab it and climb up again.
    if (link && link->move == NavMove::Drop && !body.grounded) return dir * 0.4f;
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

    // An open door in the way: go round its free end.
    for (const Door& door : world.doors) {
        if (door.broken() || door.open == 0 || length(horizontal(door.centre() - feet)) > 2.5f) continue;
        constexpr float kRoom = Body::kHalfWidth - 0.02f;
        Box leaf = door.box();
        leaf.min = leaf.min - Vec3{kRoom, 0, kRoom};
        leaf.max += Vec3{kRoom, 0, kRoom};
        if (!segmentHit(feet + Vec3{0, 1.0f, 0}, wp + Vec3{0, 1.0f, 0}, leaf)) continue;
        // `out` points along the open leaf, `latch` from the hinge across the doorway.
        Vec3 out, latch;
        (door.along == 0 ? out.z : out.x) = static_cast<float>(door.open);
        (door.along == 0 ? latch.x : latch.z) = door.width > 0 ? 1.0f : -1.0f;
        const Vec3 from = feet - door.hinge;
        const float mySide = dot(from, latch) > 0 ? 1.0f : -1.0f, goalSide = dot(wp - door.hinge, latch) > 0 ? 1.0f : -1.0f;
        if (mySide != goalSide && dot(from, out) > 0)  // it is behind the leaf: round the end of it
            dir = normalize(horizontal(door.hinge + out * (std::fabs(door.width) + 0.7f) + latch * (goalSide * 0.7f) - feet));
        else dir = normalize(dir + latch * mySide);    // brushing past it: keep off
    }

    // Slide-hop down a long, flat, straight run, like a player would.
    const float speed = length(horizontal(body.velocity));
    if (next_ + 4 < route_.size() && speed > 0.9f * world.tuning.sprintSpeed) {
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
        stuckAt_ = feet;
        route_.clear();
        cmd.jump = true;
        progressTimer_ = 0;
        // Shuffle sideways a little so the same corner doesn't catch it again.
        dir = normalize(dir + Vec3{-dir.z, 0, dir.x} * (rng_.unit() < 0.5f ? -1.0f : 1.0f));
    }
    return dir;
}

int ArenaBot::chooseTarget(const World& world, const Fighter& me) const {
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
        // Finish what a teammate started: someone hurt counts as closer.
        if (f.health.fraction() < kHurt) d *= 0.6f;
        if (d < best) {
            best = d;
            target = static_cast<int>(i);
        }
    }
    return target;
}

void ArenaBot::chooseGun(const Fighter& me, float distance) {
    if (!me.owns(preferredGun_)) preferredGun_ = me.activeGun;
    // Caught reloading a few steps from someone: the banana is quicker than the magazine.
    if (preferredGun_ == kBanana ? distance < 2.5f : distance < 3.5f && me.gun().reloadTimer > 0.9f) {
        preferredGun_ = kBanana;
        return;
    }
    // Out of what it carries: the Scattergun point blank, the SMG up close, the Carbine
    // further out, with gaps and a pause between changes so it doesn't flip-flop between
    // enemies at different ranges. Then the secondary where it beats the primary: the
    // Sawn-Off in someone's face, the Hand Cannon at range when the primary is a close gun.
    int want = me.primary;
    if (me.secondary == kSawnOff && distance < 4.5f && me.primary != kScattergun) want = kSawnOff;
    if (me.secondary == kHandCannon && me.primary == kScattergun && distance > 12) want = kHandCannon;
    if (me.hasLongshot() && distance < 6) want = me.secondary;
    if (preferredGun_ == kBanana || (want == kLongshot && preferredGun_ != kLongshot)) {
        preferredGun_ = want;  // no reason to wait
    } else if (want != preferredGun_ && swapWait_ <= 0) {
        preferredGun_ = want;
        swapWait_ = 2.5f;
    }
}

// Which way to strafe. Changing at random times is what makes it hard to track.
Vec3 ArenaBot::dodge(const Fighter& me, Vec3 enemy, Command& cmd) {
    strafeTimer_ -= kStep;
    if (strafeTimer_ <= 0) {
        strafeSign_ = rng_.unit() < 0.5f ? -1.0f : 1.0f;
        strafeTimer_ = rng_.range(0.3f, 0.8f);
        if (rng_.unit() < 0.15f) cmd.jump = true;
    }
    const Vec3 ahead = normalize(horizontal(enemy - me.body.position));
    return Vec3{-ahead.z, 0, ahead.x} * strafeSign_;
}

bool ArenaBot::doneHiding(const Fighter& me) const {
    // Breaking line of sight and reloading is the point. Waiting out the regeneration delay
    // and healing to full would leave the team a player short for half of a typical round.
    return me.gun().reloadTimer <= 0 && planAge_ > 1.2f && me.health.sinceDamage > 0.8f;
}

void ArenaBot::decide(const World& world, int self, const NavGraph& nav, const BotOrders& orders) {
    const Fighter& me = world.fighters[static_cast<std::size_t>(self)];
    Situation s;
    s.health = me.health.health / me.health.maxHealth;
    s.ammo = me.gun().reloadTimer > 0 ? 0.0f
                                      : static_cast<float>(me.gun().ammo) / static_cast<float>(me.weapon().magazine);
    s.sinceHurt = me.health.sinceDamage;
    s.retreatReady = retreatCooldown_ <= 0;
    s.pickupMine = orders.pickup.has_value();
    s.objectiveMine = orders.objective;
    s.rescueMine = orders.rescue.has_value();
    s.carrying = world.carrying(self) >= 0;
    s.aliveUs = s.aliveThem = 0;

    std::vector<Vec3> threats;
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        const Fighter& f = world.fighters[i];
        if (!f.health.alive()) continue;
        if (f.team == me.team) {
            ++s.aliveUs;
            if (static_cast<int>(i) != self && length(f.body.position - me.body.position) < kSupportRange) ++s.alliesClose;
            continue;
        }
        ++s.aliveThem;
        if (world.canSee(me.body.eye(), f.body.eye())) {
            ++s.enemiesSeen;
            threats.push_back(f.body.eye());
        } else if (orders.intel && (*orders.intel)[i].age < 2) {
            threats.push_back((*orders.intel)[i].position + Vec3{0, 1.65f, 0});  // called out a moment ago
        }
    }
    if (target_ >= 0) {
        const Fighter& enemy = world.fighters[static_cast<std::size_t>(target_)];
        s.enemyVisible = true;
        s.enemiesSeen = std::max(1, s.enemiesSeen);
        s.enemyDistance = length(enemy.body.position - me.body.position);
        s.enemyHurt = enemy.health.fraction() < kHurt;
    }

    if (plan_ == Plan::Retreat) {
        // Stay with it until recovered, unless someone follows you in: then turn and fight.
        const bool cornered = s.enemyVisible && s.enemyDistance < 6 && planAge_ > 0.5f;
        if (!doneHiding(me) && !cornered && planAge_ < 5) {
            // They moved and can see in: find somewhere else, if there is anywhere.
            if (s.enemyVisible && length(horizontal(cover_ - me.body.position)) < 1.2f)
                if (const auto spot = findHidingSpot(world, nav, me.body.position, threats, kCoverRun)) cover_ = *spot;
            return;
        }
        retreatCooldown_ = 6;
        s.retreatReady = false;
    } else if (s.health < kHurt && s.enemiesSeen > 1 + s.alliesClose && s.retreatReady && me.body.grounded) {
        // Only look for cover when it might be used: this search is the costly part.
        if (const auto spot = findHidingSpot(world, nav, me.body.position, threats, kCoverRun)) {
            cover_ = *spot;
            s.coverKnown = true;
        }
    }

    const Plan next = choosePlan(scorePlans(s), plan_, planAge_);
    if (next != plan_) {
        plan_ = next;
        planAge_ = 0;
    }
}

Vec3 ArenaBot::carryOut(const World& world, int self, const NavGraph& nav, const BotOrders& orders, Command& cmd) {
    const Fighter& me = world.fighters[static_cast<std::size_t>(self)];
    const Vec3 feet = me.body.position;
    const Fighter* enemy = target_ >= 0 ? &world.fighters[static_cast<std::size_t>(target_)] : nullptr;
    const float distance = enemy ? length(enemy->body.position - feet) : 1e9f;

    // Where the nearest enemy anyone knows about is, for looking the right way.
    std::optional<Vec3> lastKnown;
    if (orders.intel)
        for (const Sighting& s : *orders.intel)
            if (s.age < 8 && (!lastKnown || length(s.position - feet) < length(*lastKnown - feet))) lastKnown = s.position;

    // Whatever the plan is, shoot at anyone in view: legs and gun are separate decisions.
    const auto shoot = [&] {
        chooseGun(me, distance);
        aim(me, *enemy, cmd);
        cmd.ads = distance > 7 && plan_ != Plan::Retreat;  // aiming would slow the escape
    };
    // Walk somewhere, or keep watch once there.
    const auto goTo = [&](Vec3 goal, float near) {
        const bool there = length(horizontal(goal - feet)) < near && std::fabs(goal.y - feet.y) < 1;
        const Vec3 move = there ? Vec3{} : follow(world, me, nav, goal, cmd);
        if (enemy) {
            shoot();
            return there ? dodge(me, enemy->body.position, cmd) * 0.6f : move;
        }
        if (there && lastKnown) lookAlong(me, *lastKnown - feet, cmd);
        else lookAlong(me, move, cmd);
        cmd.sprint = !there;
        if (me.gun().ammo < me.weapon().magazine / 2) cmd.reload = true;
        return move;
    };

    switch (plan_) {
    case Plan::Fight: {
        if (!enemy) return goTo(lastKnown.value_or(orders.push), 1.5f);
        shoot();
        Vec3 move = dodge(me, enemy->body.position, cmd) * 0.8f;
        if (me.weapon().melee) return normalize(move * 0.3f + normalize(horizontal(enemy->body.position - feet)));
        if (distance > config_.preferredRange + 3) move += follow(world, me, nav, enemy->body.position, cmd);
        return normalize(move);
    }
    case Plan::Retreat:
        // In cover: watch the way they will come, and reload if there is time.
        if (!enemy && me.gun().ammo < me.weapon().magazine) cmd.reload = true;
        return goTo(cover_, 0.6f);
    case Plan::Regroup: {
        const Fighter* mate = nullptr;
        for (std::size_t i = 0; i < world.fighters.size(); ++i) {
            const Fighter& f = world.fighters[i];
            if (f.team != me.team || !f.health.alive() || static_cast<int>(i) == self) continue;
            if (!mate || length(f.body.position - feet) < length(mate->body.position - feet)) mate = &f;
        }
        return goTo(mate ? mate->body.position : orders.push, 3);
    }
    case Plan::Rescue: {
        if (!orders.rescue) return goTo(lastKnown.value_or(orders.push), 0.8f);
        const bool carrying = world.carrying(self) >= 0;
        if (enemy && !carrying) return goTo(*orders.rescue, 1.0f);
        // Hands free for the last few metres, and all the way home. Firing would drop it.
        if (carrying || length(*orders.rescue - feet) < 7) preferredGun_ = kBanana;
        if (!carrying && world.bananaInReach(self) >= 0) {
            cmd.use = true;
            return {};
        }
        if (length(horizontal(*orders.rescue - feet)) < 0.7f && std::fabs(orders.rescue->y - feet.y) < 1) {
            if (lastKnown) lookAlong(me, *lastKnown - feet, cmd);
            return {};
        }
        const Vec3 move = follow(world, me, nav, *orders.rescue, cmd);
        lookAlong(me, move, cmd);
        cmd.sprint = true;
        return move;
    }
    case Plan::Pickup: {
        const Vec3 goal = orders.pickup.value_or(orders.push);
        const Vec3 move = goTo(goal, 0.4f);
        // Planting or defusing: stand still on the spot with use held until it is done.
        if (orders.hold && !enemy && length(horizontal(goal - feet)) < 0.6f && std::fabs(goal.y - feet.y) < 1) {
            cmd.use = true;
            cmd.sprint = false;
            return {};
        }
        return move;
    }
    default: return goTo(lastKnown.value_or(orders.push), 0.8f);
    }
}

Command ArenaBot::think(const World& world, int self, const NavGraph& nav, const BotOrders& orders) {
    const Fighter& me = world.fighters[static_cast<std::size_t>(self)];
    Command cmd;
    cmd.yaw = me.yaw;
    cmd.pitch = me.pitch;
    if (!me.health.alive()) return cmd;
    pulse_ += kStep;
    swapWait_ = std::max(0.0f, swapWait_ - kStep);
    planAge_ += kStep;
    retreatCooldown_ = std::max(0.0f, retreatCooldown_ - kStep);

    const int target = chooseTarget(world, me);
    visibleFor_ = target >= 0 && target == target_ ? visibleFor_ + kStep : 0;
    target_ = target;

    // Decide about six times a second. People don't change their mind faster than that, and
    // it keeps the cost of deciding small. Aiming still runs on every step.
    thinkTimer_ -= kStep;
    if (thinkTimer_ <= 0) {
        thinkTimer_ = 0.16f;
        decide(world, self, nav, orders);
    }
    Vec3 move = carryOut(world, self, nav, orders, cmd);

    // Holding the Longshot between fights: keep it out for the next one.
    if (target < 0 && me.hasLongshot() && plan_ != Plan::Rescue) preferredGun_ = kLongshot;
    // Nobody near: put the banana away. This also covers a new round with other guns.
    if ((target < 0 && preferredGun_ == kBanana && plan_ != Plan::Rescue) || !me.owns(preferredGun_)) preferredGun_ = me.primary;
    // A semi-automatic needs the trigger let go between shots.
    if (me.weapon().semiAuto && me.gun().triggerHeld) cmd.fire = false;
    // A gun that is only accurate standing still: plant your feet to shoot.
    if (me.weapon().moveSpread > 0 && target >= 0 && visibleFor_ > config_.reactionSeconds * 0.7f) {
        move = Vec3{};
        progressTimer_ = 0;  // standing still on purpose isn't being stuck
    }
    // Swap only with a full enough magazine to be worth it, never mid-spray.
    if (preferredGun_ != me.activeGun && !cmd.fire && me.gun().burstIndex == 0) cmd.selectWeapon = preferredGun_;

    cmd.forward = dot(move, forwardFrom(cmd.yaw, 0));
    cmd.strafe = dot(move, rightFrom(cmd.yaw));
    return cmd;
}

}  // namespace sim
