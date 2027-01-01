// The map, and the bots' map of it.
#include "helpers.hpp"

namespace {
bool sameBox(const Box& a, const Box& b) {
    return length(a.min - b.min) < 1e-3f && length(a.max - b.max) < 1e-3f;
}
}  // namespace

TEST_CASE("map: Bananaworks is the same for both teams (half-turn symmetry)") {
    const ArenaMap& m = bananaworks();
    for (const Box& b : m.solids) {
        const Box twin{{-b.max.x, b.min.y, -b.max.z}, {-b.min.x, b.max.y, -b.min.z}};
        bool found = false;
        for (const Box& other : m.solids) found = found || sameBox(other, twin);
        CHECK(found);
    }
    REQUIRE(m.spawns[0].size() == 3);
    REQUIRE(m.spawns[1].size() == 3);
}

TEST_CASE("map: spawns are clear, and doors fit their doorways") {
    const ArenaMap& m = bananaworks();
    for (const auto& team : m.spawns)
        for (const Vec3 p : team) {
            Body b;
            b.position = p;
            for (const Box& s : m.solids) CHECK_FALSE(overlaps(b.bounds(), s));
        }
    for (const Door& d : m.doors) {
        Box shut = d.shutBox();
        shut.min = shut.min + Vec3{0.01f, 0.01f, 0.01f};
        shut.max = shut.max - Vec3{0.01f, 0.01f, 0.01f};
        for (const Box& s : m.solids) CHECK_FALSE(overlaps(shut, s));
    }
}

TEST_CASE("nav: both teams start their routes from the same place, mirrored") {
    for (std::size_t i = 0; i < 3; ++i) {
        const auto start = [&](std::size_t team) {
            return bananaworksNav().nodes[static_cast<std::size_t>(bananaworksNav().nearest(bananaworks().spawns[team][i]))].position;
        };
        const Vec3 west = start(0), east = start(1);
        CHECK(length(west - Vec3{-east.x, east.y, -east.z}) < 0.01f);
    }
}

TEST_CASE("nav: every floor and the roof can be reached from both spawns") {
    const ArenaMap& m = bananaworks();
    const NavGraph& nav = bananaworksNav();
    for (int team = 0; team < 2; ++team) {
        const int start = nav.nearest(m.spawns[static_cast<std::size_t>(team)][0]);
        REQUIRE(start >= 0);
        const auto seen = nav.reachable(start);
        for (const Vec3 goal : {Vec3{3, 3.7f, 3}, Vec3{0, 7.3f, 4}, Vec3{-6, 3.7f, -4.5f},
                                m.spawns[static_cast<std::size_t>(1 - team)][1], Vec3{6.5f, 3.7f, 4.5f}}) {
            const int node = nav.nearest(goal);
            REQUIRE(node >= 0);
            CHECK(std::fabs(nav.nodes[static_cast<std::size_t>(node)].position.y - goal.y) < 0.5f);
            CHECK(seen[static_cast<std::size_t>(node)]);
        }
    }
}

TEST_CASE("nav: paths use the ropes and the climbs when they are quicker") {
    const ArenaMap& m = bananaworks();
    const NavGraph& nav = bananaworksNav();
    const auto route = nav.path(nav.nearest({-2.5f, 0, 9}), nav.nearest({-2.5f, 7.3f, 5}));
    REQUIRE(route.size() >= 2);
    bool roped = false;
    for (std::size_t i = 0; i + 1 < route.size(); ++i)
        if (const NavLink* l = nav.link(route[i], route[i + 1])) roped = roped || l->move == NavMove::Rope;
    CHECK(roped);
    (void)m;
}

TEST_CASE("nav: the Longshot spot on the roof can be reached from both spawns") {
    const ArenaMap map = makeBananaworks();
    const NavGraph nav = NavGraph::build(map);
    const int goal = nav.nearest(map.longshotSpot);
    REQUIRE(goal >= 0);
    for (int team = 0; team < 2; ++team) {
        const int from = nav.nearest(map.spawns[static_cast<std::size_t>(team)][0]);
        CHECK_FALSE(nav.path(from, goal).empty());
    }
}
