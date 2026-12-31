#include "menu.hpp"

#include <raylib.h>

#include <algorithm>

namespace {
constexpr int kRowHeight = 46, kWidth = 520, kSize = 26;
}

MenuResult MenuList::run(const std::vector<MenuRow>& rows, int centreX, int top) {
    MenuResult result;
    const int count = static_cast<int>(rows.size());
    if (selected_ >= count) selected_ = 0;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) selected_ = (selected_ + 1) % count;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) selected_ = (selected_ + count - 1) % count;

    // The mouse only takes over when it moves, so a resting pointer doesn't fight the keys.
    const Vector2 mouse = GetMousePosition(), moved = GetMouseDelta();
    int hovered = -1;
    const auto left = static_cast<float>(centreX) - static_cast<float>(kWidth) / 2;
    for (int i = 0; i < count; ++i) {
        const Rectangle box{left, static_cast<float>(top + i * kRowHeight), kWidth, kRowHeight - 6};
        if (CheckCollisionPointRec(mouse, box)) hovered = i;
    }
    if (hovered >= 0 && (moved.x != 0 || moved.y != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) selected_ = hovered;

    const bool adjustable = !rows[static_cast<std::size_t>(selected_)].value.empty();
    const bool clicked = hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (adjustable) {
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) || IsKeyPressed(KEY_ENTER)) result.direction = 1;
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) result.direction = -1;
        // The value sits in the right-hand half: click its left side for less, right for more.
        if (clicked) result.direction = mouse.x < left + kWidth * 0.75f ? -1 : 1;
        if (result.direction != 0) result.adjusted = selected_;
    } else if (clicked || IsKeyPressed(KEY_ENTER)) {
        result.pressed = selected_;
    }
    result.back = IsKeyPressed(KEY_ESCAPE);

    for (int i = 0; i < count; ++i) {
        const MenuRow& row = rows[static_cast<std::size_t>(i)];
        const bool on = i == selected_;
        const int x = static_cast<int>(left), y = top + i * kRowHeight;
        DrawRectangle(x, y, kWidth, kRowHeight - 6, on ? Color{255, 214, 90, 235} : Color{10, 14, 20, 170});
        const Color ink = on ? Color{24, 20, 8, 255} : RAYWHITE;
        const int textY = y + (kRowHeight - 6 - kSize) / 2;
        if (row.value.empty()) {
            DrawText(row.label.c_str(), centreX - MeasureText(row.label.c_str(), kSize) / 2, textY, kSize, ink);
        } else {
            DrawText(row.label.c_str(), x + 18, textY, kSize, ink);
            const int mid = x + kWidth * 3 / 4;
            DrawText(row.value.c_str(), mid - MeasureText(row.value.c_str(), kSize) / 2, textY, kSize, ink);
            DrawText("<", x + kWidth / 2 + 8, textY, kSize, ink);
            DrawText(">", x + kWidth - 26, textY, kSize, ink);
        }
    }
    return result;
}

SettingsChoice settingsPage(MenuList& list, Settings& s, int centreX, int top) {
    const auto percent = [](float v) { return TextFormat("%.0f%%", static_cast<double>(v * 100)); };
    const std::vector<MenuRow> rows = {
        {"Mouse speed", TextFormat("%.2f", static_cast<double>(s.sensitivity))},
        {"Field of view", TextFormat("%.0f", static_cast<double>(s.fov))},
        {"Master volume", percent(s.volume)},
        {"Guns and steps", percent(s.effectsVolume)},
        {"Hits and kills", percent(s.interfaceVolume)},
        {"Bots (next match)", difficultyName(s.difficulty)},
        {"Fullscreen", s.fullscreen ? "On" : "Off"},
        {"Show key hints", s.help ? "On" : "Off"},
        {"Controls", ""},
        {"Back", ""},
    };
    const MenuResult r = list.run(rows, centreX, top);
    const auto step = static_cast<float>(r.direction);
    switch (r.adjusted) {
    case 0: s.sensitivity += 0.05f * step; break;
    case 1: s.fov += step; break;
    case 2: s.volume += 0.05f * step; break;
    case 3: s.effectsVolume += 0.05f * step; break;
    case 4: s.interfaceVolume += 0.05f * step; break;
    case 5: s.difficulty += r.direction; break;
    case 6: s.fullscreen = !s.fullscreen; break;
    case 7: s.help = !s.help; break;
    default: break;
    }
    if (r.adjusted >= 0) {
        s = clamped(s);
        applyToDevice(s);
    }
    if (r.pressed == 8) return SettingsChoice::Controls;
    return r.back || r.pressed == 9 ? SettingsChoice::Back : SettingsChoice::Stay;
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

bool ControlsPage::run(Settings& s, int centreX, int top) {
    // Two columns of actions, then Reset and Back under them.
    constexpr int kRows = (kActions + 1) / 2, kColumn = 400, kHeight = 40, kGap = 20, kText = 22;
    const int count = kActions + 2;  // + reset + back
    const int left = centreX - kColumn - kGap / 2;
    const auto rowBox = [&](int i) {
        if (i < kActions) {
            const int col = i / kRows, row = i % kRows;
            return Rectangle{static_cast<float>(left + col * (kColumn + kGap)), static_cast<float>(top + row * kHeight),
                             kColumn, kHeight - 6};
        }
        const int y = top + kRows * kHeight + 12;
        return Rectangle{static_cast<float>(left + (i - kActions) * (kColumn + kGap)), static_cast<float>(y), kColumn,
                         kHeight - 6};
    };

    bool back = false;
    if (waiting_ >= 0) {
        // Waiting for a key. Esc cancels; any other key is the new binding.
        if (IsKeyPressed(KEY_ESCAPE)) {
            waiting_ = -1;
        } else if (const int key = GetKeyPressed(); key > 0) {
            auto& keys = s.keys;
            const auto mine = static_cast<std::size_t>(waiting_);
            for (std::size_t a = 0; a < keys.size(); ++a)
                if (a != mine && keys[a] == key) keys[a] = keys[mine];  // swap with whoever had it
            keys[mine] = key;
            waiting_ = -1;
        }
    } else {
        if (IsKeyPressed(KEY_DOWN)) selected_ = (selected_ + 1) % count;
        if (IsKeyPressed(KEY_UP)) selected_ = (selected_ + count - 1) % count;
        if (IsKeyPressed(KEY_RIGHT) && selected_ < kActions) selected_ = std::min(kActions - 1, selected_ + kRows);
        if (IsKeyPressed(KEY_LEFT) && selected_ < kActions) selected_ = std::max(0, selected_ - kRows);
        const Vector2 mouse = GetMousePosition(), moved = GetMouseDelta();
        int hovered = -1;
        for (int i = 0; i < count; ++i)
            if (CheckCollisionPointRec(mouse, rowBox(i))) hovered = i;
        if (hovered >= 0 && (moved.x != 0 || moved.y != 0)) selected_ = hovered;
        const bool choose = (hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ENTER);
        if (hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) selected_ = hovered;
        if (choose) {
            if (selected_ < kActions) waiting_ = selected_;
            else if (selected_ == kActions) s.keys = defaultKeys();
            else back = true;
        }
        if (IsKeyPressed(KEY_ESCAPE)) back = true;
    }

    for (int i = 0; i < count; ++i) {
        const Rectangle b = rowBox(i);
        const bool on = i == selected_;
        const bool asking = i == waiting_;
        DrawRectangleRec(b, asking ? Color{130, 230, 170, 235} : on ? Color{255, 214, 90, 235} : Color{10, 14, 20, 170});
        const Color ink = on || asking ? Color{24, 20, 8, 255} : RAYWHITE;
        const int x = static_cast<int>(b.x), y = static_cast<int>(b.y) + (kHeight - 6 - kText) / 2;
        if (i < kActions) {
            const auto a = static_cast<Action>(i);
            DrawText(actionName(a), x + 14, y, kText, ink);
            const char* k = asking ? "press a key" : keyName(s.key(a));
            DrawText(k, x + kColumn - 16 - MeasureText(k, kText), y, kText, ink);
        } else {
            const char* label = i == kActions ? "Reset to defaults" : "Back";
            DrawText(label, x + (kColumn - MeasureText(label, kText)) / 2, y, kText, ink);
        }
    }
    if (back) reset();
    return back;
}

void applyToDevice(const Settings& s) {
    if (IsAudioDeviceReady()) SetMasterVolume(s.volume);
    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) != s.fullscreen) ToggleBorderlessWindowed();
}
