#pragma once
// What the player can change, and keeping it between runs in a small text file. No raylib
// here, so the tests can check it.
#include <string>

struct Settings {
    float sensitivity = 1.0f;  // times the base mouse speed
    float fov = 95;            // degrees, side to side
    float volume = 0.8f;       // 0 to 1
    int mainWeapon = 0, secondaryWeapon = 1;  // 0 Carbine, 1 SMG, 2 Scattergun; never the same
    int difficulty = 1;        // 0 easy, 1 normal, 2 hard
    bool fullscreen = false;
    bool help = true;          // the key list at the bottom of the screen
    bool operator==(const Settings&) const = default;
};

// Brings every value into its allowed range.
Settings clamped(Settings s);
std::string toText(const Settings& s);
// Reads "name = value" lines. Unknown names, bad values and missing lines are skipped and
// keep their defaults, so a damaged or older file can never stop the game from starting.
Settings fromText(const std::string& text);

Settings loadSettings(const std::string& file);
bool saveSettings(const Settings& s, const std::string& file);

const char* difficultyName(int difficulty);
