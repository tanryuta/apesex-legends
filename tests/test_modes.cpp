// The three game modes: Arena, team deathmatch and search and destroy. docs/GAME_MODES.md
// describes the rules these check.
#include "helpers.hpp"

namespace {

// A match in `mode` with nobody driving, past the loadout phase. Fighters 0 to 2 are west.
Match liveMatch(GameMode mode) {
    MatchConfig config = configFor(mode);
    config.countdownSeconds = 0.1f;
    Match m(bananaworks(), sharedNav(), config, 5, std::vector<bool>(6, false));
    while (m.phase != Phase::Live) m.step({});
    return m;
}

Fighter& fighter(Match& m, int i) { return m.world.fighters[static_cast<std::size_t>(i)]; }
void knockOut(Match& m, int i) { applyDamage(fighter(m, i).health, 1000); }
void seconds(Match& m, float s, const std::vector<Command>& all = std::vector<Command>(6)) {
    for (int k = 0; k < static_cast<int>(s / kStep + 0.5f); ++k) m.step(all);
}
void hold(Match& m, int i, const Command& c, float s) {
    std::vector<Command> all(6);
    all[static_cast<std::size_t>(i)] = c;
    seconds(m, s, all);
}
Command use() {
    Command c;
    c.use = true;
    return c;
}
Command take(int weapon) {
    Command c;
    c.selectWeapon = weapon;
    return c;
}
void put(Match& m, int i, Vec3 p) {
    fighter(m, i).body.position = p;
    fighter(m, i).body.velocity = {};
}

// Fighter `attacker` knocks out `victim` with one banana swing, as a real knockout, so the match
// sees it. They stand in the open yard, the attacker facing the victim.
void swingKnockout(Match& m, int attacker, int victim) {
    put(m, attacker, {-24, 0.01f, 3});
    put(m, victim, {-24, 0.01f, 1.8f});
    fighter(m, victim).health.health = 10;
    fighter(m, victim).health.guard = 0;
    hold(m, attacker, take(kBanana), 0.7f);
    Command swing;
    swing.fire = true;
    hold(m, attacker, swing, 0.3f);
}

}  // namespace

TEST_CASE("modes: each mode's rules start from the defaults and change only what the mode needs") {
    CHECK(configFor(GameMode::Arena).roundsToWin == MatchConfig{}.roundsToWin);
    CHECK(configFor(GameMode::Arena).mode == GameMode::Arena);
    CHECK(configFor(GameMode::Deathmatch).deathmatch.knockoutsToWin == 50);
    CHECK(configFor(GameMode::SearchAndDestroy).roundsToWin == 5);
    CHECK(std::string(modeName(GameMode::SearchAndDestroy)) == "Search and destroy");
}

TEST_CASE("modes: the two sites are on the line between the spawns, the same walk from both") {
    const ArenaMap& map = bananaworks();
    for (int site = 0; site < 2; ++site) {
        const Vec3 spot = map.siteSpot(site);
        CHECK(std::fabs(spot.x) < 0.01f);
        const auto middle = [&](int team) {
            const Box& r = map.spawnRooms[static_cast<std::size_t>(team)];
            return Vec3{(r.min.x + r.max.x) / 2, 0, (r.min.z + r.max.z) / 2};
        };
        const float west = length(horizontal(spot - middle(0))), east = length(horizontal(spot - middle(1)));
        CHECK(west == Approx(east).epsilon(0.01));
        // Bots can stand on it.
        const NavNode& n = bananaworksNav().nodes[static_cast<std::size_t>(bananaworksNav().nearest(spot))];
        CHECK(length(horizontal(n.position - spot)) < 0.6f);
    }
    CHECK(map.siteSpot(1).z == Approx(-map.siteSpot(0).z));
}

// ---- Team deathmatch ---------------------------------------------------------------------

TEST_CASE("tdm: a knockout scores for the other team and never ends a round") {
    Match m = liveMatch(GameMode::Deathmatch);
    swingKnockout(m, 0, 3);
    CHECK_FALSE(fighter(m, 3).health.alive());
    CHECK(m.score[0] == 1);
    CHECK(m.score[1] == 0);
    for (const int i : {3, 4, 5}) knockOut(m, i);  // a whole team down is no round win here
    seconds(m, 0.5f);
    CHECK(m.phase == Phase::Live);
    CHECK(m.round == 1);
}

TEST_CASE("tdm: you come back at your own spawn after the respawn time, guarded for a moment") {
    Match m = liveMatch(GameMode::Deathmatch);
    const DeathmatchRules& r = m.config.deathmatch;
    put(m, 4, {10, 0.01f, 10});
    knockOut(m, 4);
    seconds(m, r.respawnSeconds - 0.2f);
    CHECK_FALSE(fighter(m, 4).health.alive());
    CHECK(m.respawnIn(4) > 0);
    seconds(m, 0.4f);
    REQUIRE(fighter(m, 4).health.alive());
    CHECK(bananaworks().inSpawnRoom(1, fighter(m, 4).body.position));
    CHECK(fighter(m, 4).health.guard > 0);
    CHECK(applyDamage(fighter(m, 4).health, 50) == 0);  // guarded
    seconds(m, r.spawnGuard);
    CHECK(fighter(m, 4).health.guard == 0);
    CHECK(applyDamage(fighter(m, 4).health, 50) == 50);
}

TEST_CASE("tdm: shooting gives up the spawn guard") {
    Match m = liveMatch(GameMode::Deathmatch);
    knockOut(m, 1);
    seconds(m, m.config.deathmatch.respawnSeconds + 0.1f);
    REQUIRE(fighter(m, 1).health.guard > 0);
    Command fire;
    fire.fire = true;
    fire.yaw = fighter(m, 1).yaw;
    hold(m, 1, fire, 0.1f);
    CHECK(fighter(m, 1).health.guard == 0);
}

TEST_CASE("tdm: the first team to the knockout limit wins") {
    Match m = liveMatch(GameMode::Deathmatch);
    m.score = {49, 12};
    swingKnockout(m, 0, 3);
    CHECK(m.phase == Phase::MatchOver);
    CHECK(m.lastWinner == 0);
    CHECK(m.lastEnd == RoundEnd::KnockoutLimit);
}

TEST_CASE("tdm: at the time limit the team with more knockouts wins, or it is a draw") {
    for (const bool level : {false, true}) {
        MatchConfig config = configFor(GameMode::Deathmatch);
        config.countdownSeconds = 0.1f;
        config.deathmatch.timeLimit = 3;
        Match m(bananaworks(), sharedNav(), config, 5, std::vector<bool>(6, false));
        m.score = {level ? 7 : 5, 7};
        seconds(m, 3.5f);
        CHECK(m.phase == Phase::MatchOver);
        CHECK(m.lastWinner == (level ? -1 : 1));
        CHECK(m.lastEnd == (level ? RoundEnd::Draw : RoundEnd::Time));
    }
}

TEST_CASE("tdm: change weapons in your spawn room at any time, and nowhere else") {
    Match m = liveMatch(GameMode::Deathmatch);
    put(m, 0, bananaworks().spawns[0][0]);
    CHECK(m.canChoose(0));
    CHECK(m.choose(0, kSmg));
    CHECK(fighter(m, 0).primary == kSmg);
    put(m, 0, {-20, 0.01f, 0});
    CHECK_FALSE(m.canChoose(0));
    CHECK_FALSE(m.choose(0, kScattergun));
    // Arena only lets you choose in the loadout phase.
    Match arena = liveMatch(GameMode::Arena);
    put(arena, 0, bananaworks().spawns[0][0]);
    CHECK_FALSE(arena.canChoose(0));
}

TEST_CASE("tdm: a new Longshot comes back to the roof after its holder loses it") {
    Match m = liveMatch(GameMode::Deathmatch);
    seconds(m, m.config.longshotAt + 0.1f);
    REQUIRE(m.longshot == Match::Longshot::Ready);
    put(m, 0, m.map.longshotSpot);
    seconds(m, 0.1f);
    REQUIRE(m.longshot == Match::Longshot::Taken);
    knockOut(m, 0);
    seconds(m, m.config.deathmatch.longshotReturn - 1);
    CHECK(m.longshot == Match::Longshot::Taken);
    seconds(m, 1.5f);
    CHECK(m.longshot == Match::Longshot::Ready);
}

TEST_CASE("tdm: bot matches end at the knockout limit with both teams scoring") {
    Match m(bananaworks(), sharedNav(), configFor(GameMode::Deathmatch), 3, {});
    for (int s = 0; s < 60 * 60 * 11 && m.phase != Phase::MatchOver; ++s) m.step({});
    CHECK(m.phase == Phase::MatchOver);
    CHECK(std::max(m.score[0], m.score[1]) == 50);
    CHECK(std::min(m.score[0], m.score[1]) > 10);
}

// ---- Search and destroy ------------------------------------------------------------------

TEST_CASE("snd: west attacks for the first four rounds, then east, and an attacker has the charge") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    CHECK(m.attackers() == 0);
    CHECK(m.charge.state == Charge::State::Carried);
    CHECK(m.teamOf(m.charge.carrier) == 0);
    m.round = 5;
    CHECK(m.attackers() == 1);
    m.round = 4;
    CHECK(m.attackers() == 0);
    m.round = 9;
    CHECK(m.attackers() == 0);  // overtime swaps again
}

TEST_CASE("snd: planting takes four seconds of holding use, standing still on a site") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    const int c = m.charge.carrier;
    const float plant = m.config.demolition.plantSeconds;
    put(m, c, {-20, 0.01f, 0});  // off site: nothing
    hold(m, c, use(), plant + 0.5f);
    CHECK(m.charge.state == Charge::State::Carried);

    put(m, c, m.map.siteSpot(0) + Vec3{0, 0.01f, 0});
    hold(m, c, use(), plant - 0.5f);
    CHECK(m.charge.state == Charge::State::Carried);
    CHECK(m.charge.progress > 0);
    hold(m, c, {}, 0.1f);  // letting go starts it again
    CHECK(m.charge.progress == 0);
    hold(m, c, use(), plant - 0.1f);
    CHECK(m.charge.state == Charge::State::Carried);
    hold(m, c, use(), 0.2f);
    CHECK(m.charge.state == Charge::State::Planted);
    CHECK(m.charge.site == 0);
    CHECK(m.charge.fuse > 0);
}

TEST_CASE("snd: walking about while planting stops it") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    const int c = m.charge.carrier;
    put(m, c, m.map.siteSpot(1) + Vec3{2, 0.01f, 0});
    Command walking = use();
    walking.strafe = 1;  // along the site
    hold(m, c, walking, 0.5f);
    CHECK(m.charge.progress == 0);
}

TEST_CASE("snd: a knocked-out carrier drops the charge, and only an attacker can take it") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    const int c = m.charge.carrier;
    put(m, c, {-24, 0.01f, 3});
    knockOut(m, c);
    seconds(m, 0.1f);
    REQUIRE(m.charge.state == Charge::State::Dropped);
    CHECK(std::fabs(m.charge.position.y) < 0.02f);

    put(m, 4, m.charge.position + Vec3{0.3f, 0.01f, 0});  // a defender over it: nothing
    seconds(m, 0.2f);
    CHECK(m.charge.state == Charge::State::Dropped);
    put(m, 4, {20, 0.01f, 0});
    const int mate = c == 0 ? 1 : 0;
    put(m, mate, m.charge.position + Vec3{0.3f, 0.01f, 0});
    seconds(m, 0.1f);
    CHECK(m.charge.state == Charge::State::Carried);
    CHECK(m.charge.carrier == mate);
}

TEST_CASE("snd: a charge dropped in the air lands on the floor below") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    const int c = m.charge.carrier;
    put(m, c, {-24, 4, 3});
    knockOut(m, c);
    seconds(m, 0.05f);
    REQUIRE(m.charge.state == Charge::State::Dropped);
    CHECK(std::fabs(m.charge.position.y) < 0.02f);
}

namespace {
Match planted() {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    const int c = m.charge.carrier;
    put(m, c, m.map.siteSpot(0) + Vec3{0, 0.01f, 0});
    hold(m, c, use(), m.config.demolition.plantSeconds + 0.1f);
    REQUIRE(m.charge.state == Charge::State::Planted);
    return m;
}
}  // namespace

TEST_CASE("snd: the charge blows after the fuse and the attackers win the round") {
    Match m = planted();
    seconds(m, m.config.demolition.fuseSeconds - 0.5f);
    CHECK(m.phase == Phase::Live);
    seconds(m, 0.7f);
    CHECK(m.phase == Phase::RoundOver);
    CHECK(m.lastWinner == 0);
    CHECK(m.lastEnd == RoundEnd::Detonated);
    CHECK(m.score[0] == 1);
}

TEST_CASE("snd: defusing takes seven seconds of holding use beside it, and letting go starts again") {
    Match m = planted();
    const float defuse = m.config.demolition.defuseSeconds;
    put(m, 3, m.charge.position + Vec3{1, 0.01f, 0});
    hold(m, 3, use(), defuse - 1);
    CHECK(m.charge.state == Charge::State::Planted);
    CHECK(m.charge.worker == 3);
    hold(m, 3, {}, 0.1f);
    CHECK(m.charge.progress == 0);
    hold(m, 3, use(), defuse - 0.1f);
    CHECK(m.phase == Phase::Live);
    hold(m, 3, use(), 0.2f);
    CHECK(m.phase == Phase::RoundOver);
    CHECK(m.lastWinner == 1);
    CHECK(m.lastEnd == RoundEnd::Defused);
}

TEST_CASE("snd: attackers can't defuse, and a defender too far away can't either") {
    Match m = planted();
    put(m, 1, m.charge.position + Vec3{1, 0.01f, 0});
    put(m, 3, m.charge.position + Vec3{3, 0.01f, 0});
    std::vector<Command> both(6);
    both[1] = both[3] = use();
    seconds(m, 2, both);
    CHECK(m.charge.worker == -1);
    CHECK(m.charge.progress == 0);
}

TEST_CASE("snd: knocking out every attacker before the plant wins for the defenders") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    for (const int i : {0, 1, 2}) knockOut(m, i);
    seconds(m, 0.1f);
    CHECK(m.phase == Phase::RoundOver);
    CHECK(m.lastWinner == 1);
    CHECK(m.lastEnd == RoundEnd::Elimination);
}

TEST_CASE("snd: after the plant, the attackers being out isn't enough: it must be defused") {
    Match m = planted();
    for (const int i : {0, 1, 2}) knockOut(m, i);
    seconds(m, 2);
    CHECK(m.phase == Phase::Live);
    seconds(m, m.config.demolition.fuseSeconds);
    CHECK(m.lastWinner == 0);
    CHECK(m.lastEnd == RoundEnd::Detonated);
}

TEST_CASE("snd: knocking out every defender wins for the attackers, planted or not") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    for (const int i : {3, 4, 5}) knockOut(m, i);
    seconds(m, 0.1f);
    CHECK(m.lastWinner == 0);
    CHECK(m.lastEnd == RoundEnd::Elimination);
}

TEST_CASE("snd: running out of time without a plant wins for the defenders") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    seconds(m, m.config.roundSeconds + 0.2f);
    CHECK(m.lastWinner == 1);
    CHECK(m.lastEnd == RoundEnd::Time);
}

TEST_CASE("snd: after half time the other team attacks, with the charge") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    for (int r = 0; r < 4; ++r) {
        for (const int i : {3, 4, 5}) knockOut(m, i);
        const int round = m.round;
        while (m.round == round) m.step({});
    }
    CHECK(m.round == 5);
    CHECK(m.score[0] == 4);
    CHECK(m.attackers() == 1);
    CHECK(m.teamOf(m.charge.carrier) == 1);
    while (m.phase != Phase::Live) m.step({});
    for (const int i : {0, 1, 2}) knockOut(m, i);  // east attacks and wipes west: east's round
    seconds(m, 0.1f);
    CHECK(m.lastWinner == 1);
}

TEST_CASE("snd: the match ends when a team reaches five rounds") {
    Match m = liveMatch(GameMode::SearchAndDestroy);
    m.score = {4, 2};
    for (const int i : {3, 4, 5}) knockOut(m, i);
    seconds(m, m.config.roundOverSeconds + 0.5f);
    CHECK(m.phase == Phase::MatchOver);
    CHECK(m.score[0] == 5);
}

TEST_CASE("snd: bots carry the charge, plant it and defuse it") {
    int plants = 0, defuses = 0, blasts = 0;
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
        Match m(bananaworks(), sharedNav(), configFor(GameMode::SearchAndDestroy), seed, {});
        for (int s = 0; s < 60 * 60 * 15 && m.phase != Phase::MatchOver; ++s) {
            const Charge::State before = m.charge.state;
            m.step({});
            if (before != Charge::State::Planted && m.charge.state == Charge::State::Planted) ++plants;
            if (before == Charge::State::Planted && m.charge.state == Charge::State::Defused) ++defuses;
            if (before == Charge::State::Planted && m.charge.state == Charge::State::Detonated) ++blasts;
        }
        CHECK(m.phase == Phase::MatchOver);
    }
    CHECK(plants >= 3);
    CHECK(defuses + blasts >= 1);
}
