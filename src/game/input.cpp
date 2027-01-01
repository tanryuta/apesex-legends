#include "input.hpp"

#include <raylib.h>

#include <utility>

namespace {
// Selections that depend on what is carried, worked out in take().
constexpr int kPickPrimary = 100, kPickSecondary = 101, kPickLast = 102;
}  // namespace

bool PlayerInput::down(Action a) const { return settings_.key(a) > 0 && IsKeyDown(settings_.key(a)); }
bool PlayerInput::pressed(Action a) const { return settings_.key(a) > 0 && IsKeyPressed(settings_.key(a)); }

bool PlayerInput::aiming(const sim::Fighter& me) const {
    return (holdAim || IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) && !menuOpen && !me.weapon().melee;
}

void PlayerInput::release() {
    taps_ = {};
    holdFire_ = true;
    settling_ = 2;  // the cursor jumps to the middle, which must not turn the view
}

void PlayerInput::poll(float zoom) {
    if (settling_ > 0) {
        --settling_;
    } else if (!menuOpen) {
        const float perPixel = 0.0022f * settings_.sensitivity / zoom;
        const Vector2 mouse = GetMouseDelta();
        yaw_ = sim::wrapAngle(yaw_ + mouse.x * perPixel);
        pitch_ = std::clamp(pitch_ - mouse.y * perPixel, sim::radians(-89), sim::radians(89));
    }
    taps_.fire |= IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    taps_.use |= pressed(Action::Use);
    taps_.crouch |= pressed(Action::Slide);
    taps_.reload |= pressed(Action::Reload);
    const float wheel = GetMouseWheelMove();
    taps_.jump |= pressed(Action::Jump) || wheel < 0;  // wheel down jumps: many bind it for hops
    taps_.forward |= wheel > 0;                        // wheel up taps forward, for tap strafing

    if (pressed(Action::Primary)) select_ = kPickPrimary;
    if (pressed(Action::Secondary)) select_ = kPickSecondary;
    if (pressed(Action::Melee)) select_ = sim::kBanana;
    if (pressed(Action::Longshot)) select_ = sim::kLongshot;
    if (pressed(Action::LastWeapon)) select_ = kPickLast;
}

sim::Command PlayerInput::take(const sim::Fighter& me) {
    const Taps taps = std::exchange(taps_, {});
    // Two wheel notches in a row must be two presses, so let go for a step in between:
    // a tap that comes too soon waits for the next one.
    const bool jumpTap = taps.jump && !jumpTapBefore_, forwardTap = taps.forward && !forwardTapBefore_;
    taps_.jump = taps.jump && !jumpTap;
    taps_.forward = taps.forward && !forwardTap;
    jumpTapBefore_ = jumpTap;
    forwardTapBefore_ = forwardTap;
    const bool button = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    if (!button && !taps.fire) holdFire_ = false;

    sim::Command c;
    c.yaw = yaw_;
    c.pitch = pitch_;
    c.forward = static_cast<float>(down(Action::Forward) || forwardTap) - static_cast<float>(down(Action::Back));
    c.strafe = static_cast<float>(down(Action::Right)) - static_cast<float>(down(Action::Left));
    c.jump = down(Action::Jump) || jumpTap;
    c.crouch = down(Action::Slide) || taps.crouch;
    c.sprint = down(Action::Sprint);
    c.use = down(Action::Use) || taps.use;
    c.reload = taps.reload;
    c.fire = (button || taps.fire) && !holdFire_ && !menuOpen;
    c.ads = aiming(me);
    c.buy = std::exchange(buy_, -1);
    switch (const int pick = std::exchange(select_, -1)) {
    case kPickPrimary: c.selectWeapon = me.primary; break;
    case kPickSecondary: c.selectWeapon = me.secondary; break;
    case kPickLast: c.selectWeapon = me.owns(me.lastGun) && me.lastGun != me.activeGun ? me.lastGun : me.bestGun(); break;
    default: c.selectWeapon = pick; break;
    }
    return c;
}
