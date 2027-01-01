// Knocked out, you become a banana. A teammate can carry it home and bring you back.
#include "helpers.hpp"

namespace {

// A live round with nobody driving. Fighters 0 to 2 are the west team.
Match liveMatch() {
    MatchConfig config;
    config.countdownSeconds = 0.1f;
    Match m(bananaworks(), sharedNav(), config, 5, std::vector<bool>(6, false));
    while (m.phase != Phase::Live) m.step({});
    return m;
}

Fighter& fighter(Match& m, int i) { return m.world.fighters[static_cast<std::size_t>(i)]; }

void knockOut(Match& m, int i) { applyDamage(fighter(m, i).health, 1000); }

// Everyone else stands still while fighter `i` does `c`.
void hold(Match& m, int i, const Command& c, float seconds) {
    std::vector<Command> all(6);
    all[static_cast<std::size_t>(i)] = c;
    for (int s = 0; s < static_cast<int>(seconds / kStep + 0.5f); ++s) m.step(all);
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

// Fighter 1 is out in the yard, and fighter 0 stands beside the banana with its own one out.
Match besideBanana() {
    Match m = liveMatch();
    fighter(m, 1).body.position = {-24, 0.01f, 3};
    knockOut(m, 1);
    hold(m, 0, {}, 3);
    fighter(m, 0).body.position = m.world.fallenOf(1)->position + Vec3{0.8f, 0, 0};
    hold(m, 0, take(kBanana), 0.6f);
    return m;
}

}  // namespace

TEST_CASE("revive: knocked out, you become a banana that lands and lies still on the floor") {
    Match m = liveMatch();
    fighter(m, 1).body.position = {-24, 0.01f, 3};
    CHECK(m.world.fallenOf(1) == nullptr);
    knockOut(m, 1);
    hold(m, 0, {}, 0.1f);
    REQUIRE(m.world.fallenOf(1));
    CHECK_FALSE(m.world.fallenOf(1)->resting);
    CHECK(m.world.fallenOf(1)->position.y > 0.3f);  // thrown up first
    hold(m, 0, {}, 3);
    CHECK(m.world.fallenOf(1)->resting);
    CHECK(m.world.fallenOf(1)->position.y == Approx(0).epsilon(0.02));
    CHECK(m.world.fallen.size() == 1);
}

TEST_CASE("revive: a banana thrown anywhere on the map comes to rest inside it") {
    Match m = liveMatch();
    Rng rng(3);
    int settled = 0;
    for (int round = 0; round < 40; ++round) {
        const auto& nodes = bananaworksNav().nodes;
        for (const int i : {1, 2, 4, 5}) {
            fighter(m, i).body.position = nodes[static_cast<std::size_t>(rng.unit() * static_cast<float>(nodes.size() - 1))].position;
            fighter(m, i).body.velocity = {rng.range(-12, 12), rng.range(-4, 6), rng.range(-12, 12)};
            knockOut(m, i);
        }
        m.world.step(std::vector<Command>(6));
        for (int s = 0; s < 60 * 6; ++s) m.world.step(std::vector<Command>(6));
        for (const Fallen& b : m.world.fallen) {
            settled += b.resting ? 1 : 0;
            CHECK(b.position.y > -0.01f);
            CHECK(std::fabs(b.position.x) < 38);
            CHECK(std::fabs(b.position.z) < 26);
        }
        for (const int i : {1, 2, 4, 5}) m.world.respawn(i, {-34, 0.01f, 0}, 0);
    }
    CHECK(settled == 160);
}

TEST_CASE("revive: picking up takes half a second of holding use, with your banana out") {
    Match m = besideBanana();
    hold(m, 0, take(kCarbine), 0.6f);
    hold(m, 0, use(), 1);
    CHECK(m.world.carrying(0) == -1);  // a gun in hand
    hold(m, 0, take(kBanana), 0.6f);
    hold(m, 0, use(), 0.4f);
    CHECK(m.world.carrying(0) == -1);  // not long enough
    hold(m, 0, {}, 0.1f);
    hold(m, 0, use(), 0.4f);
    CHECK(m.world.carrying(0) == -1);  // letting go starts it again
    hold(m, 0, use(), 0.2f);
    CHECK(m.world.carrying(0) >= 0);
}

TEST_CASE("revive: enemies cannot pick up your banana") {
    Match m = besideBanana();
    fighter(m, 4).body.position = m.world.fallenOf(1)->position + Vec3{-0.8f, 0, 0};
    hold(m, 4, take(kBanana), 0.6f);
    hold(m, 4, use(), 2);
    CHECK(m.world.carrying(4) == -1);
}

TEST_CASE("revive: three seconds in your own spawn brings them back at full health") {
    Match m = besideBanana();
    hold(m, 0, use(), 0.6f);
    REQUIRE(m.world.carrying(0) >= 0);
    hold(m, 0, {}, 4);
    CHECK_FALSE(fighter(m, 1).health.alive());  // not out here

    fighter(m, 0).body.position = bananaworks().spawns[0][0];
    hold(m, 0, {}, 2);
    fighter(m, 0).body.position = {-24, 0.01f, 3};  // stepping out starts it again
    hold(m, 0, {}, 0.1f);
    fighter(m, 0).body.position = bananaworks().spawns[0][0];
    hold(m, 0, {}, 2.8f);
    CHECK_FALSE(fighter(m, 1).health.alive());
    hold(m, 0, {}, 0.3f);
    CHECK(fighter(m, 1).health.health == kMaxHealth);
    CHECK(bananaworks().inSpawnRoom(0, fighter(m, 1).body.position));
    CHECK(m.world.fallen.empty());
    CHECK(m.feed.back().revived);
    CHECK(m.feed.back().victim == 1);
    CHECK(m.aliveOn(0) == 3);
}

TEST_CASE("revive: reaching for a gun or being knocked out drops the banana") {
    for (const bool shot : {false, true}) {
        Match m = besideBanana();
        hold(m, 0, use(), 0.6f);
        REQUIRE(m.world.carrying(0) >= 0);
        if (shot) knockOut(m, 0);
        hold(m, 0, shot ? Command{} : take(kCarbine), 3);
        CHECK(m.world.carrying(0) == -1);
        REQUIRE(m.world.fallenOf(1));
        CHECK(m.world.fallenOf(1)->resting);
        CHECK(m.world.fallen.size() == (shot ? 2 : 1));
    }
}

TEST_CASE("revive: a new round clears every banana") {
    Match m = besideBanana();
    for (int i = 0; i < 3; ++i) knockOut(m, i);
    while (m.round == 1) m.step({});
    CHECK(m.world.fallen.empty());
    CHECK(m.aliveOn(0) == 3);
}

TEST_CASE("revive: bots bring each other back") {
    int revived = 0;
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
        Match m(bananaworks(), sharedNav(), MatchConfig{}, seed, {});
        for (int s = 0; s < 60 * 60 * 10 && m.phase != Phase::MatchOver; ++s) m.step({});
        for (const KillFeedItem& k : m.feed) revived += k.revived ? 1 : 0;
    }
    CHECK(revived >= 3);
}
