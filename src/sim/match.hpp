#pragma once
#include <array>
#include <memory>
#include <vector>

#include "arena_bot.hpp"

namespace sim {

// 3v3 Arena: rounds of elimination with no respawns. Halfway through a round a capture
// zone opens on the Packhouse's upper floor, so a round can't be won by hiding: hold it
// alone for a few seconds and the round is yours. First to four rounds wins.
struct MatchConfig {
    int teamSize = 3;
    int roundsToWin = 4;
    // The buy phase (Phase::Countdown): everyone is held in their spawn room, can walk
    // about in it and buy, but can't shoot or leave.
    float countdownSeconds = 10;
    float roundSeconds = 90;
    float zoneOpensAt = 40;       // seconds into the round
    float captureSeconds = 5;     // in the zone alone for this long
    float roundOverSeconds = 4;
    float longshotAt = 4;         // seconds into the round the Longshot appears on the roof
    // Bot skill: how far their aim wanders (degrees) and how long they take to react (s).
    float botAimError = 1.5f;
    float botReaction = 0.32f;

    // The economy. Credits carry over between rounds; you keep what you bought while you
    // survive, and dying loses your primary and a bought secondary.
    int startCredits = 800;
    int maxCredits = 9000;
    int winCredits = 3000;
    int lossCredits = 1900;       // plus lossStreakBonus for each loss in a row before this one
    int lossStreakBonus = 500;
    int maxLossCredits = 2900;
    int killCredits = 200;
    bool freeBuy = false;         // everything costs nothing (free roam)
    bool buyAnytime = false;      // buy outside the buy phase and the spawn room (free roam)
    std::array<bool, 2> tactics{true, true};  // per team; false plays the old, simpler bots
};

enum class Phase { Countdown, Live, RoundOver, MatchOver };
enum class RoundEnd { None, Elimination, Zone, Time, Draw };

struct KillFeedItem {
    int attacker = 0, victim = 0;  // victim -1: attacker picked up the Longshot
    bool headshot = false;
    float time = 0;  // match time
    int gun = 0;     // what the attacker was holding
};

class Match {
public:
    // Fighters 0 to teamSize-1 are team 0, the rest team 1. `bots[i]` false means a person
    // drives fighter i, and step() takes their command.
    Match(const ArenaMap& map, std::shared_ptr<const NavGraph> nav, MatchConfig config, std::uint64_t seed,
          std::vector<bool> bots);

    // One step. human[i] is used for every fighter that isn't a bot.
    void step(const std::vector<Command>& human);

    bool zoneOpen() const { return phase == Phase::Live && roundClock >= config.zoneOpensAt; }
    int aliveOn(int team) const;
    // -1 nobody, 0 or 1 that team alone, 2 both.
    int zoneHolder() const;
    // Buys `gun` for `fighter`, replacing what is in its slot. Buying something you bought
    // in this same buy phase sells it back for the full price. Returns false if not allowed.
    bool buy(int fighter, int gun);
    bool canBuy() const { return config.buyAnytime || phase == Phase::Countdown; }
    int priceOf(int gun) const;
    // What buying `gun` would cost `fighter` right now after any refund, or -1 if it can't
    // be bought (not for sale, or not the time). 0 or less for something you can sell back.
    int netCost(int fighter, int gun) const;
    // Credits this fighter has paid in this buy phase for the weapon in this slot.
    bool boughtThisPhase(int fighter, int gun) const;
    int teamOf(int fighter) const { return world.fighters[static_cast<std::size_t>(fighter)].team; }
    bool isBot(int fighter) const { return bots_[static_cast<std::size_t>(fighter)] != nullptr; }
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
    std::array<float, 2> capture{};  // seconds of capture progress
    int lastWinner = -1;     // -1 for a draw
    RoundEnd lastEnd = RoundEnd::None;
    std::vector<KillFeedItem> feed;
    enum class Longshot { Waiting, Ready, Taken } longshot = Longshot::Waiting;
    int longshotTakenBy = -1;
    std::array<std::vector<Sighting>, 2> intel;  // [team][fighter]
    std::vector<Command> commands;               // what each fighter did this step
    std::vector<int> credits;                    // per fighter
    std::array<int, 2> lossStreak{};             // rounds lost in a row, per team
    std::vector<int> roundKills;                 // per fighter, this round

private:
    void startRound();
    void endRound(int winner, RoundEnd why);
    void updateIntel();
    void updateZone();
    void updateLongshot();
    void botsBuy();
    void holdInSpawn();

    // What each fighter had in each slot (primary, secondary) when the buy phase began, and
    // what they have paid for in it since, so a change of mind is free.
    std::vector<std::array<int, 2>> heldBefore_, paid_;

    std::vector<std::unique_ptr<ArenaBot>> bots_;
};

}  // namespace sim
