#pragma once
// Turns the keyboard and mouse into a sim::Command, using the keys from the settings.
#include "../sim/world.hpp"
#include "settings.hpp"

class PlayerInput {
public:
    PlayerInput(const Settings& settings, float yaw) : settings_(settings), yaw_(yaw) {}

    // Once per drawn frame. `zoom` is the sight's: mouse speed is divided by it, so the world
    // moves past every sight at the same speed on screen.
    void poll(float zoom);
    // Once per simulation step.
    sim::Command take(const sim::Fighter& me);

    bool aiming(const sim::Fighter& me) const;  // looking down a sight
    void face(float yaw, float pitch = 0) { yaw_ = yaw; pitch_ = pitch; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    void choose(int gun) { choose_ = gun; }
    // Forget anything pressed and ignore the mouse button until it is let go: the click that
    // closed a menu must not also fire the gun.
    void release();

    bool menuOpen = false;  // the loadout menu has the mouse
    bool holdAim = false;   // --ads

private:
    bool down(Action a) const;
    bool pressed(Action a) const;

    const Settings& settings_;
    float yaw_, pitch_ = 0;
    // Presses since the last step. On a fast monitor several frames go by between steps, and a
    // quick tap in one of them must not be lost.
    struct Taps {
        bool fire = false, jump = false, use = false, crouch = false, reload = false, forward = false;
    } taps_;
    bool jumpTapBefore_ = false, forwardTapBefore_ = false, holdFire_ = true;
    int settling_ = 0;  // frames left to ignore the mouse, just after the cursor was caught or freed
    int select_ = -1, choose_ = -1;
};
