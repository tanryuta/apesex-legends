#include "menu.hpp"

#include <raylib.h>

#include "../sim/weapon.hpp"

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

bool settingsPage(MenuList& list, Settings& s, int centreX, int top) {
    const std::vector<MenuRow> rows = {
        {"Mouse speed", TextFormat("%.2f", static_cast<double>(s.sensitivity))},
        {"Field of view", TextFormat("%.0f", static_cast<double>(s.fov))},
        {"Volume", TextFormat("%.0f%%", static_cast<double>(s.volume * 100))},
        {"Bots (next match)", difficultyName(s.difficulty)},
        {"Fullscreen", s.fullscreen ? "On" : "Off"},
        {"Show keys", s.help ? "On" : "Off"},
        {"Back", ""},
    };
    const MenuResult r = list.run(rows, centreX, top);
    const auto step = static_cast<float>(r.direction);
    switch (r.adjusted) {
    case 0: s.sensitivity += 0.05f * step; break;
    case 1: s.fov += step; break;
    case 2: s.volume += 0.05f * step; break;
    case 3: s.difficulty += r.direction; break;
    case 4: s.fullscreen = !s.fullscreen; break;
    case 5: s.help = !s.help; break;
    default: break;
    }
    if (r.adjusted >= 0) {
        s = clamped(s);
        applyToDevice(s);
    }
    return r.back || r.pressed == 6;
}

bool loadoutPage(MenuList& list, Settings& s, int centreX, int top) {
    const auto name = [](int gun) { return sim::weapons()[static_cast<std::size_t>(gun)].name; };
    const MenuResult r = list.run({{"Main  [1]", name(s.mainWeapon)}, {"Secondary  [2]", name(s.secondaryWeapon)}, {"Back", ""}},
                                  centreX, top);
    DrawText("Melee [3] is always the banana. Changes apply from the next round.", centreX - 330, top + 150, 20,
             Color{226, 232, 240, 255});
    if (r.adjusted == 0 || r.adjusted == 1) {
        int& changed = r.adjusted == 0 ? s.mainWeapon : s.secondaryWeapon;
        int& other = r.adjusted == 0 ? s.secondaryWeapon : s.mainWeapon;
        const int before = changed;
        changed = (changed + r.direction + 3) % 3;
        if (changed == other) other = before;  // picking the gun in the other slot swaps them
    }
    return r.back || r.pressed == 2;
}

void applyToDevice(const Settings& s) {
    if (IsAudioDeviceReady()) SetMasterVolume(s.volume);
    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) != s.fullscreen) ToggleBorderlessWindowed();
}
