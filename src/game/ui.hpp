#pragma once
// Everything on screen that isn't the 3D world is drawn through here.
//
// The interface is laid out as if the window were 720 units tall, whatever its real size, and
// scaled up or down to fit. So a panel 100 units tall takes the same share of the screen at
// 1080p and 4K, and there is one set of numbers to change.
#include <raylib.h>

#include <string>

namespace ui {

// The palette, and the look: flat, square-cornered panels on a deep slate, cream text, thin
// rules, and banana yellow for what is yours or selected. Headings are capitals with wide
// letter spacing. Use these instead of new colours, so the interface stays one thing.
inline constexpr Color kInk{236, 232, 225, 255};      // main text: a warm cream
inline constexpr Color kDim{150, 161, 173, 255};      // labels and hints
inline constexpr Color kGold{255, 214, 90, 255};      // yours, selected, important
inline constexpr Color kGood{126, 224, 166, 255};     // healing, carried
inline constexpr Color kWarn{255, 178, 84, 255};
inline constexpr Color kBad{255, 98, 86, 255};
inline constexpr Color kPanel{13, 19, 27, 178};       // behind text on the game
inline constexpr Color kPanelSolid{13, 19, 27, 238};  // menus
inline constexpr Color kRaised{30, 40, 52, 240};      // a tile or row under the pointer
inline constexpr Color kLine{236, 232, 225, 46};      // thin rules and frames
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
// Breaks `s` into lines no wider than `w` and draws them. Returns where the next line would go.
float paragraph(const std::string& s, float x, float y, float w, float size, Color c = kInk);
// A heading: capitals, spaced out. `s` is turned to capitals here.
void caps(const std::string& s, float x, float y, float size, Color c = kInk, Align align = Align::Left);
float capsWidth(const std::string& s, float size);

void panel(float x, float y, float w, float h, Color c = kPanel);
// A panel with its top right corner cut off at 45 degrees, for the things that matter most.
void cutPanel(float x, float y, float w, float h, Color c = kPanelSolid, float cut = 14);
void frame(float x, float y, float w, float h, Color c = kLine, float thickness = 1);
void rule(float x, float y, float w, Color c = kLine);  // a thin line across
void bar(float x, float y, float w, float h, float fraction, Color c);
Color fade(Color c, float amount);  // amount 0 (gone) to 1 (as it is)

}  // namespace ui
