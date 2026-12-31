#pragma once
// Everything on screen that isn't the 3D world is drawn through here.
//
// The interface is laid out as if the window were 720 units tall, whatever its real size, and
// scaled up or down to fit. So a panel 100 units tall takes the same share of the screen at
// 1080p and 4K, and there is one set of numbers to change.
#include <raylib.h>

#include <string>

namespace ui {

// The palette. Use these instead of new colours, so the interface stays one thing.
inline constexpr Color kInk{240, 243, 247, 255};      // main text
inline constexpr Color kDim{178, 186, 197, 255};      // labels and hints
inline constexpr Color kGold{255, 214, 90, 255};      // yours, selected, important
inline constexpr Color kGood{126, 224, 166, 255};     // healing, owned, credits
inline constexpr Color kWarn{255, 178, 84, 255};
inline constexpr Color kBad{255, 98, 86, 255};
inline constexpr Color kPanel{12, 16, 23, 168};       // behind text on the game
inline constexpr Color kPanelSolid{15, 20, 28, 236};  // menus
inline constexpr Color kDark{24, 20, 8, 255};         // text on gold

void load();
void unload();

// Call begin() before drawing any interface and end() after. Not nested.
void begin();
void end();
float width();                          // units; depends on the window's shape
inline constexpr float height() { return 720; }
Vector2 mouse();                        // in units
Vector2 fromScreen(Vector2 pixels);     // for things pinned to the 3D world

enum class Align { Left, Centre, Right };
void text(const std::string& s, float x, float y, float size, Color c = kInk, Align align = Align::Left);
// Text on its own small panel, for things that sit on top of the world.
void label(const std::string& s, float x, float y, float size, Color c = kInk, Align align = Align::Centre);
float textWidth(const std::string& s, float size);

void panel(float x, float y, float w, float h, Color c = kPanel);
void bar(float x, float y, float w, float h, float fraction, Color c);
Color fade(Color c, float amount);  // amount 0 (gone) to 1 (as it is)

}  // namespace ui
