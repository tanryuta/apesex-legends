#pragma once
#include <array>
#include <memory>
#include <vector>

#include "arena_bot.hpp"

namespace sim {

// Three ways to play the same 3v3. docs/GAME_MODES.md has the rules in full.
//   Arena: pick your weapons, then fight until one team is out, first to four rounds. The only
//     way back into a round is a teammate carrying your banana home: see kRevive in world.hpp.
//   Team deathmatch: one long fight. Knocked out, you come back at your spawn a few seconds later.
//     The first team to 50 knockouts wins.
//   Search and destroy: rounds with sides. The attackers carry a charge to one of two sites and
//     plant it; the defenders stop them, or defuse it. Sides swap at half time.
enum class GameMode { Arena, Deathmatch, SearchAndDestroy };
const char* modeName(GameMode mode);

// Team deathmatch. Every number here is for tuning; docs/TUNING.md lists them.
struct DeathmatchRules {
    int knockoutsToWin = 50;
    float timeLimit = 600;        // seconds; then the team with more knockouts wins
    float respawnSeconds = 4;     // after being knocked out, unless a teammate carries you home first
    float spawnGuard = 2;         // seconds you can't be hurt after coming back, ended by firing
    float longshotReturn = 30;    // seconds after its holder loses it, a new Longshot is on the roof
};

// Search and destroy.
struct DemolitionRules {
    int swapAfter = 4;            // rounds; then attackers and defenders change over
    float plantSeconds = 4;       // holding use, standing still on a site, with the charge
    float defuseSeconds = 7;      // holding use, standing still beside it. Letting go starts again
    float fuseSeconds = 40;       // from the plant to the blast
    float carryReach = 1.2f;      // metres: walk this close to a dropped charge to take it
    float defuseReach = 1.6f;     // metres from the charge
    float stillSpeed = 1.0f;      // m/s: moving faster than this stops a plant or a defuse
};

struct MatchConfig {
    GameMode mode = GameMode::Arena;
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
    DeathmatchRules deathmatch;
    DemolitionRules demolition;
};
// The rules for a mode: the default config with what that mode changes filled in.
MatchConfig configFor(GameMode mode);

// Team deathmatch has one Countdown, then stays Live until MatchOver: it has no rounds.
enum class Phase { Countdown, Live, RoundOver, MatchOver };
enum class RoundEnd { None, Elimination, Time, Draw, Detonated, Defused, KnockoutLimit };

// The search and destroy charge.
struct Charge {
    enum class State { Carried, Dropped, Planted, Defused, Detonated };
    State state = State::Carried;
    int carrier = -1;             // while carried
    Vec3 position;                // where it lies once dropped or planted
    int site = -1;                // where it was planted: 0 for A, 1 for B
    float fuse = 0;               // seconds left once planted
    int worker = -1;              // who is planting or defusing it right now
    float progress = 0;           // seconds of that
    float plantedAt = 0;          // match time
};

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
    // In the loadout phase, or any time in team deathmatch while standing in your spawn room.
    bool canChoose(int fighter) const;
    bool canChoose() const { return config.chooseAnytime || phase == Phase::Countdown; }
    // Search and destroy: which team attacks this round, and whether `fighter` is on a site.
    int attackers() const;
    int siteAt(Vec3 feet) const;  // 0 for A, 1 for B, or -1
    // Team deathmatch: seconds until a knocked-out fighter comes back, or 0.
    float respawnIn(int fighter) const { return respawnIn_[static_cast<std::size_t>(fighter)]; }
    bool deathmatch() const { return config.mode == GameMode::Deathmatch; }
    bool demolition() const { return config.mode == GameMode::SearchAndDestroy; }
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
    Charge charge;                               // search and destroy only
    int attackSite = 0;                          // where the attacking bots are going this round
    int wipedTeam = -1;                          // the team that was just all knocked out, for a banner
    float wipedAt = -100;                        // match time of that

private:
    void startRound();
    void endRound(int winner, RoundEnd why);
    void updateIntel();
    void updateLongshot();
    void updateRevives();
    void updateRespawns();
    void updateCharge();
    void checkEnd();
    BotOrders ordersFor(int fighter) const;
    std::optional<Vec3> rescueFor(int fighter) const;
    std::optional<Vec3> standingSpot(const Fallen& banana) const;
    void holdInSpawn();

    std::vector<std::unique_ptr<ArenaBot>> bots_;
    // Where a bot can stand to pick up each fighter's banana, worked out once when it settles.
    std::vector<std::optional<Vec3>> spots_;
    std::vector<bool> spotKnown_;
    std::vector<float> respawnIn_;       // team deathmatch
    std::vector<float> sinceSpawn_;      // per fighter, for the bots' lanes in team deathmatch
    std::uint64_t seed_ = 0;
    float longshotGone_ = 0;             // team deathmatch: seconds since its holder lost it
};

}  // namespace sim
