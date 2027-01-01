#include "menu.hpp"

#include <algorithm>
#include <cmath>

#include "../sim/match.hpp"
#include "ui.hpp"

namespace {

// Menus sit in a column on the left, over the game, the way a title screen does.
constexpr float kLeft = 96, kTitleY = 56, kPagesTop = 170;
constexpr float kRow = 42, kRowGap = 5, kRowWidth = 480;

// The look every row in every menu shares: a flat strip with a yellow edge when selected, a
// thin rule under it otherwise.
void drawRow(const Rectangle& box, bool selected, Color edge = ui::kGold) {
    if (selected) {
        ui::panel(box.x, box.y, box.width, box.height, ui::kRaised);
        DrawRectangleRec({box.x, box.y, 4, box.height}, edge);
    } else {
        ui::panel(box.x, box.y, box.width, box.height, ui::fade(ui::kPanelSolid, 0.55f));
        ui::rule(box.x, box.y + box.height - 1, box.width);
    }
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

void menuTitle(const std::string& title) {
    ui::caps(title, kLeft, kTitleY, 64, ui::kInk);
    DrawRectangleRec({kLeft, kTitleY + 80, 56, 4}, ui::kGold);
}

float menuLeft() { return kLeft; }

MenuResult MenuList::run(const std::vector<MenuRow>& rows, float top) {
    const int count = static_cast<int>(rows.size());
    const float left = kLeft;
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
        const Color ink = on ? ui::kGold : ui::kInk;
        drawRow(b, on);
        if (row.value.empty()) {
            ui::caps(row.label, b.x + 22, b.y + 10, 24, ink);
            continue;
        }
        ui::text(row.label, b.x + 22, b.y + 8, 24, ink);
        ui::text(row.value, b.x + b.width * 0.75f, b.y + 8, 24, ui::kInk, ui::Align::Centre);
        ui::text("<", b.x + b.width / 2 + 12, b.y + 8, 24, on ? ui::kGold : ui::kDim);
        ui::text(">", b.x + b.width - 18, b.y + 8, 24, on ? ui::kGold : ui::kDim, ui::Align::Right);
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
    const float left = kLeft;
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
        const Color ink = asking ? ui::kGood : on ? ui::kGold : ui::kInk;
        drawRow(b, on, asking ? ui::kGood : ui::kGold);
        if (i >= kActions) {
            ui::caps(i == kReset ? "Reset to defaults" : "Back", b.x + 22, b.y + 10, 24, ink);
            continue;
        }
        const auto a = static_cast<Action>(i);
        ui::text(actionName(a), b.x + 22, b.y + 8, 24, ink);
        ui::text(asking ? "press a key" : keyName(s.key(a)), b.x + b.width - 16, b.y + 8, 24, asking ? ui::kGood : ui::kInk,
                 ui::Align::Right);
    }
}

ModePicker::Result ModePicker::run(float top) {
    struct Card {
        sim::GameMode mode;
        const char* name[2];
        std::string lines[3];
        std::string goal;
    };
    const sim::MatchConfig arena = sim::configFor(sim::GameMode::Arena), tdm = sim::configFor(sim::GameMode::Deathmatch),
                           snd = sim::configFor(sim::GameMode::SearchAndDestroy);
    const Card cards[] = {
        {sim::GameMode::Arena,
         {"Arena", ""},
         {"One life a round. Knock out the other team to take it.",
          "Carry a knocked-out teammate home to bring them back.", "Out of time, the team with more health wins."},
         TextFormat("First to %d rounds", arena.roundsToWin)},
        {sim::GameMode::Deathmatch,
         {"Team", "deathmatch"},
         {TextFormat("Knocked out, you are back at your spawn in %.0f seconds.", static_cast<double>(tdm.deathmatch.respawnSeconds)),
          "Change weapons any time you are in your spawn.", "The Longshot comes back to the roof after it is lost."},
         TextFormat("First to %d knockouts", tdm.deathmatch.knockoutsToWin)},
        {sim::GameMode::SearchAndDestroy,
         {"Search and", "destroy"},
         {"Attack: carry the charge to site A or B and plant it.", "Defend: stop the plant, or defuse the charge.",
          TextFormat("Sides swap after %d rounds.", snd.demolition.swapAfter)},
         TextFormat("First to %d rounds", snd.roundsToWin)},
    };
    constexpr int kCards = 3;
    constexpr float kW = 300, kH = 340, kGap = 18;
    std::vector<Rectangle> boxes;
    for (int i = 0; i < kCards; ++i) boxes.push_back({kLeft + static_cast<float>(i) * (kW + kGap), top, kW, kH});

    if (IsKeyPressed(KEY_RIGHT)) selected_ = (selected_ + 1) % kCards;
    if (IsKeyPressed(KEY_LEFT)) selected_ = (selected_ + kCards - 1) % kCards;
    const int hovered = rowUnderMouse(boxes);
    if (hovered >= 0 && mouseActive()) selected_ = hovered;
    Result r;
    r.back = IsKeyPressed(KEY_ESCAPE);
    if (IsKeyPressed(KEY_ENTER) || (hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)))
        r.chosen = static_cast<int>(cards[selected_].mode);

    for (int i = 0; i < kCards; ++i) {
        const Card& c = cards[i];
        const Rectangle& b = boxes[static_cast<std::size_t>(i)];
        const bool on = i == selected_;
        ui::cutPanel(b.x, b.y, b.width, b.height, on ? ui::kRaised : ui::kPanelSolid, 22);
        DrawRectangleRec({b.x, b.y, b.width - 22, 4}, on ? ui::kGold : ui::kLine);
        ui::caps(TextFormat("0%d", i + 1), b.x + 22, b.y + 22, 18, on ? ui::kGold : ui::kDim);
        ui::caps(c.name[0], b.x + 22, b.y + 52, 32, on ? ui::kGold : ui::kInk);
        if (*c.name[1]) ui::caps(c.name[1], b.x + 22, b.y + 88, 32, on ? ui::kGold : ui::kInk);
        float y = b.y + 142;
        ui::rule(b.x + 22, y - 10, b.width - 44);
        for (const std::string& line : c.lines) y = ui::paragraph(line, b.x + 22, y, b.width - 44, 18, ui::kDim) + 8;
        ui::rule(b.x + 22, b.y + b.height - 56, b.width - 44);
        ui::caps(c.goal, b.x + 22, b.y + b.height - 42, 18, ui::kInk);
    }
    return r;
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
