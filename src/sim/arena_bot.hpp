#pragma once
#include <optional>
#include <vector>

#include "bot.hpp"
#include "nav.hpp"
#include "tactics.hpp"

namespace sim {

// Where a team last saw each enemy. Teammates share it, the way players call out.
struct Sighting {
    Vec3 position;
    float age = 1e9f;  // seconds since anyone on the team saw them
};

// What the match wants from a bot this step, besides staying alive.
struct BotOrders {
    std::optional<Vec3> zone;   // go and stand in the zone
    std::optional<Vec3> pickup; // go and take the power weapon
    const std::vector<Sighting>* intel = nullptr;
    Vec3 push;                  // where to head when there is nothing better to do
    // For the tactics (see tactics.hpp):
    float zoneOpensIn = 100;
    bool zoneOurs = false, zoneTheirs = false;
    Vec3 zoneSpot;              // this bot's place to stand in the zone
    bool inZone = false;        // is this bot in the zone now
};

// A bot for the arena. It aims like the duel bot (same Command, same recoil, same rules),
// and finds its way with the NavGraph: it opens doors, climbs, drops, rides ropes, and
// slide-hops down long straight runs.
class ArenaBot {
public:
    ArenaBot(BotConfig config, std::uint64_t seed) : config_(config), rng_(seed) {}

    Command think(const World& world, int self, const NavGraph& nav, const BotOrders& orders);
    void reset();

    const std::vector<int>& route() const { return route_; }
    int target() const { return target_; }
    int timesStuck() const { return stuckCount_; }
    Vec3 lastStuckAt() const { return stuckAt_; }
    Plan plan() const { return plan_; }

private:
    void aim(const Fighter& me, const Fighter& target, Command& cmd);
    Vec3 follow(const World& world, const Fighter& me, const NavGraph& nav, Vec3 goal, Command& cmd);
    void lookAlong(const Fighter& me, Vec3 direction, Command& cmd);
    int chooseTarget(const World& world, const Fighter& me) const;
    void chooseGun(const Fighter& me, float distance);
    void decide(const World& world, int self, const NavGraph& nav, const BotOrders& orders);
    bool doneHiding(const Fighter& me) const;
    Vec3 dodge(const Fighter& me, Vec3 enemy, Command& cmd);
    Vec3 carryOut(const World& world, int self, const NavGraph& nav, const BotOrders& orders, Command& cmd);
    Vec3 oldWay(const World& world, const Fighter& me, const NavGraph& nav, const BotOrders& orders, Command& cmd);

    BotConfig config_;
    Rng rng_;
    int target_ = -1;
    float visibleFor_ = 0;
    float strafeSign_ = 1, strafeTimer_ = 0;
    float errorYaw_ = 0, errorPitch_ = 0;
    int preferredGun_ = 0;
    float swapWait_ = 0;

    std::vector<int> route_;
    std::size_t next_ = 0;
    int goalNode_ = -1;
    float replanTimer_ = 0;
    float progressTimer_ = 0, bestDistance_ = 1e9f;
    int stuckCount_ = 0;
    Vec3 stuckAt_;
    float pulse_ = 0;  // for tapping keys: jump, use
    std::uint64_t variety_ = 1;

    // Tactics
    Plan plan_ = Plan::Hunt;
    float planAge_ = 0;
    float thinkTimer_ = 0;          // decisions happen a few times a second, not every step
    Vec3 cover_;
    float retreatCooldown_ = 0;
};

}  // namespace sim
