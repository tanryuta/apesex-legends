#include "tactics.hpp"

#include <algorithm>
#include <limits>
#include <queue>
#include <unordered_map>

namespace sim {

const char* planName(Plan p) {
    static const char* const names[] = {"hunt", "fight", "retreat", "regroup", "pickup", "rescue"};
    return names[static_cast<std::size_t>(p)];
}

PlanScores scorePlans(const Situation& s) {
    PlanScores score{};
    const auto at = [&](Plan p) -> float& { return score[static_cast<std::size_t>(p)]; };
    // Guns on our side of this fight minus guns on theirs. 0 is an even one on one.
    const int numbers = s.enemiesSeen > 0 ? 1 + s.alliesClose - s.enemiesSeen : 0;

    // Hunt: the fallback. Anything with a real reason beats it.
    at(Plan::Hunt) = 0.30f;

    // Fight: anyone in view is worth shooting. More so with help, and more so once they are
    // hurt, because then you are the one ahead.
    if (s.enemyVisible) {
        at(Plan::Fight) = 0.60f + 0.10f * static_cast<float>(std::clamp(numbers, -2, 2));
        if (s.enemyHurt) at(Plan::Fight) += 0.25f;
        // Turning your back this close just gets you shot in it.
        if (s.enemyDistance < 5) at(Plan::Fight) += 0.20f;
    }

    // Retreat: only when outnumbered, with cover a few steps away. A fight is over in about a
    // second, so a long run means dying with your back turned, and leaving an even fight
    // turns a teammate's one on one into a one on two. In bot matches, bots that ran
    // up to 16 m whenever they were hurt lost to bots that never ran. With these limits a
    // retreat is rare.
    const bool pressured = s.enemyVisible || s.sinceHurt < 1.5f;
    if (pressured && numbers < 0 && s.coverKnown && s.retreatReady) {
        at(Plan::Retreat) = s.health < kHurt ? 0.75f : 0.0f;
        at(Plan::Retreat) += 0.25f * (1 - s.health);
        if (s.ammo <= 0) at(Plan::Retreat) += 0.15f;
        if (s.enemyVisible && s.enemyHurt) at(Plan::Retreat) -= 0.40f;  // finish it instead
    }

    // Regroup: alone with fewer players left than them, go and stand with someone. Only when
    // behind: bots that always stuck together won more rounds, but all three followed the
    // one climbing for the Longshot, and 95% of deaths moved to the roof. A stronger bot that
    // empties most of the map is a worse opponent.
    if (!s.enemyVisible && s.alliesClose == 0 && s.aliveUs > 1 && s.aliveUs < s.aliveThem)
        at(Plan::Regroup) = 0.60f;

    if (s.pickupMine) at(Plan::Pickup) = 0.55f;
    // Search and destroy: the charge is the round. It beats regrouping and an even fight at range,
    // but not a fight up close or against someone hurt.
    if (s.objectiveMine) at(Plan::Pickup) = 0.72f;

    // Rescue: a third gun is worth more than the Longshot or standing together. Not with an enemy
    // in view, because it means putting the gun away; but once the banana is in hand, keep running
    // unless they are close enough to make that hopeless.
    if (s.rescueMine && !s.enemyVisible) at(Plan::Rescue) = 0.70f;
    if (s.carrying && s.enemyVisible && s.enemyDistance > 16) at(Plan::Rescue) = 0.95f;
    return score;
}

Plan choosePlan(const PlanScores& scores, Plan current, float heldFor) {
    constexpr float kLoyalty = 0.08f;       // a rival must be this much better
    constexpr float kNewPlanLoyalty = 0.25f; // and much better in the first moments
    constexpr float kSettle = 0.6f;         // seconds

    std::size_t best = static_cast<std::size_t>(current);
    float bestScore = scores[best] > 0 ? scores[best] + (heldFor < kSettle ? kNewPlanLoyalty : kLoyalty) : 0;
    for (std::size_t i = 0; i < kPlans; ++i)
        if (scores[i] > bestScore) {
            best = i;
            bestScore = scores[i];
        }
    return static_cast<Plan>(best);
}

std::optional<Vec3> findHidingSpot(const World& world, const NavGraph& nav, Vec3 feet,
                                   const std::vector<Vec3>& threatEyes, float maxCost) {
    const int start = nav.nearest(feet);
    if (start < 0 || threatEyes.empty()) return std::nullopt;
    const auto nearestThreat = [&](Vec3 p) {
        float d = std::numeric_limits<float>::max();
        for (const Vec3 eye : threatEyes) d = std::min(d, length(eye - p));
        return d;
    };
    const float distanceNow = nearestThreat(feet);

    // Dijkstra's algorithm. It visits points in order of walking distance, so the first
    // hidden one it reaches is the closest, and the search can stop there.
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    std::unordered_map<int, float> cost{{start, 0.0f}};
    open.push({0, start});
    while (!open.empty()) {
        const auto [here, i] = open.top();
        open.pop();
        if (here > cost[i]) continue;
        const Vec3 p = nav.nodes[static_cast<std::size_t>(i)].position;
        const bool closing = nearestThreat(p) < distanceNow - 1.5f;
        if (!closing) {
            bool hidden = true;
            for (const Vec3 eye : threatEyes)
                // Head and waist: hidden means no part worth shooting is showing.
                for (const float h : {1.65f, 0.9f}) hidden = hidden && !world.canSee(eye, p + Vec3{0, h, 0});
            if (hidden) return p;
        }
        if (closing) continue;  // don't look for cover beyond the person shooting at you
        for (const NavLink& l : nav.links[static_cast<std::size_t>(i)]) {
            // Climbs and ropes are slow and leave you hanging in the open.
            if (l.move != NavMove::Walk && l.move != NavMove::Drop) continue;
            const float c = here + l.cost;
            const auto known = cost.find(l.to);
            if (c > maxCost || (known != cost.end() && known->second <= c)) continue;
            cost[l.to] = c;
            open.push({c, l.to});
        }
    }
    return std::nullopt;
}

}  // namespace sim
