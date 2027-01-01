// Arena simulator: whole 3v3 matches between bots, with no window. It answers the
// questions a level designer asks: do both teams win as often, how long are rounds, how do
// they end, where do the fights happen, and does anyone get stuck?
//
//   match_sim [matches] [first seed] [--mode arena|tdm|snd]
//   match_sim --map         print the map as CSV, for tools/map_plan.py
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../sim/match.hpp"

using namespace sim;

namespace {

const char* place(Vec3 p) {
    const bool inside = std::fabs(p.x) < 10 && std::fabs(p.z) < 7;
    if (inside && p.y > 7) return "roof";
    if (inside && p.y > 3.5f) return "upper floor";
    if (inside) return "ground floor";
    return p.y > 1.4f ? "yard, up high" : "yard";
}

const char* techName(Tech t) {
    switch (t) {
    case Tech::SlideHop: return "slide-hop";
    case Tech::TapStrafe: return "tap strafe";
    case Tech::WallBounce: return "wall bounce";
    case Tech::MantleJump: return "mantle jump";
    case Tech::RopeJump: return "rope jump";
    case Tech::Superglide: return "superglide";
    default: return "none";
    }
}

}  // namespace

// One line per piece: kind, a number, then two corners (or two points).
void printMap(const ArenaMap& m) {
    for (std::size_t i = 0; i < m.solids.size(); ++i) {
        const Box& b = m.solids[i];
        std::cout << "box," << static_cast<int>(m.surfaces[i]) << ',' << b.min.x << ',' << b.min.y << ',' << b.min.z << ','
                  << b.max.x << ',' << b.max.y << ',' << b.max.z << '\n';
    }
    for (const Ramp& r : m.ramps)
        std::cout << "ramp," << r.axis * 2 + (r.upTowardsMax ? 1 : 0) << ',' << r.min.x << ',' << r.min.y << ',' << r.min.z
                  << ',' << r.max.x << ',' << r.max.y << ',' << r.max.z << '\n';
    for (const Door& d : m.doors) {
        const Box b = d.shutBox();
        std::cout << "door,0," << b.min.x << ',' << b.min.y << ',' << b.min.z << ',' << b.max.x << ',' << b.max.y << ','
                  << b.max.z << '\n';
    }
    for (const Rope& r : m.ropes)
        std::cout << "rope,0," << r.a.x << ',' << r.a.y << ',' << r.a.z << ',' << r.b.x << ',' << r.b.y << ',' << r.b.z << '\n';
    for (int t = 0; t < 2; ++t)
        for (const Vec3 p : m.spawns[static_cast<std::size_t>(t)])
            std::cout << "spawn," << t << ',' << p.x << ',' << p.y << ',' << p.z << ",0,0,0\n";
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--map") {
        printMap(makeBananaworks());
        return 0;
    }
    GameMode mode = GameMode::Arena;
    std::vector<std::string> numbers;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--mode" && i + 1 < argc) {
            const std::string m = argv[++i];
            mode = m == "tdm" ? GameMode::Deathmatch : m == "snd" ? GameMode::SearchAndDestroy : GameMode::Arena;
        } else {
            numbers.push_back(a);
        }
    }
    const int matches = numbers.size() > 0 ? std::atoi(numbers[0].c_str()) : 20;
    const std::uint64_t firstSeed = numbers.size() > 1 ? std::strtoull(numbers[1].c_str(), nullptr, 10) : 1;
    if (matches <= 0) {
        std::cerr << "usage: match_sim [matches] [first seed] [--mode arena|tdm|snd]\n";
        return 1;
    }
    std::cout << modeName(mode) << "\n";
    const ArenaMap map = makeBananaworks();
    const auto nav = std::make_shared<const NavGraph>(NavGraph::build(map));

    int wins[2] = {0, 0}, roundWins[2] = {0, 0}, rounds = 0, kills = 0, longshots = 0, stuck = 0, ropes = 0, doorsOpened = 0;
    double roundSeconds = 0, liveSteps = 0;
    std::map<RoundEnd, int> ends;
    std::map<std::string, int> where, techs, byGun, diedHolding;
    double ttkTotal = 0;
    int ttkCount = 0, revives = 0, pickedUp = 0, plants = 0;
    std::vector<float> hitDistances;
    std::map<std::string, double> planSteps;
    std::map<std::pair<int, int>, int> stuckAt;  // 2 m squares
    std::vector<float> lengths;
    const auto start = std::chrono::steady_clock::now();
    for (int m = 0; m < matches; ++m) {
        Match match(map, nav, configFor(mode), firstSeed + static_cast<std::uint64_t>(m), {});
        std::vector<int> techSeen(match.world.fighters.size(), 0);
        std::vector<int> wasOnRope(match.world.fighters.size(), -1);
        std::vector<int> stuckSeen(match.world.fighters.size(), 0);
        int round = 1;
        std::size_t fed = 0;
        std::vector<float> hurtAt(match.world.fighters.size(), -1);
        for (int step = 0; step < 60 * 60 * 15 && match.phase != Phase::MatchOver; ++step) {
            const Phase before = match.phase;
            std::vector<int> openBefore;
            for (const Door& d : match.world.doors) openBefore.push_back(d.open);
            std::vector<int> carriedBefore;
            for (const Fallen& b : match.world.fallen)
                if (b.carrier >= 0) carriedBefore.push_back(b.owner);
            match.step({});
            for (const Fallen& b : match.world.fallen)
                pickedUp += b.carrier >= 0 && std::find(carriedBefore.begin(), carriedBefore.end(), b.owner) == carriedBefore.end();
            if (match.phase == Phase::Countdown && match.phaseTime < kStep * 1.5f) {
                std::fill(hurtAt.begin(), hurtAt.end(), -1.0f);
            }
            // Time to kill: from the first hit on someone at full health to their death.
            for (const HitEvent& hit : match.world.hits) {
                float& t = hurtAt[static_cast<std::size_t>(hit.victim)];
                if (t < 0) t = match.matchTime;
                hitDistances.push_back(length(hit.position - match.world.fighters[static_cast<std::size_t>(hit.attacker)].body.eye()));
                if (hit.killed) {
                    ttkTotal += match.matchTime - t;
                    ++ttkCount;
                    t = -1;
                }
            }
            for (std::size_t i = 0; i < match.world.fighters.size(); ++i) {
                const Health& h = match.world.fighters[i].health;
                if (h.alive() && h.health >= h.maxHealth) hurtAt[i] = -1;
            }
            for (std::size_t i = 0; i < match.world.doors.size(); ++i)
                doorsOpened += openBefore[i] == 0 && match.world.doors[i].open != 0 ? 1 : 0;
            if (match.phase == Phase::Live) ++liveSteps;
            for (; fed < match.feed.size(); ++fed) {
                if (match.feed[fed].victim < 0) {  // someone took the Longshot
                    ++longshots;
                    continue;
                }
                if (match.feed[fed].revived) {
                    ++revives;
                    continue;
                }
                ++kills;
                ++where[place(match.world.fighters[static_cast<std::size_t>(match.feed[fed].victim)].body.position)];
                ++byGun[weaponAt(match.feed[fed].gun).name];
                ++diedHolding[match.world.fighters[static_cast<std::size_t>(match.feed[fed].victim)].weapon().name];
            }
            for (std::size_t i = 0; i < match.world.fighters.size(); ++i) {
                const ArenaBot& bot = *match.bot(static_cast<int>(i));
                if (match.phase == Phase::Live && match.world.fighters[i].health.alive()) ++planSteps[planName(bot.plan())];
                if (bot.timesStuck() > stuckSeen[i]) {
                    ++stuck;
                    ++stuckAt[{static_cast<int>(std::floor(bot.lastStuckAt().x / 2)) * 2, static_cast<int>(std::floor(bot.lastStuckAt().z / 2)) * 2}];
                }
                stuckSeen[i] = bot.timesStuck();
                const Body& b = match.world.fighters[i].body;
                if (b.techCount != techSeen[i] && b.lastTech != Tech::None) {
                    techSeen[i] = b.techCount;
                    ++techs[techName(b.lastTech)];
                }
                if (b.rope >= 0 && wasOnRope[i] < 0) ++ropes;
                wasOnRope[i] = b.rope;
            }
            if (before == Phase::Live && match.phase != Phase::Live && match.charge.plantedAt > 0) ++plants;
            if (before == Phase::Live && match.phase != Phase::Live && match.deathmatch()) {
                ++ends[match.lastEnd];
                lengths.push_back(match.roundClock);
                roundSeconds += match.roundClock;
                ++rounds;
            }
            if (before == Phase::Live && match.phase == Phase::RoundOver) {
                ++rounds;
                ++ends[match.lastEnd];
                roundSeconds += match.roundClock;
                lengths.push_back(match.roundClock);
            }
            if (match.round != round) round = match.round;
        }
        if (match.phase == Phase::MatchOver) ++wins[match.score[0] > match.score[1] ? 0 : 1];
        roundWins[0] += match.score[0];
        roundWins[1] += match.score[1];
        std::cout << "match " << m + 1 << ": " << match.score[0] << " - " << match.score[1] << " in "
                  << match.round << " rounds\n";
    }
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    std::cout << "\nWest won " << wins[0] << ", east won " << wins[1] << " of " << matches << " matches ("
              << roundWins[0] << " rounds to " << roundWins[1] << ")\n";
    std::cout << rounds << " rounds, " << roundSeconds / std::max(1, rounds) << " s of play each on average\n";
    std::cout << "Rounds ended by elimination " << ends[RoundEnd::Elimination] << ", time " << ends[RoundEnd::Time] << ", draw " << ends[RoundEnd::Draw];
    if (mode == GameMode::SearchAndDestroy)
        std::cout << ", blast " << ends[RoundEnd::Detonated] << ", defuse " << ends[RoundEnd::Defused] << " (" << plants << " plants)";
    if (mode == GameMode::Deathmatch) std::cout << ", knockout limit " << ends[RoundEnd::KnockoutLimit];
    std::cout << "\n";
    std::sort(lengths.begin(), lengths.end());
    if (!lengths.empty())
        std::cout << "Half of rounds last under " << lengths[lengths.size() / 2] << " s\n";
    double planTotal = 0;
    for (const auto& [name, n] : planSteps) planTotal += n;
    std::cout << "Time spent on each plan:";
    for (const auto& [name, n] : planSteps) std::cout << "  " << name << " " << 100 * n / std::max(1.0, planTotal) << "%";
    std::cout << "\nLongshot taken in " << longshots << " of " << rounds << " rounds\n";
    std::cout << "Kills by gun:";
    for (const auto& [name, n] : byGun) std::cout << "  " << name << " " << 100.0 * n / std::max(1, kills) << "%";
    // Kills with a gun over deaths while holding it: above 1, it wins more fights than it loses.
    std::cout << "\nKills per death while holding it:";
    for (const auto& [name, n] : byGun) std::cout << "  " << name << " " << static_cast<double>(n) / std::max(1, diedHolding[name]);
    std::cout << "\nBananas picked up " << pickedUp << " times, " << revives << " brought all the way back";
    std::cout << "\nTime to kill (first hit to death) " << ttkTotal / std::max(1, ttkCount) << " s on average";
    std::sort(hitDistances.begin(), hitDistances.end());
    if (const std::size_t n = hitDistances.size())
        std::cout << "\nDistance of hits: half within " << hitDistances[n / 2] << " m, 90% within " << hitDistances[n * 9 / 10]
                  << " m, longest " << hitDistances.back() << " m";
    std::cout << "\n" << kills << " kills. Where people died:\n";
    for (const auto& [name, n] : where) std::cout << "  " << name << ": " << 100.0 * n / std::max(1, kills) << "%\n";
    std::cout << "Rope rides " << ropes << ", doors opened " << doorsOpened << ", moves:";
    for (const auto& [name, n] : techs) std::cout << " " << name << " " << n;
    std::cout << "\nBots got stuck and replanned " << stuck << " times ("
              << stuck / std::max(1.0, liveSteps * kStep / 60) << " per minute of play, all bots)\n";
    std::vector<std::pair<int, std::pair<int, int>>> worst;
    for (const auto& [square, n] : stuckAt) worst.push_back({n, square});
    std::sort(worst.rbegin(), worst.rend());
    std::cout << "Worst spots (x, z):";
    for (std::size_t i = 0; i < std::min<std::size_t>(6, worst.size()); ++i)
        std::cout << "  (" << worst[i].second.first << ", " << worst[i].second.second << ") " << worst[i].first;
    std::cout << "\n";
    std::cout << "Simulated " << liveSteps * kStep / 60 << " minutes of play in " << elapsed << " s\n";
}
