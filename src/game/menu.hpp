#pragma once
// Menus: a list of rows you pick with the mouse or the arrow keys. The main menu and the
// pause screen share it, and both open the same settings page.
#include <string>
#include <vector>

#include "settings.hpp"

struct MenuRow {
    std::string label;
    std::string value;  // empty for a button; otherwise shown between arrows and adjustable
};

struct MenuResult {
    int pressed = -1;    // row index of a button that was chosen
    int adjusted = -1;   // row index of a value that was changed
    int direction = 0;   // -1 or 1
    bool back = false;   // Esc
};

class MenuList {
public:
    // Reads input for the rows and draws them. Call between BeginDrawing and EndDrawing.
    MenuResult run(const std::vector<MenuRow>& rows, int centreX, int top);
    void reset() { selected_ = 0; }

private:
    int selected_ = 0;
};

// The settings page. Changes `s` straight away, so sensitivity and volume can be felt and
// heard at once.
enum class SettingsChoice { Stay, Back, Controls };
SettingsChoice settingsPage(MenuList& list, Settings& s, int centreX, int top);

// The controls page: click an action (or press Enter on it), then press the key you want.
// A key that is already in use swaps with it, so nothing ends up bound twice.
class ControlsPage {
public:
    // Returns true when the player goes back.
    bool run(Settings& s, int centreX, int top);
    void reset() { selected_ = 0; waiting_ = -1; }
    bool capturing() const { return waiting_ >= 0; }

private:
    int selected_ = 0;
    int waiting_ = -1;  // the action waiting for a key, or -1
};

// A short name for a raylib key code: "W", "Space", "L Ctrl".
const char* keyName(int key);

// Applies the settings that belong to the window and the sound device.
void applyToDevice(const Settings& s);
