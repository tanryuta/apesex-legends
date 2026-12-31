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

// What each bot in a team of three carries, so the team covers every range between them.
Loadout botLoadout(int slot) {
    static const Loadout loadouts[] = {{0, 2}, {1, 2}, {0, 1}};
    return loadouts[slot % 3];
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
        bc.tactics = config.tactics[static_cast<std::size_t>(team)];
        bots_.push_back(bots[static_cast<std::size_t>(i)] ? std::make_unique<ArenaBot>(bc, seed * 7919 + static_cast<std::uint64_t>(i))
                                                          : nullptr);
    }
    commands.resize(static_cast<std::size_t>(total));
    startRound();
}

int Match::aliveOn(int team) const {
    int n = 0;
    for (const Fighter& f : world.fighters) n += f.team == team && f.health.alive() ? 1 : 0;
    return n;
}

int Match::zoneHolder() const {
    bool in[2] = {false, false};
    for (const Fighter& f : world.fighters)
        if (f.health.alive() && map.inZone(f.body.position)) in[f.team] = true;
    if (in[0] && in[1]) return 2;
    return in[0] ? 0 : in[1] ? 1 : -1;
}

void Match::startRound() {
    world.projectiles.clear();
    world.resetDoors();
    int slot[2] = {0, 0};
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        const int team = world.fighters[i].team;
        const auto& spawns = map.spawns[static_cast<std::size_t>(team)];
        const Vec3 p = spawns[static_cast<std::size_t>(slot[team]++) % spawns.size()];
        world.fighters[i].loadout =
            bots_[i] ? botLoadout(static_cast<int>(i) % config.teamSize) : config.playerLoadout;
        world.respawn(static_cast<int>(i), p, map.spawnYaw[static_cast<std::size_t>(team)]);
        if (bots_[i]) bots_[i]->reset();
    }
    for (auto& team : intel) team.assign(world.fighters.size(), Sighting{});
    capture = {0, 0};
    longshot = Longshot::Waiting;
    longshotTakenBy = -1;
    roundClock = 0;
    phase = Phase::Countdown;
    phaseTime = 0;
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

void Match::updateZone() {
    if (!zoneOpen()) return;
    const int holder = zoneHolder();
    for (int team = 0; team < 2; ++team) {
        float& c = capture[static_cast<std::size_t>(team)];
        if (holder == team) c += kStep;
        else if (holder != 2) c = std::max(0.0f, c - kStep * (holder < 0 ? 0.25f : 0.5f));
    }
    if (holder == 0 || holder == 1)
        if (capture[static_cast<std::size_t>(holder)] >= config.captureSeconds) endRound(holder, RoundEnd::Zone);
}

void Match::updateLongshot() {
    if (longshot == Longshot::Waiting && roundClock >= config.longshotAt) longshot = Longshot::Ready;
    if (longshot != Longshot::Ready) return;
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        const Fighter& f = world.fighters[i];
        const Vec3 d = f.body.position - map.longshotSpot;
        if (!f.health.alive() || length(horizontal(d)) > 1.0f || std::fabs(d.y) > 1.2f) continue;
        world.giveLongshot(static_cast<int>(i));
        longshot = Longshot::Taken;
        longshotTakenBy = static_cast<int>(i);
        feed.push_back({static_cast<int>(i), -1, false, matchTime, kLongshot});
        return;
    }
}

void Match::step(const std::vector<Command>& human) {
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        if (!bots_[i]) {
            commands[i] = i < human.size() ? human[i] : Command{};
            continue;
        }
        // Nobody can move during the countdown, so a bot that tried would think it was stuck.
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
        // The zone matters once it's open, unless this team already holds it alone.
        if (zoneOpen() && zoneHolder() != team) orders.zone = map.zoneCentre + Vec3{0, 0, slot == 1 ? 2.5f : -2.5f};
        const int holder = zoneHolder();
        orders.zoneOpensIn = phase == Phase::Live ? config.zoneOpensAt - roundClock : 100;
        orders.zoneOurs = zoneOpen() && holder == team;
        orders.zoneTheirs = zoneOpen() && holder == 1 - team;
        orders.inZone = map.inZone(world.fighters[i].body.position);
        // Three spots round the hole in the floor, so one spray can't hit all three bots.
        static const Vec3 spots[] = {{-3.4f, 0, 0}, {3.4f, 0, 0}, {0, 0, -3.4f}};
        const Vec3 spot = spots[slot % 3];
        orders.zoneSpot = map.zoneCentre + (team == 0 ? spot : turned(spot));
        // One bot a team climbs for the Longshot a little before it appears.
        if (slot == 2 && longshot != Longshot::Taken && roundClock > config.longshotAt - 6) orders.pickup = map.longshotSpot;
        commands[i] = bots_[i]->think(world, static_cast<int>(i), *nav, orders);
    }
    if (phase == Phase::Countdown) {
        // Frozen at spawn: look around and pick a gun, nothing else.
        for (Command& c : commands) {
            Command frozen;
            frozen.yaw = c.yaw;
            frozen.pitch = c.pitch;
            frozen.selectWeapon = c.selectWeapon;
            c = frozen;
        }
    } else if (phase != Phase::Live) {
        for (Command& c : commands) c.fire = false;
    }

    world.step(commands);
    matchTime += kStep;
    phaseTime += kStep;
    for (const HitEvent& hit : world.hits)
        if (hit.killed)
            feed.push_back({hit.attacker, hit.victim, hit.headshot, matchTime, hit.weapon});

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
        updateZone();
        updateLongshot();
        if (phase != Phase::Live) break;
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
