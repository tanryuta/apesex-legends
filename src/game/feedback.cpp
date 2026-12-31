#include "feedback.hpp"

#include <algorithm>
#include <cmath>

namespace {

const char* techName(sim::Tech t) {
    switch (t) {
    case sim::Tech::SlideHop: return "SLIDE HOP";
    case sim::Tech::TapStrafe: return "TAP STRAFE";
    case sim::Tech::WallBounce: return "WALL BOUNCE";
    case sim::Tech::MantleJump: return "MANTLE JUMP";
    case sim::Tech::RopeJump: return "ROPE JUMP";
    default: return "";
    }
}

template <typename T>
void age(std::vector<T>& things, float lifetime) {
    for (T& t : things) t.age += sim::kStep;
    std::erase_if(things, [lifetime](const T& t) { return t.age > lifetime; });
}

}  // namespace

void Feedback::update(const Session& session) {
    const sim::World& w = session.world();
    const int me = session.me();
    const sim::Fighter& self = session.fighter(me);
    looks.resize(w.fighters.size());

    hitMarker -= sim::kStep;
    techAge += sim::kStep;
    bannerAge += sim::kStep;
    redness = std::max(0.0f, redness - 1.6f * sim::kStep);
    age(holes, 8);
    age(sparks, 0.15f);
    age(numbers, 0.9f);
    age(hurts, 1.4f);

    if (session.roundStarted()) {
        bannerKills = 0;
        deathNote.clear();
        hurts.clear();
        redness = 0;
    }

    for (const sim::ImpactEvent& hit : w.impacts) {
        if (hit.owner == me && holes.size() < 200) holes.push_back({hit.position});
        if (sparks.size() < 100) sparks.push_back({hit.position});
    }

    for (std::size_t i = 0; i < w.fighters.size(); ++i) {
        const sim::Fighter& f = w.fighters[i];
        Look& l = looks[i];
        l.flash -= sim::kStep;
        if (f.body.grounded) l.walkPhase += sim::length(sim::horizontal(f.body.velocity)) * sim::kStep * 2.6f;
        l.lower += ((f.gun().reloadTimer > 0 ? 1.0f : 0.0f) - l.lower) * std::min(1.0f, 12 * sim::kStep);
    }

    for (const sim::HitEvent& hit : w.hits) {
        looks[static_cast<std::size_t>(hit.victim)].flash = 0.06f;
        const sim::Fighter& attacker = session.fighter(hit.attacker);
        if (hit.victim == me) {
            hurts.push_back({attacker.body.eye(), hit.damage, 0});
            redness = std::min(1.0f, redness + 0.25f + hit.damage / 120);
            if (hit.killed)
                deathNote = std::string(fighterName(hit.attacker)) + "  |  " + sim::weaponAt(hit.weapon).name +
                            (hit.headshot ? " headshot" : "") + "  |  " +
                            (attacker.health.alive()
                                 ? std::to_string(static_cast<int>(std::ceil(attacker.health.health))) + " HP left"
                                 : "you traded");
        }
        if (hit.attacker != me) continue;
        hitMarker = hit.killed ? 0.35f : 0.12f;
        headshot = hit.headshot;
        // Pellets that land together show as one number.
        const bool together = !numbers.empty() && numbers.back().age == 0 &&
                              sim::length(numbers.back().position - hit.position) < 1.2f;
        if (!together) numbers.push_back({hit.position});
        numbers.back().damage += hit.damage;
        numbers.back().headshot |= hit.headshot;
        if (hit.killed) {
            ++bannerKills;
            bannerAge = 0;
            bannerVictim = fighterName(hit.victim);
        }
    }

    // The red part of the health bar waits a moment, then catches up.
    const float health = std::max(0.0f, self.health.health);
    if (health > shownHealth) shownHealth = health;
    else if (self.health.sinceDamage > 0.5f || !self.health.alive()) shownHealth = std::max(health, shownHealth - 120 * sim::kStep);

    if (self.body.techCount != techSeen_) {
        techSeen_ = self.body.techCount;
        if (self.body.lastTech != sim::Tech::None) {
            tech = techName(self.body.lastTech);
            techAge = 0;
        }
    }
}
