#include "match.hpp"

#include <algorithm>

namespace sim {
namespace {

Vec3 turned(Vec3 p) { return {-p.x, p.y, -p.z}; }

// Where each slot heads when it knows of nobody, written for the west team: the upper
// floor, the north yard, and the roof by the south rope. The east team uses the same
// places turned half way round, as the map is.
Vec3 lane(int slot, int team, bool late) {
    static const Vec3 early[] = {{-5, 3.7f, 1}, {-4, 0, 13}, {-2, 7.3f, -3}};
    static const Vec3 deep[] = {{4, 3.7f, -1}, {14, 0, 6}, {16, 0, -8}};
    const Vec3 p = (late ? deep : early)[slot % 3];
    return team == 0 ? p : turned(p);
}

// The floor under a point, so a charge dropped in mid-air lands. At most `depth` metres down.
Vec3 floorBelow(const World& w, Vec3 p, float depth = 20) {
    const Vec3 below = p - Vec3{0, depth, 0};
    float nearest = 1;
    for (const Box& b : w.blockers())
        if (const auto t = segmentHit(p + Vec3{0, 0.05f, 0}, below, b); t && *t < nearest) nearest = *t;
    for (const Ramp& r : w.ramps)
        if (const auto t = segmentHit(p + Vec3{0, 0.05f, 0}, below, r); t && *t < nearest) nearest = *t;
    return lerp(p + Vec3{0, 0.05f, 0}, below, nearest);
}

}  // namespace

const char* modeName(GameMode mode) {
    switch (mode) {
    case GameMode::Deathmatch: return "Team deathmatch";
    case GameMode::SearchAndDestroy: return "Search and destroy";
    default: return "Arena";
    }
}

MatchConfig configFor(GameMode mode) {
    MatchConfig c;
    c.mode = mode;
    if (mode == GameMode::Deathmatch) {
        c.longshotAt = 20;  // one long fight: give it time to spread out first
    } else if (mode == GameMode::SearchAndDestroy) {
        c.roundsToWin = 5;
        c.roundSeconds = 100;  // to walk the charge to a site; once it is planted the fuse decides
    }
    return c;
}

Match::Match(const ArenaMap& m, std::shared_ptr<const NavGraph> n, MatchConfig c, std::uint64_t seed,
             std::vector<bool> bots)
    : map(m), nav(std::move(n)), config(c), world(m.makeWorld(seed)), seed_(seed) {
    const int total = 2 * config.teamSize;
    bots.resize(static_cast<std::size_t>(total), true);
    for (int i = 0; i < total; ++i) {
        const int team = i < config.teamSize ? 0 : 1;
        world.addFighter(team, map.spawns[static_cast<std::size_t>(team)][0], map.spawnYaw[static_cast<std::size_t>(team)]);
        BotConfig bc;
        const auto slot = static_cast<float>(i % config.teamSize);
        bc.reactionSeconds = config.botReaction + 0.04f * slot;
        bc.aimError = config.botAimError + 0.2f * slot;
        bc.recoilControl = 0.55f;
        bc.turnRate = 6.5f;
        bc.preferredRange = 12;
        bots_.push_back(bots[static_cast<std::size_t>(i)] ? std::make_unique<ArenaBot>(bc, seed * 7919 + static_cast<std::uint64_t>(i))
                                                          : nullptr);
    }
    commands.resize(static_cast<std::size_t>(total));
    spots_.resize(static_cast<std::size_t>(total));
    spotKnown_.resize(static_cast<std::size_t>(total), false);
    respawnIn_.resize(static_cast<std::size_t>(total), 0);
    sinceSpawn_.resize(static_cast<std::size_t>(total), 0);
    // Each bot on a team has its own favourites, the same for both teams.
    static const int primaries[] = {kCarbine, kSmg, kScattergun}, secondaries[] = {kHandCannon, kSawnOff, kHandCannon};
    for (int i = 0; i < total; ++i) {
        if (!bots_[static_cast<std::size_t>(i)]) continue;
        choose(i, secondaries[i % config.teamSize % 3]);
        choose(i, primaries[i % config.teamSize % 3]);
    }
    startRound();
}

int Match::attackers() const {
    if (!demolition()) return -1;
    const int swap = std::max(1, config.demolition.swapAfter);
    return (round - 1) / swap % 2 == 0 ? 0 : 1;
}

int Match::siteAt(Vec3 feet) const {
    for (int k = 0; k < 2; ++k) {
        const Box& s = map.sites[static_cast<std::size_t>(k)];
        if (feet.x >= s.min.x && feet.x <= s.max.x && feet.z >= s.min.z && feet.z <= s.max.z && feet.y >= s.min.y - 0.1f &&
            feet.y <= s.max.y)
            return k;
    }
    return -1;
}

bool Match::canChoose(int id) const {
    if (canChoose()) return true;
    // Team deathmatch has no loadout phase after the first: change weapons back in your spawn room.
    const Fighter& f = world.fighters[static_cast<std::size_t>(id)];
    return deathmatch() && phase == Phase::Live && f.health.alive() && map.inSpawnRoom(f.team, f.body.position);
}

int Match::aliveOn(int team) const {
    int n = 0;
    for (const Fighter& f : world.fighters) n += f.team == team && f.health.alive() ? 1 : 0;
    return n;
}

void Match::startRound() {
    world.projectiles.clear();
    world.resetDoors();
    int slot[2] = {0, 0};
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        const int team = world.fighters[i].team;
        const auto& spawns = map.spawns[static_cast<std::size_t>(team)];
        const Vec3 p = spawns[static_cast<std::size_t>(slot[team]++) % spawns.size()];
        world.respawn(static_cast<int>(i), p, map.spawnYaw[static_cast<std::size_t>(team)]);
        if (bots_[i]) bots_[i]->reset();
    }
    for (auto& team : intel) team.assign(world.fighters.size(), Sighting{});
    longshot = Longshot::Waiting;
    longshotTakenBy = -1;
    longshotGone_ = 0;
    std::fill(respawnIn_.begin(), respawnIn_.end(), 0.0f);
    std::fill(sinceSpawn_.begin(), sinceSpawn_.end(), 0.0f);
    wipedTeam = -1;
    if (demolition()) {
        // Each attacker carries it in turn, and the attacking bots pick a site at random.
        charge = Charge{};
        charge.carrier = attackers() * config.teamSize + (round - 1) % config.teamSize;
        Rng pick(seed_ * 131 + static_cast<std::uint64_t>(round));
        attackSite = pick.unit() < 0.5f ? 0 : 1;
    }
    roundClock = 0;
    phase = Phase::Countdown;
    phaseTime = 0;
}

bool Match::choose(int id, int gun) {
    if (!canChoose(id) || gun < 0 || gun >= kWeaponCount) return false;
    const Fighter& f = world.fighters[static_cast<std::size_t>(id)];
    const Slot slot = weaponAt(gun).slot;
    if (!f.health.alive() || f.owns(gun) || (slot != Slot::Primary && slot != Slot::Secondary)) return false;
    world.give(id, gun);
    return true;
}

void Match::holdInSpawn() {
    for (Fighter& f : world.fighters) {
        const Box& r = map.spawnRooms[static_cast<std::size_t>(f.team)];
        Body& b = f.body;
        const auto keep = [](float& p, float& v, float lo, float hi) {
            if (p < lo || p > hi) v = 0;
            p = std::clamp(p, lo, hi);
        };
        keep(b.position.x, b.velocity.x, r.min.x + 0.35f, r.max.x - 0.35f);
        keep(b.position.z, b.velocity.z, r.min.z + 0.35f, r.max.z - 0.35f);
    }
}

void Match::endRound(int winner, RoundEnd why) {
    lastWinner = winner;
    lastEnd = why;
    if (deathmatch()) {  // no rounds: the score is knockouts, counted as they happen
        phase = Phase::MatchOver;
        phaseTime = 0;
        return;
    }
    if (winner >= 0) ++score[static_cast<std::size_t>(winner)];
    phase = Phase::RoundOver;
    phaseTime = 0;
}

void Match::updateIntel() {
    for (int team = 0; team < 2; ++team) {
        auto& known = intel[static_cast<std::size_t>(team)];
        for (std::size_t i = 0; i < world.fighters.size(); ++i) {
            const Fighter& enemy = world.fighters[i];
            known[i].age += kStep;
            if (enemy.team == team || !enemy.health.alive()) {
                known[i].age = 1e9f;
                continue;
            }
            for (const Fighter& mate : world.fighters)
                if (mate.team == team && mate.health.alive() && world.canSee(mate.body.eye(), enemy.body.eye())) {
                    known[i] = {enemy.body.position, 0};
                    break;
                }
        }
    }
    // Getting shot tells you where it came from.
    for (const HitEvent& hit : world.hits) {
        const int team = teamOf(hit.victim);
        intel[static_cast<std::size_t>(team)][static_cast<std::size_t>(hit.attacker)] = {
            world.fighters[static_cast<std::size_t>(hit.attacker)].body.position, 0};
    }
}

void Match::updateLongshot() {
    if (longshot == Longshot::Waiting && roundClock >= config.longshotAt) longshot = Longshot::Ready;
    // In team deathmatch a new one comes a while after its holder has lost it.
    if (deathmatch() && longshot == Longshot::Taken) {
        const Fighter& holder = world.fighters[static_cast<std::size_t>(longshotTakenBy)];
        if (!holder.health.alive() || !holder.hasLongshot()) longshotGone_ += kStep;
        if (longshotGone_ >= config.deathmatch.longshotReturn) {
            longshot = Longshot::Ready;
            longshotGone_ = 0;
        }
    }
    if (longshot != Longshot::Ready) return;
    // The closest wins if two arrive together. Taking the first in the list would favour the
    // west team, whose fighters come first.
    int taker = -1;
    float closest = 1.0f;
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        const Fighter& f = world.fighters[i];
        const Vec3 d = f.body.position - map.longshotSpot;
        if (!f.health.alive() || length(horizontal(d)) > closest || std::fabs(d.y) > 1.2f) continue;
        if (world.carrying(static_cast<int>(i)) >= 0) continue;  // their hands are full
        closest = length(horizontal(d));
        taker = static_cast<int>(i);
    }
    if (taker < 0) return;
    world.give(taker, kLongshot);
    longshot = Longshot::Taken;
    longshotTakenBy = taker;
    feed.push_back({taker, -1, false, matchTime, kLongshot});
}

void Match::updateRevives() {
    for (const Fallen& b : world.fallen) {
        const auto i = static_cast<std::size_t>(b.owner);
        const bool lying = b.resting && b.carrier < 0;
        if (lying && !spotKnown_[i]) spots_[i] = standingSpot(b);
        spotKnown_[i] = lying;
    }
    for (std::size_t k = 0; k < world.fallen.size(); ++k) {
        Fallen& b = world.fallen[k];
        if (b.carrier < 0) continue;
        const int team = teamOf(b.owner);
        // It has to be one unbroken hold: step out and it starts again.
        const bool home = map.inSpawnRoom(team, world.fighters[static_cast<std::size_t>(b.carrier)].body.position);
        b.held = home ? b.held + kStep : 0;
        if (b.held < kRevive.holdSeconds) continue;
        const int owner = b.owner, carrier = b.carrier;
        const auto& spawns = map.spawns[static_cast<std::size_t>(team)];
        world.respawn(owner, spawns[static_cast<std::size_t>(owner % config.teamSize) % spawns.size()],
                      map.spawnYaw[static_cast<std::size_t>(team)]);  // this takes b out of the list
        if (bots_[static_cast<std::size_t>(owner)]) bots_[static_cast<std::size_t>(owner)]->reset();
        respawnIn_[static_cast<std::size_t>(owner)] = 0;
        sinceSpawn_[static_cast<std::size_t>(owner)] = 0;
        feed.push_back({carrier, owner, false, matchTime, kBanana, true});
        return;  // the list has changed; anyone else's turn comes next step
    }
}

// The closest point of the bots' map from which the banana is in reach and in sight. Empty for one
// that has rolled somewhere they can't get at, such as between a crate and a wall.
std::optional<Vec3> Match::standingSpot(const Fallen& b) const {
    std::optional<Vec3> best;
    float nearest = kRevive.reach - 0.4f;  // a little to spare, as bots stop near a point, not on it
    for (const NavNode& n : nav->nodes) {
        const float distance = length(horizontal(n.position - b.position));
        if (distance >= nearest || std::fabs(n.position.y - b.position.y) > 1) continue;
        if (!lineOfSight(map.solids, map.ramps, n.position + Vec3{0, 1.65f, 0}, b.position + Vec3{0, 0.15f, 0})) continue;
        nearest = distance;
        best = n.position;
    }
    return best;
}

// Where bot `id` should go to help bring someone back, if that is its job: to the spawn with the
// banana in its hands, or to a banana it is the closest bot to. One bot a team at a time.
std::optional<Vec3> Match::rescueFor(int id) const {
    const int team = teamOf(id);
    const Box& home = map.spawnRooms[static_cast<std::size_t>(team)];
    if (world.carrying(id) >= 0) return Vec3{(home.min.x + home.max.x) / 2, 0, (home.min.z + home.max.z) / 2};
    int chosen = -1;
    std::optional<Vec3> where;
    float nearest = 1e9f;
    for (const Fallen& b : world.fallen) {
        if (teamOf(b.owner) != team) continue;
        if (b.carrier >= 0) return std::nullopt;  // someone is already on it
        if (!b.resting) continue;
        const std::optional<Vec3>& spot = spots_[static_cast<std::size_t>(b.owner)];
        if (!spot) continue;
        // Not while an enemy was just seen standing over it.
        bool watched = false;
        for (const Sighting& s : intel[static_cast<std::size_t>(team)])
            watched = watched || (s.age < 3 && length(s.position - b.position) < 9);
        if (watched) continue;
        for (int i = 0; i < static_cast<int>(world.fighters.size()); ++i) {
            const Fighter& f = world.fighters[static_cast<std::size_t>(i)];
            const float distance = length(f.body.position - b.position);
            if (f.team != team || !f.health.alive() || !bots_[static_cast<std::size_t>(i)] || distance >= nearest) continue;
            nearest = distance;
            chosen = i;
            where = spot;
        }
    }
    return chosen == id ? where : std::nullopt;
}

void Match::updateRespawns() {
    int next = 0;
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        Fighter& f = world.fighters[i];
        if (f.health.alive()) {
            sinceSpawn_[i] += kStep;
            respawnIn_[i] = 0;
            continue;
        }
        // The clock starts the step you go down.
        if (respawnIn_[i] <= 0) {
            respawnIn_[i] = config.deathmatch.respawnSeconds;
            continue;
        }
        if ((respawnIn_[i] -= kStep) > 0) continue;
        // Back at your own spawn, spread over its three places so two don't land together.
        const auto& spawns = map.spawns[static_cast<std::size_t>(f.team)];
        const auto at = static_cast<std::size_t>(static_cast<int>(i) + next++ + static_cast<int>(matchTime)) % spawns.size();
        world.respawn(static_cast<int>(i), spawns[at], map.spawnYaw[static_cast<std::size_t>(f.team)]);
        f.health.guard = config.deathmatch.spawnGuard;
        sinceSpawn_[i] = 0;
        if (bots_[i]) bots_[i]->reset();
    }
}

void Match::updateCharge() {
    Charge& c = charge;
    const DemolitionRules& r = config.demolition;
    const int defenders = 1 - attackers();
    // Standing still with use held, and not shooting: how both planting and defusing work.
    const auto working = [&](int id) {
        const Fighter& f = world.fighters[static_cast<std::size_t>(id)];
        const Command& cmd = commands[static_cast<std::size_t>(id)];
        return f.health.alive() && f.body.grounded && cmd.use && !cmd.fire &&
               length(horizontal(f.body.velocity)) <= r.stillSpeed;
    };
    switch (c.state) {
    case Charge::State::Carried: {
        const Fighter& f = world.fighters[static_cast<std::size_t>(c.carrier)];
        if (!f.health.alive()) {
            c.state = Charge::State::Dropped;
            c.position = floorBelow(world, f.body.position);
            c.carrier = c.worker = -1;
            c.progress = 0;
            break;
        }
        const int site = siteAt(f.body.position);
        if (site >= 0 && working(c.carrier)) {
            c.worker = c.carrier;
            c.progress += kStep;
            if (c.progress >= r.plantSeconds) {
                c.state = Charge::State::Planted;
                c.position = f.body.position;
                c.site = site;
                c.fuse = r.fuseSeconds;
                c.plantedAt = matchTime;
                c.carrier = c.worker = -1;
                c.progress = 0;
            }
        } else {
            c.worker = -1;
            c.progress = 0;
        }
        break;
    }
    case Charge::State::Dropped: {
        // The nearest living attacker who walks over it, hands not full of a banana.
        float nearest = r.carryReach;
        for (std::size_t i = 0; i < world.fighters.size(); ++i) {
            const Fighter& f = world.fighters[i];
            const Vec3 d = f.body.position - c.position;
            if (f.team == defenders || !f.health.alive() || world.carrying(static_cast<int>(i)) >= 0) continue;
            if (length(horizontal(d)) > nearest || std::fabs(d.y) > 1.5f) continue;
            nearest = length(horizontal(d));
            c.carrier = static_cast<int>(i);
        }
        if (c.carrier >= 0) c.state = Charge::State::Carried;
        break;
    }
    case Charge::State::Planted: {
        c.fuse -= kStep;
        if (c.fuse <= 0) {
            c.state = Charge::State::Detonated;
            break;
        }
        // Whoever started keeps going while they hold on; otherwise the nearest defender at it.
        const auto inReach = [&](int id) {
            const Fighter& f = world.fighters[static_cast<std::size_t>(id)];
            const Vec3 d = f.body.position - c.position;
            return f.team == defenders && length(horizontal(d)) <= r.defuseReach && std::fabs(d.y) < 1.2f && working(id);
        };
        if (c.worker < 0 || !inReach(c.worker)) {
            c.worker = -1;
            c.progress = 0;
            for (int i = 0; i < static_cast<int>(world.fighters.size()) && c.worker < 0; ++i)
                if (inReach(i)) c.worker = i;
        }
        if (c.worker >= 0 && (c.progress += kStep) >= r.defuseSeconds) {
            c.state = Charge::State::Defused;
            c.worker = -1;
        }
        break;
    }
    default: break;
    }
}

// Whether the round or the match is over.
void Match::checkEnd() {
    if (deathmatch()) {
        const int best = std::max(score[0], score[1]);
        const int leader = score[0] > score[1] ? 0 : score[1] > score[0] ? 1 : -1;
        if (best >= config.deathmatch.knockoutsToWin) endRound(leader, RoundEnd::KnockoutLimit);
        else if (roundClock >= config.deathmatch.timeLimit) endRound(leader, leader < 0 ? RoundEnd::Draw : RoundEnd::Time);
        return;
    }
    const int a0 = aliveOn(0), a1 = aliveOn(1);
    if (demolition()) {
        const int att = attackers(), def = 1 - att;
        const bool planted = charge.state == Charge::State::Planted;
        const int attLeft = att == 0 ? a0 : a1, defLeft = def == 0 ? a0 : a1;
        if (charge.state == Charge::State::Detonated) endRound(att, RoundEnd::Detonated);
        else if (charge.state == Charge::State::Defused) endRound(def, RoundEnd::Defused);
        else if (defLeft == 0) endRound(att, RoundEnd::Elimination);  // nobody left to defuse it either
        else if (attLeft == 0 && !planted) endRound(def, RoundEnd::Elimination);
        else if (!planted && roundClock >= config.roundSeconds) endRound(def, RoundEnd::Time);  // the attack ran out of time
        return;
    }
    if (a0 == 0 || a1 == 0) {
        endRound(a0 > 0 ? 0 : a1 > 0 ? 1 : -1, a0 == a1 ? RoundEnd::Draw : RoundEnd::Elimination);
    } else if (roundClock >= config.roundSeconds) {
        float total[2] = {0, 0};
        for (const Fighter& f : world.fighters)
            if (f.health.alive()) total[f.team] += f.health.total();
        const int winner = total[0] > total[1] ? 0 : total[1] > total[0] ? 1 : -1;
        endRound(winner, winner < 0 ? RoundEnd::Draw : RoundEnd::Time);
    }
}

BotOrders Match::ordersFor(int id) const {
    const auto i = static_cast<std::size_t>(id);
    const int team = world.fighters[i].team;
    const int slot = id % config.teamSize;
    BotOrders orders;
    orders.intel = &intel[static_cast<std::size_t>(team)];
    // In team deathmatch the clock never restarts, so the lanes go by how long each bot has
    // been alive instead.
    orders.push = lane(slot, team, deathmatch() ? sinceSpawn_[i] > 14 : roundClock > 22);
    // One bot a team climbs for the Longshot a little before it appears.
    const bool soon = longshot == Longshot::Ready || (longshot == Longshot::Waiting && roundClock > config.longshotAt - 6);
    if (slot == 2 && soon) orders.pickup = map.longshotSpot;
    orders.rescue = rescueFor(id);
    if (!demolition()) return orders;

    // Search and destroy: the charge comes first.
    const auto nearestBot = [&](int side, Vec3 to) {
        int best = -1;
        float closest = 1e9f;
        for (int k = 0; k < static_cast<int>(world.fighters.size()); ++k) {
            const Fighter& f = world.fighters[static_cast<std::size_t>(k)];
            if (f.team != side || !f.health.alive() || !bots_[static_cast<std::size_t>(k)]) continue;
            if (const float d = length(f.body.position - to); d < closest) {
                closest = d;
                best = k;
            }
        }
        return best;
    };
    const Vec3 target = map.siteSpot(attackSite);
    const bool planted = charge.state == Charge::State::Planted;
    if (team == attackers()) {
        if (charge.state == Charge::State::Carried && charge.carrier == id) {
            orders.pickup = target;
            orders.hold = true;
            orders.objective = true;
            orders.rescue.reset();
        } else if (charge.state == Charge::State::Dropped && nearestBot(team, charge.position) == id) {
            orders.pickup = charge.position;
            orders.objective = true;
            orders.rescue.reset();
        } else {
            // Go with it: to the site, spread out a little, and guard the charge once it is down.
            orders.push = (planted ? charge.position : target) + Vec3{static_cast<float>(slot - 1) * 3.0f, 0, 0};
            if (orders.pickup && orders.pickup->y > 1 && !planted) orders.pickup.reset();  // no roof trip on the attack
        }
        return orders;
    }
    if (planted) {
        if (nearestBot(team, charge.position) == id) {
            orders.pickup = charge.position;
            orders.hold = true;
            orders.objective = true;
            orders.rescue.reset();
        } else {
            orders.push = charge.position;
            orders.pickup.reset();
        }
        return orders;
    }
    // Before the plant, one defender on each site and one free to roam.
    if (slot < 2) orders.push = map.siteSpot(slot);
    return orders;
}

void Match::step(const std::vector<Command>& human) {
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        if (!bots_[i]) {
            commands[i] = i < human.size() ? human[i] : Command{};
            continue;
        }
        // Bots stand still in the loadout phase (they have chosen already), so a bot that tried to
        // walk out would think it was stuck.
        if (phase == Phase::Countdown) {
            commands[i] = Command{};
            commands[i].yaw = world.fighters[i].yaw;
            continue;
        }
        commands[i] = bots_[i]->think(world, static_cast<int>(i), *nav, ordersFor(static_cast<int>(i)));
    }
    for (std::size_t i = 0; i < commands.size(); ++i)
        if (commands[i].choose >= 0) choose(static_cast<int>(i), commands[i].choose);
    // In the loadout phase you can walk about your spawn room and swap guns, but not shoot or
    // open doors; out of play, nobody shoots.
    if (phase != Phase::Live)
        for (Command& c : commands) c.fire = false;
    if (phase == Phase::Countdown)
        for (Command& c : commands) c.use = false;

    const int aliveBefore[2] = {aliveOn(0), aliveOn(1)};
    world.step(commands);
    if (phase == Phase::Countdown) holdInSpawn();
    matchTime += kStep;
    phaseTime += kStep;
    for (const HitEvent& hit : world.hits) {
        if (!hit.killed) continue;
        feed.push_back({hit.attacker, hit.victim, hit.headshot, matchTime, hit.weapon});
        if (deathmatch()) {
            if (teamOf(hit.attacker) != teamOf(hit.victim)) ++score[static_cast<std::size_t>(teamOf(hit.attacker))];
        }
    }
    // A whole team down at once, for the banner.
    for (int team = 0; team < 2; ++team)
        if (phase == Phase::Live && aliveBefore[team] > 0 && aliveOn(team) == 0) {
            wipedTeam = team;
            wipedAt = matchTime;
        }

    switch (phase) {
    case Phase::Countdown:
        if (phaseTime >= config.countdownSeconds) {
            phase = Phase::Live;
            phaseTime = 0;
        }
        break;
    case Phase::Live: {
        roundClock += kStep;
        updateIntel();
        updateLongshot();
        updateRevives();
        if (deathmatch()) updateRespawns();
        if (demolition()) updateCharge();
        checkEnd();
        break;
    }
    case Phase::RoundOver:
        if (phaseTime >= config.roundOverSeconds) {
            if (std::max(score[0], score[1]) >= config.roundsToWin) {
                phase = Phase::MatchOver;
                phaseTime = 0;
            } else {
                ++round;
                startRound();
            }
        }
        break;
    case Phase::MatchOver:
        break;
    }
}

}  // namespace sim
