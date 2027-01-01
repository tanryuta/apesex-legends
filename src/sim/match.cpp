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

}  // namespace

Match::Match(const ArenaMap& m, std::shared_ptr<const NavGraph> n, MatchConfig c, std::uint64_t seed,
             std::vector<bool> bots)
    : map(m), nav(std::move(n)), config(c), world(m.makeWorld(seed)) {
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
    // Each bot on a team has its own favourites, the same for both teams.
    static const int primaries[] = {kCarbine, kSmg, kScattergun}, secondaries[] = {kHandCannon, kSawnOff, kHandCannon};
    for (int i = 0; i < total; ++i) {
        if (!bots_[static_cast<std::size_t>(i)]) continue;
        choose(i, secondaries[i % config.teamSize % 3]);
        choose(i, primaries[i % config.teamSize % 3]);
    }
    startRound();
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
    roundClock = 0;
    phase = Phase::Countdown;
    phaseTime = 0;
}

bool Match::choose(int id, int gun) {
    if (!canChoose() || gun < 0 || gun >= kWeaponCount) return false;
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
        const int team = world.fighters[i].team;
        const int slot = static_cast<int>(i) % config.teamSize;
        BotOrders orders;
        orders.intel = &intel[static_cast<std::size_t>(team)];
        orders.push = lane(slot, team, roundClock > 22);
        // One bot a team climbs for the Longshot a little before it appears.
        if (slot == 2 && longshot != Longshot::Taken && roundClock > config.longshotAt - 6) orders.pickup = map.longshotSpot;
        orders.rescue = rescueFor(static_cast<int>(i));
        commands[i] = bots_[i]->think(world, static_cast<int>(i), *nav, orders);
    }
    for (std::size_t i = 0; i < commands.size(); ++i)
        if (commands[i].choose >= 0) choose(static_cast<int>(i), commands[i].choose);
    // In the loadout phase you can walk about your spawn room and swap guns, but not shoot or
    // open doors; out of play, nobody shoots.
    if (phase != Phase::Live)
        for (Command& c : commands) c.fire = false;
    if (phase == Phase::Countdown)
        for (Command& c : commands) c.use = false;

    world.step(commands);
    if (phase == Phase::Countdown) holdInSpawn();
    matchTime += kStep;
    phaseTime += kStep;
    for (const HitEvent& hit : world.hits)
        if (hit.killed) feed.push_back({hit.attacker, hit.victim, hit.headshot, matchTime, hit.weapon});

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
        const int a0 = aliveOn(0), a1 = aliveOn(1);
        if (a0 == 0 || a1 == 0) {
            endRound(a0 > 0 ? 0 : a1 > 0 ? 1 : -1, a0 == a1 ? RoundEnd::Draw : RoundEnd::Elimination);
        } else if (roundClock >= config.roundSeconds) {
            float total[2] = {0, 0};
            for (const Fighter& f : world.fighters)
                if (f.health.alive()) total[f.team] += f.health.total();
            const int winner = total[0] > total[1] ? 0 : total[1] > total[0] ? 1 : -1;
            endRound(winner, winner < 0 ? RoundEnd::Draw : RoundEnd::Time);
        }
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
