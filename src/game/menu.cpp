#include "menu.hpp"

#include <algorithm>
#include <cmath>

#include "ui.hpp"

namespace {

constexpr float kTitleY = 66, kPagesTop = 170;
constexpr float kRow = 42, kRowGap = 5, kRowWidth = 480;

// The look every row in every menu shares.
void drawRow(const Rectangle& box, bool selected, Color back = ui::kGold) {
    ui::panel(box.x, box.y, box.width, box.height, selected ? back : ui::kPanelSolid);
}

int rowUnderMouse(const std::vector<Rectangle>& boxes) {
    const Vector2 mouse = ui::mouse();
    for (std::size_t i = 0; i < boxes.size(); ++i)
        if (CheckCollisionPointRec(mouse, boxes[i])) return static_cast<int>(i);
    return -1;
}

// The mouse only takes over when it moves, so a resting pointer doesn't fight the keys.
bool mouseActive() {
    const Vector2 moved = GetMouseDelta();
    return moved.x != 0 || moved.y != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

}  // namespace

void menuTitle(const std::string& title) { ui::text(title, ui::width() / 2, kTitleY, 84, ui::kGold, ui::Align::Centre); }

MenuResult MenuList::run(const std::vector<MenuRow>& rows, float top) {
    const int count = static_cast<int>(rows.size());
    const float left = (ui::width() - kRowWidth) / 2;
    std::vector<Rectangle> boxes;
    for (int i = 0; i < count; ++i) boxes.push_back({left, top + static_cast<float>(i) * (kRow + kRowGap), kRowWidth, kRow});

    selected_ = std::min(selected_, count - 1);
    if (IsKeyPressed(KEY_DOWN)) selected_ = (selected_ + 1) % count;
    if (IsKeyPressed(KEY_UP)) selected_ = (selected_ + count - 1) % count;
    const int hovered = rowUnderMouse(boxes);
    if (hovered >= 0 && mouseActive()) selected_ = hovered;

    MenuResult result;
    result.back = IsKeyPressed(KEY_ESCAPE);
    const bool clicked = hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (rows[static_cast<std::size_t>(selected_)].value.empty()) {
        if (clicked || IsKeyPressed(KEY_ENTER)) result.pressed = selected_;
    } else {
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_ENTER)) result.direction = 1;
        if (IsKeyPressed(KEY_LEFT)) result.direction = -1;
        // The value sits in the right-hand half: click its left side for less, right for more.
        if (clicked) result.direction = ui::mouse().x < left + kRowWidth * 0.75f ? -1 : 1;
        if (result.direction != 0) result.adjusted = selected_;
    }

    for (int i = 0; i < count; ++i) {
        const MenuRow& row = rows[static_cast<std::size_t>(i)];
        const Rectangle& b = boxes[static_cast<std::size_t>(i)];
        const bool on = i == selected_;
        const Color ink = on ? ui::kDark : ui::kInk;
        const float y = b.y + 6;
        drawRow(b, on);
        if (row.value.empty()) {
            ui::text(row.label, b.x + b.width / 2, y, 28, ink, ui::Align::Centre);
            continue;
        }
        ui::text(row.label, b.x + 18, y, 28, ink);
        ui::text(row.value, b.x + b.width * 0.75f, y, 28, ink, ui::Align::Centre);
        ui::text("<", b.x + b.width / 2 + 12, y, 28, ink);
        ui::text(">", b.x + b.width - 18, y, 28, ink, ui::Align::Right);
    }
    return result;
}

void SettingsPages::reset() {
    list_.reset();
    controls_ = false;
    selected_ = 0;
    waiting_ = -1;
}

bool SettingsPages::run(Settings& s) {
    if (controls_) {
        runControls(s);
        return false;
    }
    return runSettings(s);
}

bool SettingsPages::runSettings(Settings& s) {
    const auto percent = [](float v) { return std::to_string(static_cast<int>(std::round(v * 100))) + "%"; };
    const auto onOff = [](bool on) { return on ? "On" : "Off"; };
    enum { MouseSpeed, Fov, Volume, Effects, Interface, Bots, Fullscreen, Hints, Controls, Back };
    const MenuResult r = list_.run({{"Mouse speed", TextFormat("%.2f", static_cast<double>(s.sensitivity))},
                                    {"Field of view", TextFormat("%.0f", static_cast<double>(s.fov))},
                                    {"Master volume", percent(s.volume)},
                                    {"Guns and steps", percent(s.effectsVolume)},
                                    {"Hits and kills", percent(s.interfaceVolume)},
                                    {"Bots (next match)", difficultyName(s.difficulty)},
                                    {"Fullscreen", onOff(s.fullscreen)},
                                    {"Key hints", onOff(s.help)},
                                    {"Controls"},
                                    {"Back"}},
                                   kPagesTop);
    const auto step = static_cast<float>(r.direction);
    switch (r.adjusted) {
    case MouseSpeed: s.sensitivity += 0.05f * step; break;
    case Fov: s.fov += step; break;
    case Volume: s.volume += 0.05f * step; break;
    case Effects: s.effectsVolume += 0.05f * step; break;
    case Interface: s.interfaceVolume += 0.05f * step; break;
    case Bots: s.difficulty += r.direction; break;
    case Fullscreen: s.fullscreen = !s.fullscreen; break;
    case Hints: s.help = !s.help; break;
    default: break;
    }
    if (r.adjusted >= 0) {
        s = clamped(s);
        applyToDevice(s);
    }
    if (r.pressed == Controls) controls_ = true;
    const bool leave = r.back || r.pressed == Back;
    if (leave) reset();
    return leave;
}

void SettingsPages::runControls(Settings& s) {
    // Two columns of actions, then Reset and Back under them.
    constexpr int kRows = (kActions + 1) / 2, kReset = kActions, kCount = kActions + 2;
    constexpr float kColumn = 380, kGap = 20;
    const float left = ui::width() / 2 - kColumn - kGap / 2;
    std::vector<Rectangle> boxes;
    for (int i = 0; i < kCount; ++i) {
        const int column = i < kActions ? i / kRows : i - kActions, row = i < kActions ? i % kRows : kRows;
        boxes.push_back({left + static_cast<float>(column) * (kColumn + kGap),
                         kPagesTop + static_cast<float>(row) * (kRow + kRowGap) + (i < kActions ? 0.0f : 12.0f), kColumn, kRow});
    }

    if (waiting_ >= 0) {
        // Waiting for a key. Esc cancels. A key that is already in use swaps with it, so
        // nothing ends up bound twice.
        if (IsKeyPressed(KEY_ESCAPE)) {
            waiting_ = -1;
        } else if (const int key = GetKeyPressed(); key > 0) {
            const auto mine = static_cast<std::size_t>(waiting_);
            for (int& k : s.keys)
                if (k == key) k = s.keys[mine];
            s.keys[mine] = key;
            waiting_ = -1;
        }
    } else {
        if (IsKeyPressed(KEY_DOWN)) selected_ = (selected_ + 1) % kCount;
        if (IsKeyPressed(KEY_UP)) selected_ = (selected_ + kCount - 1) % kCount;
        if (IsKeyPressed(KEY_RIGHT) && selected_ < kActions) selected_ = std::min(kActions - 1, selected_ + kRows);
        if (IsKeyPressed(KEY_LEFT) && selected_ < kActions) selected_ = std::max(0, selected_ - kRows);
        const int hovered = rowUnderMouse(boxes);
        if (hovered >= 0 && mouseActive()) selected_ = hovered;
        const bool chosen = IsKeyPressed(KEY_ENTER) || (hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
        if (chosen && selected_ < kActions) waiting_ = selected_;
        if (chosen && selected_ == kReset) s.keys = defaultKeys();
        if (IsKeyPressed(KEY_ESCAPE) || (chosen && selected_ > kReset)) {
            reset();
            return;
        }
    }

    for (int i = 0; i < kCount; ++i) {
        const Rectangle& b = boxes[static_cast<std::size_t>(i)];
        const bool asking = i == waiting_, on = i == selected_ || asking;
        const Color ink = on ? ui::kDark : ui::kInk;
        drawRow(b, on, asking ? ui::kGood : ui::kGold);
        if (i >= kActions) {
            ui::text(i == kReset ? "Reset to defaults" : "Back", b.x + b.width / 2, b.y + 6, 28, ink, ui::Align::Centre);
            continue;
        }
        const auto a = static_cast<Action>(i);
        ui::text(actionName(a), b.x + 16, b.y + 7, 26, ink);
        ui::text(asking ? "press a key" : keyName(s.key(a)), b.x + b.width - 16, b.y + 7, 26, ink, ui::Align::Right);
    }
}

void applyToDevice(const Settings& s) {
    if (IsAudioDeviceReady()) SetMasterVolume(s.volume);
    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) != s.fullscreen) ToggleBorderlessWindowed();
}

const char* keyName(int key) {
    if (key == 0) return "-";
    if ((key >= KEY_A && key <= KEY_Z) || (key >= KEY_ZERO && key <= KEY_NINE)) return TextFormat("%c", key);
    if (key >= KEY_F1 && key <= KEY_F12) return TextFormat("F%d", key - KEY_F1 + 1);
    if (key >= KEY_KP_0 && key <= KEY_KP_9) return TextFormat("Num %d", key - KEY_KP_0);
    switch (key) {
    case KEY_SPACE: return "Space";
    case KEY_LEFT_CONTROL: return "L Ctrl";
    case KEY_RIGHT_CONTROL: return "R Ctrl";
    case KEY_LEFT_SHIFT: return "L Shift";
    case KEY_RIGHT_SHIFT: return "R Shift";
    case KEY_LEFT_ALT: return "L Alt";
    case KEY_RIGHT_ALT: return "R Alt";
    case KEY_TAB: return "Tab";
    case KEY_CAPS_LOCK: return "Caps Lock";
    case KEY_ENTER: return "Enter";
    case KEY_BACKSPACE: return "Backspace";
    case KEY_UP: return "Up";
    case KEY_DOWN: return "Down";
    case KEY_LEFT: return "Left";
    case KEY_RIGHT: return "Right";
    case KEY_GRAVE: return "`";
    case KEY_MINUS: return "-";
    case KEY_EQUAL: return "=";
    case KEY_COMMA: return ",";
    case KEY_PERIOD: return ".";
    case KEY_SLASH: return "/";
    case KEY_SEMICOLON: return ";";
    case KEY_APOSTROPHE: return "'";
    case KEY_LEFT_BRACKET: return "[";
    case KEY_RIGHT_BRACKET: return "]";
    case KEY_BACKSLASH: return "\\";
    default: return TextFormat("Key %d", key);
    }
}
