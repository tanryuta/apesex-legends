#include "scene.hpp"

#include <rlgl.h>

#include <algorithm>
#include <cmath>

// One OpenGL call that raylib doesn't wrap: clearing only the depth buffer, so your own arms
// and gun draw over the world even when you stand against a wall.
#ifdef _WIN32
extern "C" __declspec(dllimport) void __stdcall glClear(unsigned int mask);
#else
extern "C" void glClear(unsigned int mask);
#endif

const Color kHorizon{184, 208, 226, 255};

using sim::Vec3;

namespace {

constexpr unsigned int kDepthBufferBit = 0x00000100;
constexpr gfx::Finish kGlow{0, 0, 1, 0};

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

void Scene::load() {
    kit.load();
    makeIcons();
}

void Scene::unload() {
    for (RenderTexture2D& t : icons_) UnloadRenderTexture(t);
    kit.unload();
}

void Scene::loadLevel(const Session& session) {
    const sim::ArenaMap& map = session.map();
    if (session.match()) level.build(kit, map.solids, map.surfaces, map.tints, map.ramps, true);
    else level.build(kit, session.world().solids, {}, {}, session.world().ramps, false);
}

void Scene::drawWorld(const Session& session, const Feedback& feedback, const Camera3D& camera, float blend, float seconds,
                      int hidden, float fog) {
    const sim::World& w = session.world();
    const Vec3 eye{camera.position.x, camera.position.y, camera.position.z};
    BeginMode3D(camera);
    kit.sky(eye);
    kit.begin(eye, kHorizon, fog);
    level.draw(kit, w);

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

    for (std::size_t i = 0; i < w.fighters.size(); ++i) {
        const sim::Fighter& f = w.fighters[i];
        if (static_cast<int>(i) == hidden || !f.health.alive()) continue;
        const models::Pose p = poseOf(f, sim::blend(f.before, f.view(), blend), feedback.looks[i]);
        level.drawShadow(kit, w, p.feet);
        models::drawMonkey(kit, models::lookFor(static_cast<int>(i) % 3, f.team), p, flashOf(f));
    }

    for (const sim::Projectile& p : w.projectiles) {
        if (p.owner == hidden && p.travelled < 6) continue;  // your own shots start at your eye
        const Vec3 head = sim::lerp(p.previousPosition, p.position, blend);
        const Vec3 tail = head - sim::normalize(p.velocity) * std::min(1.6f, p.travelled);
        kit.rod(tail, head, 0.012f, session.fighter(p.owner).team == 0 ? Color{150, 200, 255, 255} : Color{255, 170, 110, 255},
                kGlow);
    }
    for (const Feedback::Mark& m2 : feedback.holes) {
        const Vec3 r{0.035f, 0.035f, 0.035f};
        const auto a = static_cast<unsigned char>(255 * std::clamp(2 - m2.age / 4, 0.0f, 1.0f));
        kit.box(m2.position - r, m2.position + r, Color{58, 52, 46, a}, {0, 0, 0, 0});
    }
    for (const Feedback::Splinter& s : feedback.splinters) {
        const Vec3 half = s.size * (0.5f * std::min(1.0f, (1.1f - s.age) * 4));  // shrinks away at the end
        kit.box(s.position - half, s.position + half, Color{62, 128, 86, 255}, {0, 0.1f, 0, 0.1f});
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

    BeginMode3D(camera);
    glClear(kDepthBufferBit);
    const Vec3 eye{camera.position.x, camera.position.y, camera.position.z};
    kit.begin(eye, kHorizon, 0);
    models::drawViewModel(kit, models::lookFor(viewer % 3, f.team), eye, at.yaw + at.recoilYaw, at.pitch + at.recoilPitch, v);
    EndMode3D();
}

void Scene::makeIcons() {
    // Where the middle of each weapon is from its grip, and how wide a view takes it all in,
    // in metres.
    struct Framing { float x, y, span; };
    static const Framing framing[] = {{0.165f, -0.03f, 1.18f}, {0.05f, -0.02f, 0.82f}, {0.1f, -0.01f, 1.06f}, {0.3f, -0.005f, 1.52f},
                                      {0.08f, -0.03f, 0.58f},  {0.14f, -0.03f, 0.58f}, {0.105f, -0.01f, 0.7f}, {0.1f, 0.09f, 0.62f}};
    for (int gun = 0; gun < sim::kWeaponCount; ++gun) {
        RenderTexture2D& t = icons_[static_cast<std::size_t>(gun)];
        t = LoadRenderTexture(960, 360);
        const Framing& fr = framing[gun];
        Camera3D camera{};
        camera.projection = CAMERA_ORTHOGRAPHIC;
        camera.fovy = fr.span * 360.0f / 960.0f;  // an orthographic view's height, in metres
        camera.position = {fr.x, fr.y, 3};
        camera.target = {fr.x, fr.y, 0};
        camera.up = {0, 1, 0};
        BeginTextureMode(t);
        ClearBackground(BLANK);
        BeginMode3D(camera);
        kit.begin({fr.x + 0.6f, fr.y + 0.8f, 3}, BLANK, 0);
        models::drawGun(kit, gun, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 0, true);
        EndMode3D();
        EndTextureMode();
        // Drawn big and shrunk through mipmaps, which is what smooths the edges.
        GenTextureMipmaps(&t.texture);
        SetTextureFilter(t.texture, TEXTURE_FILTER_TRILINEAR);
    }
}

void Scene::drawIcon(int weapon, Rectangle box, Color tint) const {
    const Texture2D& t = icons_[static_cast<std::size_t>(weapon)].texture;
    const auto tw = static_cast<float>(t.width), th = static_cast<float>(t.height);
    const float scale = std::min(box.width / tw, box.height / th), w = tw * scale, h = th * scale;
    // Render textures come out upside down, hence the negative height.
    DrawTexturePro(t, {0, 0, tw, -th}, {box.x + (box.width - w) / 2, box.y + (box.height - h) / 2, w, h}, {0, 0}, 0, tint);
}
