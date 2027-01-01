#include "game_audio.hpp"

#include <algorithm>
#include <cmath>

void GameAudio::update(const Session& session, const Feedback& feedback) {
    const sim::World& w = session.world();
    const int me = session.me();
    const sim::Fighter& ear = session.fighter(me);
    const auto from = [&](Sfx s, sim::Vec3 where, float volume) { sounds_.playAt(s, where, ear.body.eye(), ear.yaw, volume); };

    before_.resize(w.fighters.size());
    for (std::size_t i = 0; i < w.fighters.size(); ++i) {
        const sim::Fighter& f = w.fighters[i];
        const sim::Body& b = f.body;
        Before& was = before_[i];
        const bool mine = static_cast<int>(i) == me;
        const auto hear = [&](Sfx s, float own, float others) {
            if (mine) sounds_.play(s, own);
            else from(s, b.eye(), others);
        };
        if (f.stats.shotsFired > was.shots) hear(shotSound(f.activeGun), 0.55f, 0.9f);
        if (f.swings != was.swings) hear(Sfx::Swing, 0.6f, 0.5f);
        if (f.health.alive()) {
            if (f.equips != was.equips && was.alive) hear(drawSound(f.activeGun), 0.6f, 0.4f);
            if (b.rope >= 0 && was.rope < 0) hear(Sfx::Rope, 0.6f, 0.7f);
            if (b.grounded && !was.grounded) hear(Sfx::Land, 0.5f, 0.6f);
            if (!b.grounded && was.grounded && b.velocity.y > 1) hear(Sfx::Jump, 0.4f, 0.35f);

            // Footsteps, one for each half of the walk cycle. Sprinting is loud, walking is
            // quieter, and crouching or sliding is silent: how fast you go is a choice about
            // who hears you.
            const float phase = feedback.looks[i].walkPhase;
            if (b.grounded && !b.crouched && std::floor(phase / sim::kPi) != std::floor(was.walkPhase / sim::kPi)) {
                const bool running = sim::length(sim::horizontal(b.velocity)) > 6 * b.speedScale;  // between a walk and a sprint
                hear(Sfx::Step, running ? 0.32f : 0.2f, running ? 1.0f : 0.45f);
            }
            was.walkPhase = phase;
        }
        was.shots = f.stats.shotsFired;
        was.equips = f.equips;
        was.swings = f.swings;
        was.rope = b.rope;
        was.grounded = b.grounded;
        was.alive = f.health.alive();
    }

    // One sound a step for landing hits and one for taking them, however many pellets landed.
    int landed = -1;
    bool hurt = false;
    for (const sim::HitEvent& hit : w.hits) {
        if (hit.attacker == me) landed = std::max(landed, hit.killed ? 2 : hit.headshot ? 1 : 0);
        hurt |= hit.victim == me;
        if (sim::weaponAt(hit.weapon).melee) from(Sfx::Splat, hit.position, 0.9f);
    }
    if (hurt) sounds_.play(Sfx::Hurt, 0.7f);
    if (landed == 2) {
        // The kill chime climbs a tone with each kill in the round.
        sounds_.play(Sfx::Kill, 0.75f, std::pow(1.122f, static_cast<float>(std::clamp(feedback.bannerKills - 1, 0, 2))));
    } else if (landed >= 0) {
        sounds_.play(landed == 1 ? Sfx::Headshot : Sfx::Hit, 0.7f);
    }
    if (feedback.techAge == 0) sounds_.play(Sfx::Tech, 0.6f);

    for (const sim::Vec3& where : feedback.doorsBroken) from(Sfx::DoorBreak, where, 1);
    for (const sim::Vec3& where : feedback.popped) from(Sfx::Pop, where, 1);
    for (const int who : feedback.revived)
        if (session.fighter(who).team == ear.team) sounds_.play(Sfx::Revive, 0.7f);
    std::vector<int> carriers(w.fighters.size(), -1);
    for (const sim::Fallen& b : w.fallen) {
        const auto i = static_cast<std::size_t>(b.owner);
        carriers[i] = b.carrier;
        if (b.carrier >= 0 && carriers_.size() == carriers.size() && carriers_[i] < 0) from(Sfx::PickUp, b.position, 0.9f);
    }
    carriers_ = carriers;
    doors_.resize(w.doors.size(), 0);
    for (std::size_t i = 0; i < w.doors.size(); ++i) {
        if (w.doors[i].open != doors_[i]) from(Sfx::Door, w.doors[i].centre(), 1);
        doors_[i] = w.doors[i].open;
    }

    if (const sim::Match* m = session.match()) {
        if (phase_ == sim::Phase::Countdown && m->phase == sim::Phase::Live) sounds_.play(Sfx::RoundStart, 0.6f);
        if (phase_ == sim::Phase::Live && (m->phase == sim::Phase::RoundOver || m->phase == sim::Phase::MatchOver))
            sounds_.play(m->lastWinner == ear.team ? Sfx::RoundWon : Sfx::RoundLost, 0.7f);
        phase_ = m->phase;

        // The charge: a click when it goes down, a tick that quickens as the fuse runs out, then
        // the blast or the sound of it winding down.
        const sim::Charge& c = m->charge;
        if (m->demolition()) {
            if (c.state == sim::Charge::State::Planted) {
                if (charge_ != sim::Charge::State::Planted) {
                    sounds_.play(Sfx::Planted, 0.7f);
                    beep_ = 1;
                }
                if ((beep_ -= sim::kStep) <= 0) {
                    from(Sfx::Beep, c.position, 0.9f);
                    beep_ = std::clamp(c.fuse / m->config.demolition.fuseSeconds, 0.15f, 1.0f);
                }
            }
            if (charge_ == sim::Charge::State::Planted && c.state == sim::Charge::State::Detonated) from(Sfx::Blast, c.position, 1);
            if (charge_ == sim::Charge::State::Planted && c.state == sim::Charge::State::Defused) sounds_.play(Sfx::Defused, 0.7f);
        }
        charge_ = c.state;
        const std::array<int, 2> carried{ear.stowedPrimary, ear.secondary};
        if (carried != carried_ && carried_[0] >= 0) sounds_.play(Sfx::Choose, 0.6f);
        carried_ = carried;
    }
}

void GameAudio::reset() {
    before_.clear();
    doors_.clear();
    carriers_.clear();
    carried_ = {-1, -1};
    phase_ = sim::Phase::Countdown;
    charge_ = sim::Charge::State::Carried;
    beep_ = 0;
}
