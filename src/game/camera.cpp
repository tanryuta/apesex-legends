#include "camera.hpp"

#include <algorithm>
#include <cmath>

#include "gfx.hpp"

namespace {
// Moves `from` towards `to`, the same way at any frame rate.
float approach(float from, float to, float rate, float seconds) { return to + (from - to) * std::exp(-rate * seconds); }
}  // namespace

void CameraRig::update(const Input& in) {
    in_ = in;
    const sim::Fighter& f = *in.fighter;
    const sim::Body& b = f.body;
    const float dt = in.seconds;
    const viewmodel::Sight& sight = viewmodel::sightOf(f.activeGun);
    const bool onRope = in.ropes && b.rope >= 0 && static_cast<std::size_t>(b.rope) < in.ropes->size();
    if (cut_) {
        ropeGrip_ = onRope ? 1.0f : 0.0f;
        lastEye_ = in.view.eye;
        aim_ = roll_ = dip_ = 0;
        fov_ = in.baseFov;
        sway_ = {};
        yaw_ = in.view.yaw;
        pitch_ = in.view.pitch;
        grounded_ = b.grounded;
        cut_ = false;
    }

    // Aiming. The Longshot is always aimed through its scope: once the gun reaches the eye,
    // the scope's view replaces it, dark for an instant as the eye lines up.
    // The rules decide how far up the sight is (Fighter::aim, over the weapon's adsSeconds), so the
    // view zooms exactly as fast as the shots tighten. This only smooths it between steps.
    const bool drawn = f.swapTimer <= 0;
    aim_ = approach(aim_, f.aim, 40, dt);
    scoped_ = in.aiming && sight.scope && drawn && aim_ > 0.8f;
    sighted_ = in.aiming && !sight.scope && aim_ > 0.6f;
    scopeAge_ = scoped_ ? scopeAge_ + dt : 0;
    scopeClear_ = std::clamp(scopeAge_ / 0.12f, 0.0f, 1.0f);

    // The view widens a little with speed, so fast feels fast.
    const float speed = sim::length(sim::horizontal(b.velocity));
    const float wide = in.baseFov + std::clamp((speed - sim::MoveTuning{}.sprintSpeed) * 1.3f, 0.0f, 9.0f);
    const float zoomed = viewmodel::zoomedFov(in.baseFov, sight.zoom);
    fov_ = approach(fov_, drawn ? wide + (zoomed - wide) * aim_ : wide, aim_ > 0 ? 40 : 9, dt);

    const float sideways = sim::dot(b.velocity, sim::rightFrom(in.view.yaw));
    roll_ = approach(roll_, std::clamp(-sideways * 0.004f, -0.045f, 0.045f) * (b.grounded ? 0.6f : 1.0f), 10, dt);

    if (b.grounded && !grounded_) dip_ = std::min(0.14f, std::max(0.0f, -falling_ - 4) * 0.02f);
    grounded_ = b.grounded;
    falling_ = b.velocity.y;
    dip_ = approach(dip_, 0, 9, dt);

    // The off-hand takes hold of a rope, and lets go, in about a tenth of a second.
    if (onRope) {
        const sim::Rope& r = (*in.ropes)[static_cast<std::size_t>(b.rope)];
        ropeHand_ = sim::ropeHandhold(r, in.view.eye) - in.view.eye;
        ropeAlong_ = r.b - r.a;
        climbed_ += sim::length(in.view.eye - lastEye_);
    }
    lastEye_ = in.view.eye;
    ropeGrip_ = approach(ropeGrip_, onRope ? 1.0f : 0.0f, 22, dt);
    if (ropeGrip_ < 0.02f) ropeGrip_ = 0;

    // The gun trails a turn by up to a couple of centimetres and catches up.
    if (dt > 0) {
        const float turn = std::clamp(sim::wrapAngle(in.view.yaw - yaw_) / dt, -8.0f, 8.0f);
        const float tilt = std::clamp((in.view.pitch - pitch_) / dt, -8.0f, 8.0f);
        sway_.right = approach(sway_.right, -turn * 0.0022f, 12, dt);
        sway_.up = approach(sway_.up, -tilt * 0.0022f, 12, dt);
        sway_.roll = approach(sway_.roll, turn * 0.5f, 12, dt);
    }
    yaw_ = in.view.yaw;
    pitch_ = in.view.pitch;
}

Camera3D CameraRig::firstPerson() const {
    const sim::View& v = in_.view;
    const float yaw = v.yaw + v.recoilYaw, pitch = v.pitch + v.recoilPitch;
    const sim::Vec3 eye = v.eye - sim::Vec3{0, dip_, 0};
    const sim::Vec3 up = sim::forwardFrom(yaw, pitch + sim::kPi / 2);
    const float aspect = static_cast<float>(GetScreenWidth()) / static_cast<float>(std::max(1, GetScreenHeight()));
    Camera3D c{};
    c.position = gfx::rl(eye);
    c.target = gfx::rl(eye + sim::forwardFrom(yaw, pitch));
    c.up = gfx::rl(up * std::cos(roll_) + sim::rightFrom(yaw) * std::sin(roll_));
    // raylib wants the vertical angle; players think in horizontal ones.
    c.fovy = 2 * std::atan(std::tan(sim::radians(fov_) / 2) / aspect) * RAD2DEG;
    return c;
}

Camera3D CameraRig::chase(const sim::World& world) const {
    // Over the shoulder, pulled in if a wall is in the way.
    const sim::View& v = in_.view;
    sim::Vec3 at = v.eye - sim::forwardFrom(v.yaw, 0) * 3.0f + sim::Vec3{0, 0.9f, 0} + sim::rightFrom(v.yaw) * 0.7f;
    for (float t = 0.9f; t > 0.1f && !world.canSee(v.eye, at); t -= 0.1f) at = sim::lerp(v.eye, at, t);
    Camera3D c{};
    c.position = gfx::rl(at);
    c.target = gfx::rl(v.eye + sim::forwardFrom(v.yaw, v.pitch * 0.5f) * 6.0f);
    c.up = {0, 1, 0};
    c.fovy = 55;
    return c;
}

Camera3D CameraRig::fallen(const sim::World& world, const sim::Fallen& banana, sim::Vec3 at) {
    const Camera3D from = firstPerson();
    const sim::Vec3 middle = at + sim::Vec3{0, 0.3f, 0};
    if (banana.age < 0.1f) watched_ = middle;
    watched_ = middle + (watched_ - middle) * std::exp(-9 * in_.seconds);

    // Where it is heading: behind and above, turning. Pulled in if a wall is in the way.
    const float turn = in_.view.yaw + 0.25f * banana.age;
    const sim::Vec3 wanted = watched_ + sim::forwardFrom(turn, 0) * -2.7f + sim::Vec3{0, 1.5f, 0};
    sim::Vec3 away = wanted;
    for (float t = 0.9f; t > 0.15f && !world.canSee(watched_, away); t -= 0.1f) away = sim::lerp(watched_, wanted, t);

    // Ease from the eye to there.
    const float x = std::clamp(banana.age / 0.7f, 0.0f, 1.0f), ease = x * x * (3 - 2 * x);
    const auto vec = [](Vector3 v) { return sim::Vec3{v.x, v.y, v.z}; };
    Camera3D c = from;
    c.position = gfx::rl(sim::lerp(vec(from.position), away, ease));
    c.target = gfx::rl(sim::lerp(vec(from.target), watched_, std::min(1.0f, ease * 1.6f)));
    c.up = {0, 1, 0};
    c.fovy = std::lerp(from.fovy, 55.0f, ease);
    return c;
}
