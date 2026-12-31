#pragma once
// What the player can change, and keeping it between runs in a small text file. No raylib
// here, so the tests can check it.
#include <array>
#include <string>

// Everything you can rebind. Mouse buttons stay as they are: left fires, right aims.
enum class Action {
    Forward, Back, Left, Right, Jump, Slide, Sprint, Use, Reload,
    Primary, Secondary, Melee, Longshot, LastWeapon, BuyMenu, Count
};
inline constexpr int kActions = static_cast<int>(Action::Count);
const char* actionName(Action a);       // for the controls page
const char* actionSettingName(Action a);  // in the settings file
// raylib's key codes, written out here so this file needs no raylib.
std::array<int, kActions> defaultKeys();

struct Settings {
    float sensitivity = 1.0f;  // times the base mouse speed
    float fov = 95;            // degrees, side to side
    float volume = 0.8f;       // 0 to 1: everything
    float effectsVolume = 1;   // guns, steps, doors: times `volume`
    float interfaceVolume = 1; // hit, kill and round sounds: times `volume`
    int difficulty = 1;        // 0 easy, 1 normal, 2 hard
    bool fullscreen = false;
    bool help = false;         // the key list at the bottom of the screen
    std::array<int, kActions> keys = defaultKeys();
    int key(Action a) const { return keys[static_cast<std::size_t>(a)]; }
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
