#pragma once
// What several test files share.
#include <doctest.h>

#include <memory>
#include <utility>

#include "../src/sim/arena.hpp"
#include "../src/sim/bot.hpp"
#include "../src/sim/match.hpp"

using namespace sim;
using doctest::Approx;

inline Command walk(bool sprint = false, bool crouch = false) {
    Command c;
    c.forward = 1;  // yaw 0, so this is -Z
    c.sprint = sprint;
    c.crouch = crouch;
    return c;
}

inline void run(Body& b, const Command& c, const std::vector<Box>& solids, float seconds) {
    const MoveTuning tuning;
    for (int i = 0; i < static_cast<int>(seconds / kStep + 0.5f); ++i) updateMovement(b, c, solids, tuning, kStep);
}

inline float speedOf(const Body& b) { return length(horizontal(b.velocity)); }

// Steps one body with a command chosen fresh each step.
template <typename Choose>
inline void drive(Body& b, const std::vector<Box>& solids, const std::vector<Ramp>& ramps, float seconds,
           Choose choose, const MoveTuning& tuning = {}) {
    for (int i = 0; i < static_cast<int>(seconds / kStep + 0.5f); ++i)
        updateMovement(b, choose(b), solids, ramps, tuning, kStep);
}

inline Body standingAt(Vec3 p) {
    Body b;
    b.position = p;
    run(b, Command{}, makeDuelField(), 0.1f);  // settle onto the floor
    return b;
}

inline const ArenaMap& bananaworks() {
    static const ArenaMap map = makeBananaworks();
    return map;
}
inline const NavGraph& bananaworksNav() {
    static const NavGraph nav = NavGraph::build(bananaworks());
    return nav;
}

inline std::shared_ptr<const NavGraph> sharedNav() {
    static const auto nav = std::make_shared<const NavGraph>(bananaworksNav());
    return nav;
}
