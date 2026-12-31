// Balance simulator: thousands of bot duels with no window. Writes CSV files that
// tools/analyze.py turns into charts.
//
//   balance_sim [duels per distance] [output folder]
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "../sim/arena.hpp"
#include "../sim/bot.hpp"

using namespace sim;

namespace {

struct DuelResult {
    int winner = -1;  // weapon index, or -1 for a draw
    float seconds = 0;
    int steps = 0;
    FighterStats stats[2];  // indexed by weapon
};

DuelResult runDuel(float distance, std::uint64_t seed) {
    World world(makeDuelField(), seed);
    // Swap sides every other duel so that neither weapon always gets fighter 0.
    const int firstGun = static_cast<int>(seed % 2);
    world.addFighter(0, {0, 0.01f, distance / 2}, 0, firstGun);
    world.addFighter(1, {0, 0.01f, -distance / 2}, kPi, 1 - firstGun);

    BotConfig config;
    config.holdPosition = true;
    Bot a(config, seed * 2 + 1000003), b(config, seed * 2 + 1000004);

    DuelResult result;
    constexpr int kMaxSteps = 60 * 60;
    while (result.steps < kMaxSteps && world.fighters[0].health.alive() &&
           world.fighters[1].health.alive()) {
        world.step({a.think(world, 0), b.think(world, 1)});
        ++result.steps;
    }
    result.seconds = static_cast<float>(result.steps) * kStep;
    for (const Fighter& f : world.fighters) {
        result.stats[f.activeGun] = f.stats;
        if (f.health.alive()) result.winner = f.activeGun;
    }
    if (world.fighters[0].health.alive() == world.fighters[1].health.alive()) result.winner = -1;
    return result;
}

}  // namespace

int main(int argc, char** argv) {
    const int duels = argc > 1 ? std::atoi(argv[1]) : 2000;
    const std::filesystem::path folder = argc > 2 ? argv[2] : "results";
    if (duels <= 0) {
        std::cerr << "usage: balance_sim [duels per distance] [output folder]\n";
        return 1;
    }
    std::filesystem::create_directories(folder);

    const auto& guns = weapons();
    std::ofstream duelFile(folder / "duels.csv"), gunFile(folder / "weapons.csv");
    if (!duelFile || !gunFile) {
        std::cerr << "cannot write to " << folder << "\n";
        return 1;
    }

    gunFile << "weapon,damage,rpm,magazine,ttk_perfect\n";
    for (const WeaponDef& g : guns)
        gunFile << g.name << ',' << g.damage << ',' << g.roundsPerMinute << ',' << g.magazine << ','
                << theoreticalTtk(g, Health{}.total(), 1.0f) << '\n';

    duelFile << "distance,seed,winner,seconds";
    for (const WeaponDef& g : guns) duelFile << ',' << g.name << "_shots," << g.name << "_hits";
    duelFile << '\n';

    const auto start = std::chrono::steady_clock::now();
    long long steps = 0;
    for (const float distance : {8.0f, 15.0f, 25.0f, 40.0f, 60.0f}) {
        int wins[2] = {0, 0};
        for (int i = 0; i < duels; ++i) {
            const DuelResult r = runDuel(distance, static_cast<std::uint64_t>(i));
            steps += r.steps;
            if (r.winner >= 0) ++wins[r.winner];
            duelFile << distance << ',' << i << ','
                     << (r.winner < 0 ? "draw" : guns[static_cast<std::size_t>(r.winner)].name) << ','
                     << r.seconds;
            for (const FighterStats& s : r.stats) duelFile << ',' << s.shotsFired << ',' << s.shotsHit;
            duelFile << '\n';
        }
        std::cout << distance << " m: " << guns[0].name << " won " << 100.0 * wins[0] / duels << "%, "
                  << guns[1].name << " won " << 100.0 * wins[1] / duels << "%\n";
    }
    const double elapsed =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << duels * 5 << " duels in " << elapsed << " s ("
              << static_cast<double>(steps) * kStep / elapsed << "x real time)\n";
}
