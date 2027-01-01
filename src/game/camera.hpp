#pragma once
// The first-person camera's feel: zoom, a lean into strafes, a dip on landing, and the gun
// trailing slightly behind a turn. All of it is drawing only: aim and hit boxes never move.
#include <raylib.h>

#include "../sim/world.hpp"
#include "viewmodel.hpp"

class CameraRig {
public:
    explicit CameraRig(float baseFov) : fov_(baseFov) {}

    struct Input {
        const sim::Fighter* fighter = nullptr;
        sim::View view;          // blended between steps, with the newest mouse reading if it's you
        bool aiming = false;
        float baseFov = 95;      // from the settings
        float seconds = 0;       // since the last frame
    };
    void update(const Input& in);
    void reset() { cut_ = true; }  // looking through someone else now: jump, don't glide

    Camera3D firstPerson() const;
    Camera3D chase(const sim::World& world) const;
    // After a knock-out: rises out of your eyes and circles slowly round your banana.
    Camera3D fallen(const sim::World& world, const sim::Fallen& banana, sim::Vec3 at);

    float aim() const { return aim_; }          // 0 at the hip, 1 with the sight at the eye
    bool scoped() const { return scoped_; }     // the scope fills the screen
    float scopeClear() const { return scopeClear_; }  // 0 to 1: opening up after coming to the eye
    bool sighted() const { return sighted_; }   // looking down an open sight: no crosshair needed
    viewmodel::Hold sway() const { return sway_; }
    const sim::View& view() const { return in_.view; }

private:
    Input in_;
    bool cut_ = true, scoped_ = false, sighted_ = false, grounded_ = true;
    float fov_, aim_ = 0, roll_ = 0, dip_ = 0, falling_ = 0, scopeAge_ = 0, scopeClear_ = 0;
    float yaw_ = 0, pitch_ = 0;
    viewmodel::Hold sway_;
    sim::Vec3 watched_;  // the banana, followed smoothly
};
