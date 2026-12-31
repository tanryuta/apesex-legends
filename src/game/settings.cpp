#include "settings.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <locale>
#include <sstream>

Settings clamped(Settings s) {
    s.sensitivity = std::clamp(s.sensitivity, 0.2f, 5.0f);
    s.fov = std::clamp(s.fov, 80.0f, 110.0f);
    s.volume = std::clamp(s.volume, 0.0f, 1.0f);
    s.difficulty = std::clamp(s.difficulty, 0, 2);
    s.mainWeapon = std::clamp(s.mainWeapon, 0, 2);
    s.secondaryWeapon = std::clamp(s.secondaryWeapon, 0, 2);
    if (s.secondaryWeapon == s.mainWeapon) s.secondaryWeapon = (s.mainWeapon + 1) % 3;
    return s;
}

std::string toText(const Settings& s) {
    std::ostringstream out;
    out.imbue(std::locale::classic());  // always 1.5, never 1,5
    out << "sensitivity = " << s.sensitivity << "\nfov = " << s.fov << "\nvolume = " << s.volume
        << "\nmain = " << s.mainWeapon << "\nsecondary = " << s.secondaryWeapon << "\ndifficulty = " << s.difficulty << "\nfullscreen = " << s.fullscreen << "\nhelp = " << s.help << "\n";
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
        else if (name == "main") s.mainWeapon = static_cast<int>(value);
        else if (name == "secondary") s.secondaryWeapon = static_cast<int>(value);
        else if (name == "fullscreen") s.fullscreen = value != 0;
        else if (name == "help") s.help = value != 0;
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
