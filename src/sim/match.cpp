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
        // Everyone starts with the Peashooter and the banana and buys the rest.
        world.addFighter(team, map.spawns[static_cast<std::size_t>(team)][0], map.spawnYaw[static_cast<std::size_t>(team)],
                         kPeashooter);
        world.fighters.back().loadout.main = -1;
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
    credits.assign(static_cast<std::size_t>(total), config.startCredits);
    roundKills.assign(static_cast<std::size_t>(total), 0);
    heldBefore_.assign(static_cast<std::size_t>(total), {-1, kPeashooter});
    paid_.assign(static_cast<std::size_t>(total), {0, 0});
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
        Fighter& f = world.fighters[i];
        // The dead lose what they bought. Survivors keep it.
        if (!f.health.alive()) {
            f.loadout.main = -1;
            f.loadout.secondary = kPeashooter;
        }
        heldBefore_[i] = {f.loadout.main, f.loadout.secondary};
        paid_[i] = {0, 0};
        roundKills[i] = 0;
        const int team = f.team;
        const auto& spawns = map.spawns[static_cast<std::size_t>(team)];
        const Vec3 p = spawns[static_cast<std::size_t>(slot[team]++) % spawns.size()];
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
    botsBuy();
}

int Match::priceOf(int gun) const { return config.freeBuy ? 0 : weaponAt(gun).price; }

bool Match::buy(int id, int gun) {
    if (!canBuy() || gun < 0 || gun >= kWeaponCount) return false;
    Fighter& f = world.fighters[static_cast<std::size_t>(id)];
    if (!f.health.alive()) return false;
    const Slot kind = weaponAt(gun).slot;
    if (kind != Slot::Primary && kind != Slot::Secondary) return false;
    const int s = kind == Slot::Primary ? 0 : 1;
    int& slot = kind == Slot::Primary ? f.loadout.main : f.loadout.secondary;
    int& money = credits[static_cast<std::size_t>(id)];
    int& paid = paid_[static_cast<std::size_t>(id)][static_cast<std::size_t>(s)];
    const int before = heldBefore_[static_cast<std::size_t>(id)][static_cast<std::size_t>(s)];
    if (slot == gun) {
        // Already yours. If you bought it this phase, it goes back for a refund.
        if (paid == 0) return false;
        money += paid;
        paid = 0;
        slot = before;
        if (f.activeGun == gun || !f.owns(f.activeGun)) f.activeGun = f.bestGun();
        if (!f.owns(f.lastGun) || f.lastGun == f.activeGun) f.lastGun = f.activeGun == f.loadout.secondary ? kBanana : f.loadout.secondary;
        return true;
    }
    // Swapping for something else bought this phase refunds the first one.
    const int cost = gun == before ? 0 : priceOf(gun);
    if (cost > money + paid) return false;
    money += paid - cost;
    paid = cost;
    slot = gun;
    f.guns[static_cast<std::size_t>(gun)] = WeaponState{};
    f.guns[static_cast<std::size_t>(gun)].ammo = weaponAt(gun).magazine;
    if (f.activeGun != gun) world.equip(f, gun);
    return true;
}

int Match::netCost(int id, int gun) const {
    if (!canBuy() || gun < 0 || gun >= kWeaponCount) return -1;
    const Slot kind = weaponAt(gun).slot;
    if (kind != Slot::Primary && kind != Slot::Secondary) return -1;
    const auto s = static_cast<std::size_t>(kind == Slot::Primary ? 0 : 1);
    const Fighter& f = world.fighters[static_cast<std::size_t>(id)];
    const int held = kind == Slot::Primary ? f.loadout.main : f.loadout.secondary;
    const int paid = paid_[static_cast<std::size_t>(id)][s];
    if (held == gun) return -paid;
    return (gun == heldBefore_[static_cast<std::size_t>(id)][s] ? 0 : priceOf(gun)) - paid;
}

bool Match::boughtThisPhase(int id, int gun) const {
    const Fighter& f = world.fighters[static_cast<std::size_t>(id)];
    const Slot kind = weaponAt(gun).slot;
    const int held = kind == Slot::Primary ? f.loadout.main : kind == Slot::Secondary ? f.loadout.secondary : -1;
    const auto s = static_cast<std::size_t>(kind == Slot::Primary ? 0 : 1);
    return held == gun && kind != Slot::Melee && kind != Slot::Power && paid_[static_cast<std::size_t>(id)][s] > 0;
}

void Match::botsBuy() {
    // Each slot has a favourite primary, as the starting guns used to be: Carbine, SMG,
    // Scattergun. A bot that can't afford its favourite takes the SMG if it can, and saves
    // otherwise. Leftover money goes on a secondary.
    static const int favourite[] = {kCarbine, kSmg, kScattergun};
    static const int sidearm[] = {kHandCannon, kSawnOff, kHandCannon};
    for (std::size_t i = 0; i < world.fighters.size(); ++i) {
        if (!bots_[i]) continue;
        const Fighter& f = world.fighters[i];
        const int slot = static_cast<int>(i) % config.teamSize;
        const int want = favourite[slot % 3];
        int& money = credits[i];
        if (f.loadout.main < 0) {
            if (money >= priceOf(want)) buy(static_cast<int>(i), want);
            else if (round > 1 && money >= priceOf(kSmg) + 400) buy(static_cast<int>(i), kSmg);
        }
        if (f.loadout.secondary == kPeashooter && (f.loadout.main >= 0 || round == 1) && money >= priceOf(sidearm[slot % 3]))
            buy(static_cast<int>(i), sidearm[slot % 3]);
        world.fighters[i].activeGun = world.fighters[i].bestGun();
    }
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
    // Pay everyone for the round: more for a win, and a loss pays more for each loss in a row.
    for (int team = 0; team < 2; ++team) {
        auto& streak = lossStreak[static_cast<std::size_t>(team)];
        const bool won = team == winner;
        const int pay = won ? config.winCredits
                            : std::min(config.maxLossCredits, config.lossCredits + config.lossStreakBonus * streak);
        if (won) streak = 0;
        else if (winner >= 0) ++streak;
        for (std::size_t i = 0; i < world.fighters.size(); ++i)
            if (world.fighters[i].team == team) credits[i] = std::min(config.maxCredits, credits[i] + pay);
    }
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
        // Bots stand still in the buy phase (they buy when it starts), so a bot that tried to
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
    for (std::size_t i = 0; i < commands.size(); ++i)
        if (commands[i].buy >= 0) buy(static_cast<int>(i), commands[i].buy);
    // In the buy phase you can walk about your spawn room and swap guns, but not shoot or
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
        if (hit.killed) {
            feed.push_back({hit.attacker, hit.victim, hit.headshot, matchTime, hit.weapon});
            const auto a = static_cast<std::size_t>(hit.attacker);
            credits[a] = std::min(config.maxCredits, credits[a] + config.killCredits);
            ++roundKills[a];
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
