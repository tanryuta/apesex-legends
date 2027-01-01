// 3v3 rules: loadouts, rounds and the Longshot.
#include "helpers.hpp"

TEST_CASE("arena: in the loadout phase you can walk about your spawn room but not leave it") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 1, std::vector<bool>(6, false));
    std::vector<Command> run(6, walk(true));
    for (std::size_t i = 0; i < 6; ++i) run[i].yaw = bananaworks().spawnYaw[i < 3 ? 0 : 1];  // at the Packhouse
    for (int i = 0; i < 60 * 3; ++i) m.step(run);
    CHECK(m.phase == Phase::Countdown);
    CHECK(length(m.world.fighters[0].body.position - bananaworks().spawns[0][0]) > 1);  // it moved
    for (int i = 0; i < 6; ++i) {
        const Fighter& f = m.world.fighters[static_cast<std::size_t>(i)];
        CHECK(bananaworks().inSpawnRoom(f.team, f.body.position));
    }
    while (m.phase == Phase::Countdown) m.step(run);
    for (int i = 0; i < 60 * 2; ++i) m.step(run);
    CHECK(m.phase == Phase::Live);
    CHECK_FALSE(bananaworks().inSpawnRoom(0, m.world.fighters[0].body.position));
}

TEST_CASE("arena: weapons are free, one in each slot, and yours until you change them") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 1, std::vector<bool>(6, false));
    Fighter& f = m.world.fighters[0];
    CHECK(f.primary == kCarbine);
    CHECK(f.secondary == kPeashooter);
    CHECK(m.choose(0, kSmg));
    CHECK(f.primary == kSmg);
    CHECK_FALSE(f.owns(kCarbine));         // it took the Carbine's place
    CHECK(m.choose(0, kHandCannon));
    CHECK(f.secondary == kHandCannon);
    CHECK_FALSE(f.owns(kPeashooter));
    CHECK(f.owns(f.lastGun));
    CHECK_FALSE(m.choose(0, kHandCannon));  // already carried
    CHECK_FALSE(m.choose(0, kBanana));      // always carried
    CHECK_FALSE(m.choose(0, kLongshot));    // only from the roof

    while (m.phase == Phase::Countdown) m.step({});
    CHECK_FALSE(m.choose(0, kCarbine));     // too late for this round
    // Knocked out, you still have your choice next round.
    for (int i = 0; i < 3; ++i) applyDamage(m.world.fighters[static_cast<std::size_t>(i)].health, 1000);
    while (m.round == 1) m.step({});
    CHECK(f.primary == kSmg);
    CHECK(f.secondary == kHandCannon);
    CHECK(f.activeGun == kSmg);
}

TEST_CASE("arena: both teams' bots bring the same weapons") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 2, {});
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(m.world.fighters[i].primary == m.world.fighters[i + 3].primary);
        CHECK(m.world.fighters[i].secondary == m.world.fighters[i + 3].secondary);
    }
}

TEST_CASE("arena: a round ends when a team is out, and the next one starts fresh") {
    MatchConfig config;
    config.countdownSeconds = 0.1f;
    Match m(bananaworks(), sharedNav(), config, 1, std::vector<bool>(6, false));
    while (m.phase == Phase::Countdown) m.step({});
    m.world.doors[0].open = 1;
    for (int i = 3; i < 6; ++i) applyDamage(m.world.fighters[static_cast<std::size_t>(i)].health, 1000);
    m.step({});
    CHECK(m.phase == Phase::RoundOver);
    CHECK(m.lastEnd == RoundEnd::Elimination);
    CHECK(m.score[0] == 1);
    while (m.phase == Phase::RoundOver) m.step({});
    CHECK(m.round == 2);
    CHECK(m.world.doors[0].open == 0);
    CHECK(m.aliveOn(1) == 3);
}

TEST_CASE("arena: out of time, the team with more health left wins, and equal health is a draw") {
    for (const bool hurt : {true, false}) {
        MatchConfig config;
        config.countdownSeconds = 0.1f;
        config.roundSeconds = 1;
        Match m(bananaworks(), sharedNav(), config, 1, std::vector<bool>(6, false));
        while (m.phase == Phase::Countdown) m.step({});
        if (hurt) applyDamage(m.world.fighters[0].health, 20);
        while (m.phase == Phase::Live) m.step({});
        CHECK(m.lastEnd == (hurt ? RoundEnd::Time : RoundEnd::Draw));
        CHECK(m.lastWinner == (hurt ? 1 : -1));
    }
}

TEST_CASE("arena: bots play a whole match through the building and someone wins") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 3, {});
    int steps = 0;
    for (; steps < 60 * 60 * 10 && m.phase != Phase::MatchOver; ++steps) m.step({});
    REQUIRE(m.phase == Phase::MatchOver);
    CHECK(std::max(m.score[0], m.score[1]) == MatchConfig{}.roundsToWin);
    CHECK(m.feed.size() >= 4);
}

namespace {

Match longshotMatch() {
    static const ArenaMap map = makeBananaworks();
    static const auto nav = std::make_shared<const NavGraph>(NavGraph::build(map));
    MatchConfig config;
    config.countdownSeconds = 0.1f;
    return Match(map, nav, config, 3, std::vector<bool>(6, false));
}

}  // namespace

TEST_CASE("arena: the Longshot appears on the roof, is picked up, and is dropped when empty") {
    Match m = longshotMatch();
    std::vector<Command> idle(6);
    while (m.phase != Phase::Live) m.step(idle);
    CHECK(m.longshot == Match::Longshot::Waiting);
    // Nobody can pull it out before they have it.
    std::vector<Command> pick(6);
    pick[0].selectWeapon = kLongshot;
    m.step(pick);
    CHECK(m.world.fighters[0].activeGun != kLongshot);

    while (m.roundClock < m.config.longshotAt + 0.1f) m.step(idle);
    CHECK(m.longshot == Match::Longshot::Ready);
    Fighter& f = m.world.fighters[0];
    f.body.position = m.map.longshotSpot + Vec3{0.3f, 0.05f, 0};
    m.step(idle);
    REQUIRE(m.longshot == Match::Longshot::Taken);
    CHECK(m.longshotTakenBy == 0);
    CHECK(f.hasLongshot());
    CHECK_FALSE(f.owns(kCarbine));  // it is your primary for now
    CHECK(f.activeGun == kLongshot);
    CHECK(m.feed.back().victim == -1);

    // Four shots, then it is gone and you are back on your own gun.
    std::vector<Command> fire(6);
    fire[0].fire = true;
    fire[0].pitch = radians(60);  // into the sky
    for (int i = 0; i < 60 * 8; ++i) m.step(fire);
    CHECK(f.primary == kCarbine);
    CHECK(f.activeGun == kCarbine);
    CHECK(f.stats.shotsFired > 4);  // kept shooting with the next gun

    // Coming back for a new round, nobody holds it, even if they died with it out.
    m.world.give(1, kLongshot);
    m.world.respawn(1, {0, 1, 30}, 0);
    CHECK_FALSE(m.world.fighters[1].hasLongshot());
    CHECK(m.world.fighters[1].activeGun != kLongshot);
}

TEST_CASE("arena: waiting out the loadout phase is not being stuck") {
    Match m(bananaworks(), sharedNav(), MatchConfig{}, 4, {});
    while (m.phase == Phase::Countdown) m.step({});
    for (int i = 0; i < 6; ++i) CHECK(m.bot(i)->timesStuck() == 0);
}
