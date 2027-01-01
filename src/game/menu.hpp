#pragma once
// Menus: a list of rows you pick with the mouse or the arrow keys, and the pages made of
// them. The main menu and the pause screen share the same settings and controls pages.
#include <string>
#include <vector>

#include "settings.hpp"

struct MenuRow {
    std::string label;
    std::string value = "";  // empty for a button; otherwise shown between arrows and adjustable
};

struct MenuResult {
    int pressed = -1;    // row index of a button that was chosen
    int adjusted = -1;   // row index of a value that was changed
    int direction = 0;   // -1 or 1
    bool back = false;   // Esc
};

class MenuList {
public:
    // Reads input for the rows and draws them, centred, from `top` down. In ui units.
    MenuResult run(const std::vector<MenuRow>& rows, float top);
    void reset() { selected_ = 0; }

private:
    int selected_ = 0;
};

// The settings page, and the controls page behind it.
class SettingsPages {
public:
    // Changes `s` straight away, so mouse speed and volume can be felt and heard at once.
    // Returns true when the player goes back out.
    bool run(Settings& s);
    void reset();
    const char* title() const { return controls_ ? "CONTROLS" : "SETTINGS"; }

private:
    bool runSettings(Settings& s);
    void runControls(Settings& s);
    MenuList list_;
    bool controls_ = false;
    int selected_ = 0, waiting_ = -1;  // on the controls page: the row, and the one awaiting a key
};

// Three cards, one for each way to play, side by side.
class ModePicker {
public:
    struct Result {
        int chosen = -1;    // a sim::GameMode, clicked or picked with Enter
        bool back = false;  // Esc
    };
    Result run(float top);
    void reset() { selected_ = 0; }

private:
    int selected_ = 0;
};

const char* keyName(int key);
// Applies the settings that belong to the window and the sound device.
void applyToDevice(const Settings& s);
void menuTitle(const std::string& title);
float menuLeft();  // where menu columns start, in ui units
