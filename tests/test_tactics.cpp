// How bots decide what to do.
#include "helpers.hpp"

namespace {
Plan bestPlan(const Situation& s, Plan current = Plan::Hunt) { return choosePlan(scorePlans(s), current, 10); }

Situation outnumbered() {
    Situation s;
    s.enemyVisible = true;
    s.enemyDistance = 12;
    s.enemiesSeen = 2;
    s.health = 0.4f;
    s.sinceHurt = 0.2f;
    s.coverKnown = true;
    return s;
}
}  // namespace

TEST_CASE("tactics: with nothing going on, hunt; with an enemy in view, fight") {
    Situation s;
    s.alliesClose = 1;
    CHECK(bestPlan(s) == Plan::Hunt);
    s.enemyVisible = true;
    s.enemiesSeen = 1;
    s.enemyDistance = 15;
    CHECK(bestPlan(s) == Plan::Fight);
}

TEST_CASE("tactics: retreat when outnumbered and hurt, with cover close by") {
    CHECK(bestPlan(outnumbered(), Plan::Fight) == Plan::Retreat);
    Situation s = outnumbered();
    s.coverKnown = false;
    CHECK(bestPlan(s, Plan::Fight) == Plan::Fight);  // nowhere to go
    s = outnumbered();
    s.enemiesSeen = 1;
    CHECK(bestPlan(s, Plan::Fight) == Plan::Fight);  // an even fight: stay in it
    s = outnumbered();
    s.enemyHurt = true;
    CHECK(bestPlan(s, Plan::Fight) == Plan::Fight);  // they are as hurt as you: finish it
    s = outnumbered();
    s.retreatReady = false;
    CHECK(bestPlan(s, Plan::Fight) == Plan::Fight);  // only just came out of cover
}

TEST_CASE("tactics: a bot on its own goes back to its team, unless it is the last one") {
    Situation s;
    s.aliveUs = 2;
    CHECK(bestPlan(s) == Plan::Regroup);
    s.aliveUs = 1;
    CHECK(bestPlan(s) == Plan::Hunt);
}

TEST_CASE("tactics: a plan is kept when a rival is only slightly better") {
    PlanScores scores{};
    scores[static_cast<std::size_t>(Plan::Hunt)] = 0.50f;
    scores[static_cast<std::size_t>(Plan::Pickup)] = 0.54f;
    CHECK(choosePlan(scores, Plan::Hunt, 5) == Plan::Hunt);
    CHECK(choosePlan(scores, Plan::Pickup, 5) == Plan::Pickup);
    scores[static_cast<std::size_t>(Plan::Pickup)] = 0.70f;
    CHECK(choosePlan(scores, Plan::Hunt, 5) == Plan::Pickup);
    CHECK(choosePlan(scores, Plan::Hunt, 0.1f) == Plan::Hunt);  // only just chosen: give it a moment
}

TEST_CASE("tactics: a hiding spot is close, reachable and out of sight") {
    World w = bananaworks().makeWorld(1);
    const Vec3 feet{-16, 0, 0}, threat{-28, 1.65f, 0};
    const auto spot = findHidingSpot(w, bananaworksNav(), feet, {threat}, 20);
    REQUIRE(spot);
    CHECK_FALSE(w.canSee(threat, *spot + Vec3{0, 1.65f, 0}));
    CHECK_FALSE(w.canSee(threat, *spot + Vec3{0, 0.9f, 0}));
    CHECK_FALSE(bananaworksNav().path(bananaworksNav().nearest(feet), bananaworksNav().nearest(*spot)).empty());
    CHECK_FALSE(findHidingSpot(w, bananaworksNav(), feet, {}, 20));  // nobody to hide from
}

TEST_CASE("tactics: bots still use the whole map, not one favourite spot") {
    // A guard for a real mistake: a tactic that raised the win rate sent everyone to the roof.
    int roof = 0, deaths = 0;
    for (std::uint64_t seed = 1; seed <= 4; ++seed) {
        Match m(bananaworks(), sharedNav(), MatchConfig{}, seed, {});
        std::size_t seen = 0;
        for (int i = 0; i < 60 * 60 * 5 && m.phase != Phase::MatchOver; ++i) {
            m.step({});
            for (; seen < m.feed.size(); ++seen) {
                if (m.feed[seen].victim < 0) continue;
                ++deaths;
                roof += m.world.fighters[static_cast<std::size_t>(m.feed[seen].victim)].body.position.y > 7 ? 1 : 0;
            }
        }
    }
    REQUIRE(deaths > 40);
    CHECK(roof < deaths * 0.6f);
}
