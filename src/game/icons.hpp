#pragma once
// The pictures the interface uses in place of words: one for each weapon, taken from its own
// model, and the skull that marks a headshot. Made once at the start, big, and shrunk smoothly.
#include <array>

#include "gfx.hpp"
#include "../sim/weapon.hpp"

class Icons {
public:
    void load(gfx::Kit& kit);
    void unload();

    // How big a weapon's picture is when it fills as much of `width` by `height` as it can.
    Vector2 weaponSize(int weapon, float width, float height) const { return fit(weapons_[static_cast<std::size_t>(weapon)], width, height); }
    // Draws it that size in the middle of `box`. White and grey, so `tint` colours it.
    void weapon(int weapon, Rectangle box, Color tint) const { draw(weapons_[static_cast<std::size_t>(weapon)], box, tint); }
    // A skull with a bullet through it.
    Vector2 headshotSize(float width, float height) const { return fit(headshot_, width, height); }
    void headshot(Rectangle box, Color tint) const { draw(headshot_, box, tint); }

private:
    struct Icon {
        RenderTexture2D picture{};
        Rectangle used{};  // the part of it that isn't empty
    };
    static void finish(Icon& icon, bool brighten);
    static Vector2 fit(const Icon& icon, float width, float height);
    static void draw(const Icon& icon, Rectangle box, Color tint);

    std::array<Icon, sim::kWeaponCount> weapons_{};
    Icon headshot_;
};
