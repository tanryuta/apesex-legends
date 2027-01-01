#include "feedback.hpp"

#include <algorithm>
#include <cmath>

#include "models.hpp"

namespace {

const char* techName(sim::Tech t) {
    switch (t) {
    case sim::Tech::SlideHop: return "SLIDE HOP";
    case sim::Tech::TapStrafe: return "TAP STRAFE";
    case sim::Tech::WallBounce: return "WALL BOUNCE";
    case sim::Tech::MantleJump: return "MANTLE JUMP";
    case sim::Tech::RopeJump: return "ROPE JUMP";
    case sim::Tech::Superglide: return "SUPERGLIDE";
    default: return "";
    }
}

template <typename T>
void age(std::vector<T>& things, float lifetime) {
    for (T& t : things) t.age += sim::kStep;
    std::erase_if(things, [lifetime](const T& t) { return t.age > lifetime; });
}

}  // namespace

void Feedback::breakDoor(const sim::Door& door) {
    const sim::Box b = door.box();
    doorsBroken.push_back((b.min + b.max) * 0.5f);
    // Planks from all over the door, thrown outwards and up. Scattered by a formula, since
    // the dice in the rules are only for the rules.
    constexpr int kPieces = 18;
    for (int i = 0; i < kPieces; ++i) {
        const auto k = static_cast<float>(i);
        const auto mix = [k](float step) { return k * step - std::floor(k * step); };  // 0 to 1, well spread
        const sim::Vec3 at{std::lerp(b.min.x, b.max.x, mix(0.618f)), std::lerp(b.min.y + 0.1f, b.max.y, mix(0.37f)),
                           std::lerp(b.min.z, b.max.z, mix(0.618f))};
        const float way = 2 * sim::kPi * mix(0.755f);
        splinters.push_back({at, {2.2f * std::cos(way), 1 + 2.5f * mix(0.57f), 2.2f * std::sin(way)},
                             {0.05f + 0.06f * mix(0.29f), 0.1f + 0.16f * mix(0.83f), 0.05f}, Color{62, 128, 86, 255}});
    }
}

// A burst of yellow and team-coloured bits, to cover the change from monkey to banana.
void Feedback::pop(sim::Vec3 where, Color team) {
    popped.push_back(where);
    constexpr int kBits = 16;
    for (int i = 0; i < kBits; ++i) {
        const float way = 2 * sim::kPi * static_cast<float>(i) / kBits, lift = 1.5f + 1.3f * static_cast<float>(i % 3);
        const float size = 0.05f + 0.02f * static_cast<float>(i % 4);
        splinters.push_back({where + sim::Vec3{0.2f * std::cos(way), 0.2f * static_cast<float>(i % 4), 0.2f * std::sin(way)},
                             {2.0f * std::cos(way), lift, 2.0f * std::sin(way)}, {size, size, size},
                             i % 2 ? team : Color{250, 214, 70, 255}});
    }
}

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
    age(splinters, 1.1f);
    for (Splinter& s : splinters) {
        s.velocity.y -= 12 * sim::kStep;
        s.position += s.velocity * sim::kStep;
    }
    doorsBroken.clear();
    doorWasBroken_.resize(w.doors.size(), 0);
    for (std::size_t i = 0; i < w.doors.size(); ++i) {
        if (w.doors[i].broken() && !doorWasBroken_[i]) breakDoor(w.doors[i]);
        doorWasBroken_[i] = w.doors[i].broken();
    }

    popped.clear();
    for (const sim::Fallen& b : w.fallen)
        if (b.age < sim::kStep * 1.5f) pop(b.position, models::teamColour(w.fighters[static_cast<std::size_t>(b.owner)].team, session.myTeam()));
    revived.clear();
    if (const sim::Match* m = session.match()) {
        feedSeen_ = std::min(feedSeen_, m->feed.size());  // a new match starts a new feed
        for (; feedSeen_ < m->feed.size(); ++feedSeen_)
            if (m->feed[feedSeen_].revived) revived.push_back(m->feed[feedSeen_].victim);
    }
    if (std::find(revived.begin(), revived.end(), me) != revived.end()) deathNote.clear();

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
