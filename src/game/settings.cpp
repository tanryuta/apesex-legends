#include "settings.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <locale>
#include <sstream>

std::array<int, kActions> defaultKeys() {
    // W S A D, Space, Left Ctrl, Left Shift, E, R, 1 2 3 4, Q, B
    return {87, 83, 65, 68, 32, 341, 340, 69, 82, 49, 50, 51, 52, 81, 66};
}

const char* actionName(Action a) {
    static const char* const names[] = {"Forward", "Back", "Left", "Right", "Jump", "Slide / crouch", "Sprint",
                                        "Doors and ropes", "Reload", "Primary", "Secondary", "Melee", "Longshot",
                                        "Last weapon", "Buy menu"};
    return names[static_cast<int>(a)];
}

const char* actionSettingName(Action a) {
    static const char* const names[] = {"key_forward", "key_back", "key_left", "key_right", "key_jump", "key_slide",
                                        "key_sprint", "key_use", "key_reload", "key_primary", "key_secondary",
                                        "key_melee", "key_longshot", "key_last_weapon", "key_buy"};
    return names[static_cast<int>(a)];
}

Settings clamped(Settings s) {
    s.sensitivity = std::clamp(s.sensitivity, 0.2f, 5.0f);
    s.fov = std::clamp(s.fov, 80.0f, 110.0f);
    s.volume = std::clamp(s.volume, 0.0f, 1.0f);
    s.effectsVolume = std::clamp(s.effectsVolume, 0.0f, 1.0f);
    s.interfaceVolume = std::clamp(s.interfaceVolume, 0.0f, 1.0f);
    for (int& k : s.keys)
        if (k <= 0 || k > 400) k = 0;  // 0: not bound
    s.difficulty = std::clamp(s.difficulty, 0, 2);
    return s;
}

std::string toText(const Settings& s) {
    std::ostringstream out;
    out.imbue(std::locale::classic());  // always 1.5, never 1,5
    out << "sensitivity = " << s.sensitivity << "\nfov = " << s.fov << "\nvolume = " << s.volume
        << "\ndifficulty = " << s.difficulty << "\nfullscreen = " << s.fullscreen << "\nhelp = " << s.help << "\neffects_volume = " << s.effectsVolume
        << "\ninterface_volume = " << s.interfaceVolume << "\n";
    for (int a = 0; a < kActions; ++a)
        out << actionSettingName(static_cast<Action>(a)) << " = " << s.keys[static_cast<std::size_t>(a)] << "\n";
    return out.str();
}

Settings fromText(const std::string& text) {
    Settings s;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream in(line);
        in.imbue(std::locale::classic());
        std::string name, equals;
        float value = 0;
        if (!(in >> name >> equals >> value) || equals != "=" || !std::isfinite(value)) continue;
        value = std::clamp(value, -1000.0f, 1000.0f);  // safe to turn into an int
        if (name == "sensitivity") s.sensitivity = value;
        else if (name == "fov") s.fov = value;
        else if (name == "volume") s.volume = value;
        else if (name == "difficulty") s.difficulty = static_cast<int>(value);
        else if (name == "fullscreen") s.fullscreen = value != 0;
        else if (name == "help") s.help = value != 0;
        else if (name == "effects_volume") s.effectsVolume = value;
        else if (name == "interface_volume") s.interfaceVolume = value;
        else
            for (int a = 0; a < kActions; ++a)
                if (name == actionSettingName(static_cast<Action>(a))) s.keys[static_cast<std::size_t>(a)] = static_cast<int>(value);
    }
    return clamped(s);
}

Settings loadSettings(const std::string& file) {
    std::ifstream in(file);
    std::ostringstream text;
    if (in) text << in.rdbuf();
    return fromText(text.str());
}

bool saveSettings(const Settings& s, const std::string& file) {
    std::ofstream out(file);
    out << toText(s);
    return static_cast<bool>(out);
}

const char* difficultyName(int difficulty) {
    static const char* const names[] = {"Easy", "Normal", "Hard"};
    return names[std::clamp(difficulty, 0, 2)];
}
