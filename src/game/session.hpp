#pragma once
// One game being played: the rules, the bots and the clock, with nothing about drawing. It
// hides whether that is a match on Bananaworks or the practice yard.
#include <memory>
#include <vector>

#include "../sim/bot.hpp"
#include "options.hpp"

inline constexpr int kPlayer = 0;  // the fighter a person drives

const char* fighterName(int fighter);

class Session {
public:
    explicit Session(const Options& options);

    // One simulation step. `human` drives the player, unless this is a game to watch.
    void step(const sim::Command& human);
    void restart();  // a new match with a new seed

    const sim::World& world() const { return match_ ? match_->world : *practice_; }
    const sim::Match* match() const { return match_.get(); }  // null in the practice yard
    const sim::ArenaMap& map() const { return map_; }
    const sim::Fighter& fighter(int i) const { return world().fighters[static_cast<std::size_t>(i)]; }
    int fighters() const { return static_cast<int>(world().fighters.size()); }

    bool watching() const { return options_.mode == Options::Mode::Watch; }
    bool freeRoam() const { return options_.mode == Options::Mode::FreeRoam; }
    int me() const { return me_; }              // whose game this is
    int myTeam() const { return fighter(me_).team; }  // drawn green; the other team red
    float spawnYaw() const;                     // where the player faces at the start of a round
    float spawnPitch() const;                   // level, unless --look says otherwise
    bool roundStarted() const { return roundStarted_; }  // true for the step that began a round
    bool revived() const { return revived_; }   // true for the step that brought you back
    bool isAiming(int fighter) const;           // a bot's aim, for watching through its eyes
    std::uint64_t seed() const { return seed_; }

private:
    void stepPractice(const sim::Command& human);

    Options options_;
    sim::ArenaMap map_ = sim::makeBananaworks();
    std::shared_ptr<const sim::NavGraph> nav_;
    std::unique_ptr<sim::Match> match_;
    std::unique_ptr<sim::World> practice_;
    std::vector<sim::Bot> practiceBots_;
    std::vector<sim::Command> practiceCommands_;
    std::vector<float> respawnIn_;
    std::uint64_t seed_;
    int me_ = kPlayer;
    int respawns_ = 0;
    bool roundStarted_ = false, revived_ = false, onRope_ = false;
};
