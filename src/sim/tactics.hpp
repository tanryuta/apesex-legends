#pragma once
// What a bot decides to do, kept apart from how it does it. scorePlans() is a plain
// function from "what I know" to "how good is each plan", so every opinion the bots hold
// about the game is on one screen, and a test can check each one without running a match.
//
// The approach is called utility AI: every plan gets a score and the best one wins. The
// alternative, a chain of if/else, needs its order rethought for every new rule.
#include <array>
#include <optional>
#include <vector>

#include "nav.hpp"

namespace sim {

enum class Plan { Hunt, Fight, Retreat, Regroup, Pickup, Rescue, Count };
inline constexpr std::size_t kPlans = static_cast<std::size_t>(Plan::Count);
const char* planName(Plan p);

// Everything a decision may use. It holds only things a player could know: what is in
// view, what teammates have called out, and the HUD.
struct Situation {
    float health = 1;              // 0 to 1
    float ammo = 1;                // 0 to 1, of the gun in hand
    bool enemyVisible = false;
    float enemyDistance = 100;
    bool enemyHurt = false;        // their health is under kHurt
    int enemiesSeen = 0;           // in view right now
    int alliesClose = 0;           // living teammates within kSupportRange
    int aliveUs = 3, aliveThem = 3;
    float sinceHurt = 100;         // seconds
    bool coverKnown = false;       // there is a hiding spot to run to
    bool retreatReady = true;      // hasn't retreated too recently
    bool rescueMine = false;       // it is this bot's job to bring a teammate back
    bool carrying = false;         // a teammate's banana is in its hands
    bool pickupMine = false;       // it is this bot's job to take the power weapon
    bool objectiveMine = false;    // ...or to carry, plant or defuse the charge
};

// Below this share of health a fighter counts as hurt: worth finishing off, or worth
// pulling back to heal (health comes back after kRegenDelay without a hit).
inline constexpr float kHurt = 0.6f;
inline constexpr float kSupportRange = 9.0f;   // metres; close enough to help in a fight
inline constexpr float kCoverRun = 4.0f;       // metres; the furthest a bot will run for cover

using PlanScores = std::array<float, kPlans>;
PlanScores scorePlans(const Situation& s);

// Picks the best plan, leaning towards the current one. Without the lean, two plans with
// nearly equal scores would swap every moment and the bot would dither in a doorway.
Plan choosePlan(const PlanScores& scores, Plan current, float heldFor);

// The closest place, by walking distance, that none of `threatEyes` can see. It never picks
// a spot that means running at the nearest threat. Empty if there is none within maxCost.
std::optional<Vec3> findHidingSpot(const World& world, const NavGraph& nav, Vec3 feet,
                                   const std::vector<Vec3>& threatEyes, float maxCost);

}  // namespace sim
