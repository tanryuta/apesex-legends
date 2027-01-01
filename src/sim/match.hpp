#pragma once
#include <array>
#include <memory>
#include <vector>

#include "arena_bot.hpp"

namespace sim {

// 3v3 Arena: pick your weapons, then fight until one team is out, first to four rounds. The
// only way back into a round is a teammate carrying your banana home: see kRevive in world.hpp.
struct MatchConfig {
    int teamSize = 3;
    int roundsToWin = 4;
    // The loadout phase (Phase::Countdown): everyone is held in their spawn room, can walk
    // about in it and change weapons, but can't shoot or leave.
    float countdownSeconds = 10;
    float roundSeconds = 90;      // out of time, the team with more health left wins
    float roundOverSeconds = 4;
    float longshotAt = 4;         // seconds into the round the Longshot appears on the roof
    // Bot skill: how far their aim wanders (degrees) and how long they take to react (s).
    float botAimError = 1.5f;
    float botReaction = 0.32f;
    bool chooseAnytime = false;   // change weapons at any moment (free roam)
};

enum class Phase { Countdown, Live, RoundOver, MatchOver };
enum class RoundEnd { None, Elimination, Time, Draw };

struct KillFeedItem {
    int attacker = 0, victim = 0;  // victim -1: attacker picked up the Longshot
    bool headshot = false;
    float time = 0;  // match time
    int gun = 0;     // what killed them
    bool revived = false;  // not a kill: `attacker` brought `victim` back
};

class Match {
public:
    // Fighters 0 to teamSize-1 are team 0, the rest team 1. `bots[i]` false means a person
    // drives fighter i, and step() takes their command.
    Match(const ArenaMap& map, std::shared_ptr<const NavGraph> nav, MatchConfig config, std::uint64_t seed,
          std::vector<bool> bots);

    // One step. human[i] is used for every fighter that isn't a bot.
    void step(const std::vector<Command>& human);

    int aliveOn(int team) const;
    // Puts `gun` in its slot, in place of what was there. Everything is free. You keep your
    // choice from round to round until you change it. Returns false if not allowed.
    bool choose(int fighter, int gun);
    bool canChoose() const { return config.chooseAnytime || phase == Phase::Countdown; }
    int teamOf(int fighter) const { return world.fighters[static_cast<std::size_t>(fighter)].team; }
    const ArenaBot* bot(int fighter) const { return bots_[static_cast<std::size_t>(fighter)].get(); }

    const ArenaMap& map;
    std::shared_ptr<const NavGraph> nav;
    MatchConfig config;
    World world;

    Phase phase = Phase::Countdown;
    float phaseTime = 0;     // seconds in the current phase
    float roundClock = 0;    // seconds of live play this round
    float matchTime = 0;
    int round = 1;
    std::array<int, 2> score{};
    int lastWinner = -1;     // -1 for a draw
    RoundEnd lastEnd = RoundEnd::None;
    std::vector<KillFeedItem> feed;
    enum class Longshot { Waiting, Ready, Taken } longshot = Longshot::Waiting;
    int longshotTakenBy = -1;
    std::array<std::vector<Sighting>, 2> intel;  // [team][fighter]
    std::vector<Command> commands;               // what each fighter did this step

private:
    void startRound();
    void endRound(int winner, RoundEnd why);
    void updateIntel();
    void updateLongshot();
    void updateRevives();
    std::optional<Vec3> rescueFor(int fighter) const;
    std::optional<Vec3> standingSpot(const Fallen& banana) const;
    void holdInSpawn();

    std::vector<std::unique_ptr<ArenaBot>> bots_;
    // Where a bot can stand to pick up each fighter's banana, worked out once when it settles.
    std::vector<std::optional<Vec3>> spots_;
    std::vector<bool> spotKnown_;
};

}  // namespace sim
