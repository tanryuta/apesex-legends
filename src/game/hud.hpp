#pragma once
// The interface during play. Everything here only reads the game. Positions are in ui units:
// the window is always 720 tall. See ui.hpp.
#include "scene.hpp"
#include "settings.hpp"

struct HudFrame {
    int viewer = 0;                // whose eyes we are looking through
    const CameraRig* rig = nullptr;
    Camera3D camera{};
    std::string prompt;            // what the use key would do here
    bool showPattern = false;
    bool scoreboard = false;       // Tab is held
    bool choosing = false;         // the loadout menu is open
};

void drawHud(const Session& session, const Feedback& feedback, const Scene& scene, const Settings& settings,
             const HudFrame& frame);

// Two columns of cards: click one to carry it.
// Returns the weapon clicked, or -1.
int drawLoadoutMenu(const Session& session, const Scene& scene, const Settings& settings);
