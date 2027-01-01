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
        const std::vector<sim::Rope>* ropes = nullptr;  // the world's, for the hand on a rope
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
    // On a rope: 0 to 1 as the off-hand reaches it, where it holds, which way the rope runs,
    // and how far you have ridden it, for the fingers' grip.
    float ropeGrip() const { return ropeGrip_; }
    sim::Vec3 ropeHand() const { return in_.view.eye + ropeHand_; }
    sim::Vec3 ropeAlong() const { return ropeAlong_; }
    float climbed() const { return climbed_; }

private:
    Input in_;
    bool cut_ = true, scoped_ = false, sighted_ = false, grounded_ = true;
    float fov_, aim_ = 0, roll_ = 0, dip_ = 0, falling_ = 0, scopeAge_ = 0, scopeClear_ = 0;
    float yaw_ = 0, pitch_ = 0;
    viewmodel::Hold sway_;
    sim::Vec3 watched_;  // the banana, followed smoothly
    float ropeGrip_ = 0, climbed_ = 0;
    sim::Vec3 ropeHand_, ropeAlong_{0, 1, 0}, lastEye_;  // ropeHand_ from the eye, so it comes along when you let go
};
