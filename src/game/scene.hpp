#pragma once
// Draws the 3D world: the level, the fighters, shots, and the gun in your hands.
#include <array>

#include "camera.hpp"
#include "feedback.hpp"
#include "level.hpp"
#include "models.hpp"

extern const Color kHorizon;  // the sky at eye level, and the fog

class Scene {
public:
    void load();
    void unload();
    // Builds the level for a session. Call unloadLevel() when that session ends.
    void loadLevel(const Session& session);
    void unloadLevel() { level.unload(); }

    // Everything but your own gun. `blend` is how far between the last two steps we are;
    // `hidden` is a fighter to leave out, because the camera is in their head, or -1.
    void drawWorld(const Session& session, const Feedback& feedback, const Camera3D& camera, float blend, float seconds,
                   int hidden, float fog = 0.0045f);
    // Your arms and weapon, in front of everything.
    void drawHands(const Session& session, const Feedback& feedback, const CameraRig& rig, const Camera3D& camera, int viewer);
    // A white picture of a weapon, fitted into `box`. In interface units.
    void drawIcon(int weapon, Rectangle box, Color tint) const;

    gfx::Kit kit;
    LevelView level;

private:
    void makeIcons();
    std::array<RenderTexture2D, sim::kWeaponCount> icons_{};
};

// How a model stands for the state a fighter is in.
models::Pose poseOf(const sim::Fighter& f, const sim::View& at, const Feedback::Look& look);
