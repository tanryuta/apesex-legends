#include "scene.hpp"

#include <rlgl.h>

#include <algorithm>
#include <cmath>

#include "ui.hpp"

// One OpenGL call that raylib doesn't wrap: clearing only the depth buffer, so your own arms
// and gun draw over the world even when you stand against a wall.
#ifdef _WIN32
extern "C" __declspec(dllimport) void __stdcall glClear(unsigned int mask);
#else
extern "C" void glClear(unsigned int mask);
#endif

const Color kHorizon{176, 202, 176, 255};  // humid jungle haze

using sim::Vec3;

namespace {

constexpr unsigned int kDepthBufferBit = 0x00000100;
constexpr gfx::Finish kGlow{0, 0, 1, 0};
constexpr float kSquashSeconds = 0.14f;  // from monkey to banana

// What the hands are doing: drawing, racking the pump, or swinging. `delay` is how long the
// old weapon takes to drop out of view first, which only the player holding it sees.
viewmodel::Hold holdOf(const sim::Fighter& f, float delay) {
    if (f.weapon().melee && f.sinceSwing < 0.5f) return viewmodel::swingHold(f.sinceSwing, f.swings % 2 == 0);
    viewmodel::Hold h;
    // Shooting cuts the flourish short: the rules let you fire before it ends.
    if (f.gun().sinceShot > f.sinceEquip) h = viewmodel::equipHold(f.activeGun, f.sinceEquip - delay);
    if (f.activeGun == sim::kScattergun && f.gun().reloadTimer <= 0)
        h.pump = std::max(h.pump, viewmodel::pumpAfterShot(f.gun().sinceShot));
    return h;
}

float kickOf(const sim::Fighter& f) { return std::clamp(1 - f.gun().sinceShot / 0.08f, 0.0f, 1.0f); }
float flashOf(const sim::Fighter& f) { return f.gun().sinceShot < 0.035f ? 1.0f : 0.0f; }

}  // namespace

models::Pose poseOf(const sim::Fighter& f, const sim::View& at, const Feedback::Look& look) {
    models::Pose p;
    p.feet = at.position;
    p.yaw = at.yaw + at.recoilYaw;
    p.pitch = at.pitch + at.recoilPitch;
    p.height = at.height;
    p.walkPhase = look.walkPhase;
    p.walkAmount = std::clamp(sim::length(sim::horizontal(f.body.velocity)) / 7.0f, 0.0f, 1.0f);
    p.sliding = f.body.sliding;
    p.airborne = !f.body.grounded && !f.body.mantling;
    p.onRope = f.body.rope >= 0;
    p.gun = f.activeGun;
    p.kick = kickOf(f);
    p.lower = std::max(look.lower, 1 - std::clamp(f.sinceEquip / 0.35f, 0.0f, 1.0f));
    p.hold = holdOf(f, 0);
    if (f.weapon().melee) p.lower = -1.2f * std::clamp(1 - f.sinceSwing / 0.3f, 0.0f, 1.0f);  // the arm goes up
    p.flash = look.flash > 0;
    return p;
}

void holdRope(models::Pose& pose, const sim::World& world, const sim::Fighter& fighter, Vec3 eye) {
    if (fighter.body.rope < 0 || static_cast<std::size_t>(fighter.body.rope) >= world.ropes.size()) return;
    pose.holdRope = true;
    pose.ropeHand = sim::ropeHandhold(world.ropes[static_cast<std::size_t>(fighter.body.rope)], eye);
}

void Scene::load() {
    kit.load();
    icons.load(kit);
}

void Scene::unload() {
    icons.unload();
    kit.unload();
}

void Scene::loadLevel(const Session& session) {
    const sim::ArenaMap& map = session.map();
    if (session.match()) level.build(kit, map.solids, map.surfaces, map.tints, map.ramps, true);
    else level.build(kit, session.world().solids, {}, {}, session.world().ramps, false);
}

// Search and destroy: each site is a painted square on the ground with a post at each corner,
// yellow for the attackers and green for the defenders. The charge is a dark, banded case with
// a light: it rides on its carrier's back, lies where it fell, or sits blinking where it was
// planted, faster as the fuse runs down.
void Scene::drawCharge(const sim::Match& m, int yours, float seconds, int hidden) {
    const bool attacking = m.attackers() == yours;
    const Color mark = attacking ? Color{255, 214, 90, 255} : Color{126, 224, 166, 255};
    for (int k = 0; k < 2; ++k) {
        const sim::Box& site = m.map.sites[static_cast<std::size_t>(k)];
        const Vec3 c[] = {{site.min.x, 0.03f, site.min.z}, {site.max.x, 0.03f, site.min.z}, {site.max.x, 0.03f, site.max.z},
                          {site.min.x, 0.03f, site.max.z}};
        kit.box({site.min.x, 0.005f, site.min.z}, {site.max.x, 0.02f, site.max.z}, ui::fade(mark, 0.12f), {0, 0, 0.2f, 0});
        for (int i = 0; i < 4; ++i) {
            kit.rod(c[i], c[(i + 1) % 4], 0.05f, mark, kGlow);
            kit.rod(c[i], c[i] + Vec3{0, 0.9f, 0}, 0.04f, mark, kGlow);
        }
    }
    const sim::Charge& ch = m.charge;
    Vec3 at, ahead{0, 0, 1};
    if (ch.state == sim::Charge::State::Carried) {
        if (ch.carrier == hidden) return;  // not in your own view
        const sim::Fighter& f = m.world.fighters[static_cast<std::size_t>(ch.carrier)];
        ahead = sim::forwardFrom(f.yaw, 0);
        at = f.body.position + Vec3{0, f.body.visibleHeight() * 0.62f, 0} - ahead * 0.32f;
    } else if (ch.state == sim::Charge::State::Dropped || ch.state == sim::Charge::State::Planted) {
        at = ch.position + Vec3{0, 0.13f, 0};
    } else {
        return;
    }
    const Vec3 right = sim::normalize(Vec3{-ahead.z, 0, ahead.x});
    kit.block(at, right, {0, 1, 0}, ahead, {0.2f, 0.13f, 0.14f}, Color{40, 44, 50, 255});
    for (const float band : {-0.12f, 0.12f})
        kit.block(at + right * band, right, {0, 1, 0}, ahead, {0.02f, 0.14f, 0.15f}, Color{255, 214, 90, 255});
    float light = 0.35f;
    if (ch.state == sim::Charge::State::Planted) {
        const float rate = 1.5f + 8 * (1 - ch.fuse / m.config.demolition.fuseSeconds);
        light = std::sin(seconds * rate * 2 * sim::kPi) > 0.3f ? 1.0f : 0.2f;
    }
    kit.sphere({{0.045f, 0, 0}, {0, 0.045f, 0}, {0, 0, 0.045f}, at + Vec3{0, 0.15f, 0}}, ui::fade(Color{255, 80, 60, 255}, light), kGlow);
}

void Scene::drawWorld(const Session& session, const Feedback& feedback, const Camera3D& camera, float blend, float seconds,
                      int hidden, float fog) {
    const sim::World& w = session.world();
    const Vec3 eye{camera.position.x, camera.position.y, camera.position.z};
    BeginMode3D(camera);
    kit.sky(eye);
    kit.begin(eye, kHorizon, fog);
    level.draw(kit, w, eye);

    const sim::Match* m = session.match();
    if (m && m->phase == sim::Phase::Countdown && !session.freeRoam()) {
        // The loadout phase: a faint wall where each spawn room opens onto the yard.
        for (int team = 0; team < 2; ++team) {
            const sim::Box& room = session.map().spawnRooms[static_cast<std::size_t>(team)];
            const float x = team == 0 ? room.max.x : room.min.x;
            const auto a = static_cast<unsigned char>(20 + 8 * std::sin(seconds * 3));
            kit.box({x - 0.02f, 0, room.min.z}, {x + 0.02f, 3.2f, room.max.z}, Color{255, 214, 90, a}, {0, 0, 0.3f, 0});
        }
    }
    if (m && m->longshot == sim::Match::Longshot::Ready) {
        // The Longshot floats and turns over a gold ring, under a beam you can see from the yard.
        const Color gold{255, 214, 90, 255};
        const Vec3 spot = session.map().longshotSpot, f = sim::forwardFrom(seconds * 1.2f, 0);
        models::drawGun(kit, sim::kLongshot, spot + Vec3{0, 1.0f + 0.08f * std::sin(seconds * 2.5f), 0} - f * 0.3f, f, {0, 1, 0});
        kit.ring(spot + Vec3{0, 0.04f, 0}, {0, 1, 0}, 0.9f, 0.05f, gold, kGlow);
        kit.rod(spot, spot + Vec3{0, 6, 0}, 0.02f, gold, kGlow);
    }

    if (m && m->demolition()) drawCharge(*m, session.myTeam(), seconds, hidden);

    const int yours = session.myTeam();
    for (std::size_t i = 0; i < w.fighters.size(); ++i) {
        const sim::Fighter& f = w.fighters[i];
        if (static_cast<int>(i) == hidden || !f.health.alive()) continue;
        const sim::View v = sim::blend(f.before, f.view(), blend);
        models::Pose p = poseOf(f, v, feedback.looks[i]);
        holdRope(p, w, f, v.eye);
        level.drawShadow(kit, w, p.feet);
        models::drawMonkey(kit, models::lookFor(static_cast<int>(i) % 3, f.team, yours), p, flashOf(f));
    }

    for (const sim::Fallen& b : w.fallen) {
        const sim::Fighter& owner = session.fighter(b.owner);
        const models::Look look = models::lookFor(b.owner % 3, owner.team, yours);
        // The monkey squashes down as the banana springs up out of it.
        if (b.age < kSquashSeconds) {
            models::Pose p = poseOf(owner, owner.view(), feedback.looks[static_cast<std::size_t>(b.owner)]);
            p.height *= 1 - 0.8f * b.age / kSquashSeconds;
            models::drawMonkey(kit, look, p, 0);
        }
        if (b.carrier >= 0) {
            if (b.carrier == hidden) continue;  // drawn in your hands instead
            // Over the carrier's shoulder.
            const sim::Fighter& c = session.fighter(b.carrier);
            const sim::View v = sim::blend(c.before, c.view(), blend);
            const Vec3 ahead = sim::forwardFrom(v.yaw, 0), right = sim::rightFrom(v.yaw);
            models::drawFallen(kit, look, v.position + Vec3{0, v.height * 0.72f, 0} - ahead * 0.3f, sim::normalize(Vec3{0, 1, 0} + right * 0.5f),
                               ahead * -1.0f, 1);
            continue;
        }
        const float t = std::min(1.0f, b.age / 0.25f), grow = t < 1 ? t * (1.9f - 0.9f * t) : 1.0f;
        // Tumbling end over end, slower and slower, until it lies flat with its face up.
        const float spin = b.resting ? 0 : std::max(0.0f, 1.6f - b.age) * 7;
        const Vec3 flat = sim::forwardFrom(static_cast<float>(b.owner) * 2.1f + owner.yaw, 0), up{0, 1, 0};
        const Vec3 along = flat * std::cos(spin) + up * std::sin(spin), belly = up * std::cos(spin) - flat * std::sin(spin);
        const Vec3 at = sim::lerp(b.before, b.position, blend);
        if (b.resting) level.drawShadow(kit, w, at);
        models::drawFallen(kit, look, at + Vec3{0, 0.1f, 0}, along, belly, grow);
    }
    if (const int mate = hidden >= 0 ? w.carrying(hidden) : -1; m && mate >= 0) {
        // Carrying someone: the edge of your spawn room glows, to show where to stand.
        const int team = session.fighter(hidden).team;
        const sim::Box& room = session.map().spawnRooms[static_cast<std::size_t>(team)];
        const Color c = models::teamColour(team, yours);
        const Vec3 corners[] = {{room.min.x, 0.03f, room.min.z}, {room.max.x, 0.03f, room.min.z}, {room.max.x, 0.03f, room.max.z}, {room.min.x, 0.03f, room.max.z}};
        for (int i = 0; i < 4; ++i) kit.rod(corners[i], corners[(i + 1) % 4], 0.06f, c, kGlow);
        const Vec3 middle = (corners[0] + corners[2]) * 0.5f;
        // And a beam to find it by from further off.
        if (sim::length(sim::horizontal(middle - eye)) > 10) kit.rod(middle, middle + Vec3{0, 9, 0}, 0.04f, c, kGlow);
    }

    for (const sim::Projectile& p : w.projectiles) {
        if (p.owner == hidden && p.travelled < 6) continue;  // your own shots start at your eye
        const Vec3 head = sim::lerp(p.previousPosition, p.position, blend);
        const Vec3 tail = head - sim::normalize(p.velocity) * std::min(1.6f, p.travelled);
        kit.rod(tail, head, 0.012f, session.fighter(p.owner).team == yours ? Color{170, 255, 170, 255} : Color{255, 150, 130, 255},
                kGlow);
    }
    for (const Feedback::Mark& m2 : feedback.holes) {
        const Vec3 r{0.035f, 0.035f, 0.035f};
        const auto a = static_cast<unsigned char>(255 * std::clamp(2 - m2.age / 4, 0.0f, 1.0f));
        kit.box(m2.position - r, m2.position + r, Color{58, 52, 46, a}, {0, 0, 0, 0});
    }
    for (const Feedback::Splinter& s : feedback.splinters) {
        const Vec3 half = s.size * (0.5f * std::min(1.0f, (1.1f - s.age) * 4));  // shrinks away at the end
        kit.box(s.position - half, s.position + half, s.colour, {0, 0.1f, 0, 0.1f});
    }
    for (const Feedback::Mark& s : feedback.sparks) {
        const float r = 0.05f + 0.25f * s.age;
        kit.sphere({{r, 0, 0}, {0, r, 0}, {0, 0, r}, s.position},
                   Color{255, 226, 150, static_cast<unsigned char>(255 * (1 - s.age / 0.15f))}, kGlow);
    }
    EndMode3D();
}

void Scene::drawHands(const Session& session, const Feedback& feedback, const CameraRig& rig, const Camera3D& camera,
                      int viewer) {
    const sim::Fighter& f = session.fighter(viewer);
    const Feedback::Look& look = feedback.looks[static_cast<std::size_t>(viewer)];
    const sim::View& at = rig.view();
    models::ViewModel v;
    // For the first moment after a switch, the old weapon is still dropping away.
    const bool switched = f.equippedFrom >= 0, stowing = switched && f.sinceEquip < viewmodel::kStowSeconds;
    v.gun = stowing ? f.equippedFrom : f.activeGun;
    v.hold = (stowing ? viewmodel::stowHold(f.sinceEquip) : holdOf(f, switched ? viewmodel::kStowSeconds : 0)) + rig.sway();
    v.kick = stowing ? 0 : kickOf(f);
    v.flash = stowing ? 0 : flashOf(f);
    v.ads = stowing ? 0 : rig.aim();
    v.lower = look.lower;
    v.bob = look.walkPhase;
    v.ropeGrip = rig.ropeGrip();
    v.ropeHand = rig.ropeHand();
    v.ropeAlong = rig.ropeAlong();
    v.climbed = rig.climbed();

    BeginMode3D(camera);
    glClear(kDepthBufferBit);
    const Vec3 eye{camera.position.x, camera.position.y, camera.position.z};
    kit.begin(eye, kHorizon, 0);
    const int yours = session.myTeam();
    models::drawViewModel(kit, models::lookFor(viewer % 3, f.team, yours), eye, at.yaw + at.recoilYaw, at.pitch + at.recoilPitch, v);
    if (const int mate = session.world().carrying(viewer); mate >= 0) {
        // Their banana, cradled in your other arm.
        const int owner = session.world().fallen[static_cast<std::size_t>(mate)].owner;
        const Vec3 ahead = sim::forwardFrom(at.yaw, at.pitch), right = sim::rightFrom(at.yaw),
                   up = sim::forwardFrom(at.yaw, at.pitch + sim::kPi / 2);
        const float sway = 0.012f * std::sin(look.walkPhase);
        models::drawFallen(kit, models::lookFor(owner % 3, f.team, yours), eye + ahead * 0.66f - right * 0.3f - up * (0.17f + sway),
                           sim::normalize(right * 0.4f - up * 0.85f + ahead * 0.1f), sim::normalize(ahead * -1.0f + right * 0.35f), 0.46f);
    }
    EndMode3D();
}
