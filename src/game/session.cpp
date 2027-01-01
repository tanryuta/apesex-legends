#include "session.hpp"

#include <algorithm>

#include "../sim/arena.hpp"

const char* fighterName(int fighter) {
    static const char* const names[] = {"Bonzo", "Kiki", "Mochi", "Pippin", "Taro", "Zuzu"};
    return names[fighter % 6];
}

Session::Session(const Options& options) : options_(options), seed_(options.seed) {
    if (options.mode != Options::Mode::Practice) {
        nav_ = std::make_shared<const sim::NavGraph>(sim::NavGraph::build(map_));
        --seed_;  // restart() moves on to the next seed
        restart();
        if (watching()) me_ = std::clamp(options.watch, 0, fighters() - 1);
        return;
    }
    // The practice yard: free for all with respawns, against two easy bots.
    practice_ = std::make_unique<sim::World>(sim::makeArena(), options.seed);
    practice_->ramps = sim::makeArenaRamps();
    const auto spawns = sim::arenaSpawns();
    practice_->addFighter(0, spawns[0], 0, options.gun >= 0 ? options.gun : sim::kCarbine);
    practice_->addFighter(1, spawns[1], sim::kPi, sim::kCarbine);
    practice_->addFighter(1, spawns[2], sim::kPi, sim::kSmg);
    sim::BotConfig easy;
    easy.reactionSeconds = 0.45f;
    easy.aimError = 2.2f;
    easy.recoilControl = 0.4f;
    for (std::uint64_t i = 0; i < practice_->fighters.size(); ++i) practiceBots_.emplace_back(easy, 100 + i);
    practiceCommands_.resize(practice_->fighters.size());
    respawnIn_.resize(practice_->fighters.size(), 0);
}

void Session::restart() {
    std::vector<bool> bots(6, !freeRoam());
    if (!watching()) bots[kPlayer] = false;
    // Playing again keeps the weapons you had.
    std::vector<int> picks = options_.picks;
    if (match_ && !watching()) picks = {fighter(kPlayer).secondary, fighter(kPlayer).stowedPrimary};
    match_ = std::make_unique<sim::Match>(map_, nav_, options_.config, ++seed_, bots);
    if (watching()) return;
    for (const int gun : picks) match_->choose(kPlayer, gun);
    if (options_.gun >= 0 && options_.gun != match_->world.fighters[kPlayer].activeGun) match_->world.give(kPlayer, options_.gun);
}

void Session::step(const sim::Command& human) {
    roundStarted_ = false;
    if (practice_) {
        stepPractice(human);
        return;
    }
    const int round = match_->round;
    const bool wasOut = !fighter(me_).health.alive();
    std::vector<sim::Command> commands(match_->world.fighters.size());
    if (!watching()) commands[kPlayer] = human;
    if (options_.onRope && !onRope_ && match_->phase == sim::Phase::Live) {
        // --onrope, for pictures: step up to the north vine from the yard and grab it.
        const sim::Rope& rope = map_.ropes[0];
        match_->world.fighters[kPlayer].body.position = {rope.a.x, 0.01f, rope.a.z + 0.7f};
        commands[kPlayer].use = true;
        onRope_ = true;
    }
    match_->step(commands);
    roundStarted_ = match_->round != round;
    revived_ = wasOut && fighter(me_).health.alive() && !roundStarted_;
}

void Session::stepPractice(const sim::Command& human) {
    sim::World& w = *practice_;
    for (std::size_t i = 0; i < w.fighters.size(); ++i)
        practiceCommands_[i] = i == kPlayer ? human : practiceBots_[i].think(w, static_cast<int>(i));
    w.step(practiceCommands_);
    for (const sim::HitEvent& hit : w.hits)
        if (hit.killed) respawnIn_[static_cast<std::size_t>(hit.victim)] = 2.5f;
    const auto spawns = sim::arenaSpawns();
    for (std::size_t i = 0; i < w.fighters.size(); ++i) {
        if (w.fighters[i].health.alive() || (respawnIn_[i] -= sim::kStep) > 0) continue;
        const sim::Vec3 spawn = spawns[static_cast<std::size_t>(++respawns_) % spawns.size()];
        w.respawn(static_cast<int>(i), spawn, sim::yawOf(sim::Vec3{} - spawn));  // facing the middle
        practiceBots_[i].reset();
        if (i == kPlayer) roundStarted_ = true;
    }
}

float Session::spawnPitch() const { return options_.look ? sim::radians(options_.lookPitch) : 0.0f; }

float Session::spawnYaw() const {
    if (options_.look) return sim::radians(options_.lookYaw);
    return match_ ? map_.spawnYaw[0] : fighter(kPlayer).yaw;
}

bool Session::isAiming(int f) const {
    const auto i = static_cast<std::size_t>(f);
    return match_ ? match_->commands[i].ads : practiceCommands_[i].ads;
}
