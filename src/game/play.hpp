#pragma once
// The two screens of the program. Each runs until the player leaves it.
#include "options.hpp"
#include "scene.hpp"
#include "settings.hpp"
#include "sound.hpp"

// What both screens draw and play with. It lives as long as the window.
struct Stage {
    Scene scene;
    Sounds sounds;
    Settings settings;
};

// One game. Returns true to go to the main menu, or false to quit.
bool play(Stage& stage, const Options& options);
// The main menu, with a bot match playing behind it. Fills in `options` and returns true to
// start a game, or false to quit.
bool mainMenu(Stage& stage, Options& options);
