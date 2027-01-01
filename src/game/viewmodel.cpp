#include "viewmodel.hpp"

#include <algorithm>
#include <cmath>

namespace viewmodel {
namespace {

float unit(float x) { return std::clamp(x, 0.0f, 1.0f); }
// Fast at first, settling gently: how a hand arrives.
float easeOut(float x) { return 1 - std::pow(1 - unit(x), 3.0f); }
// Like easeOut, but goes a little past the end and comes back. Gives a gun weight.
float easeOutBack(float x) {
    const float u = unit(x) - 1, k = 1.4f;
    return 1 + (k + 1) * u * u * u + k * u * u;
}
// 0, up to 1 in the middle, back to 0.
float bump(float x) { return x <= 0 || x >= 1 ? 0.0f : std::sin(sim::kPi * x); }

}  // namespace

const Sight& sightOf(int weapon) {
    static const Sight sights[] = {
        {1.4f, 0.093f, 0.20f, false},   // Carbine: red dot
        {1.25f, 0.086f, 0.22f, false},  // SMG: notch and post
        {1.15f, 0.078f, 0.24f, false},  // Scattergun: wide notch and bead
        {3.0f, 0.1f, 0.22f, true},      // Longshot: 3x scope, always
        {1.2f, 0.07f, 0.36f, false},    // Peashooter: notch and post
        {1.1f, 0.062f, 0.32f, false},   // Sawn-Off: a bead between the barrels
        {1.3f, 0.098f, 0.36f, false},   // Hand Cannon: tall notch and post
        {1.0f, 0.0f, 0.4f, false},      // Banana: nothing to look down
    };
    return sights[std::clamp(weapon, 0, sim::kWeaponCount - 1)];
}

float zoomedFov(float baseFov, float zoom) {
    return 2 * std::atan(std::tan(sim::radians(baseFov) / 2) / zoom) * 180 / sim::kPi;
}

Hold scaled(const Hold& h, float a) {
    return {h.right * a, h.up * a, h.forward * a, h.yaw * a, h.pitch * a, h.roll * a, h.spin * a, h.pump * a};
}

Hold operator+(const Hold& a, const Hold& b) {
    return {a.right + b.right, a.up + b.up,     a.forward + b.forward, a.yaw + b.yaw,
            a.pitch + b.pitch, a.roll + b.roll, a.spin + b.spin,       a.pump + b.pump};
}

Hold stowHold(float t) {
    const float x = unit(t / kStowSeconds);
    return {0.05f * x, -0.30f * x * x, -0.05f * x, 0, -35 * x, 15 * x, 0, 0};
}

float equipSeconds(int weapon) {
    static const float seconds[] = {0.55f, 0.42f, 0.66f, 0.70f, 0.36f, 0.52f, 0.56f, 0.85f};
    return seconds[std::clamp(weapon, 0, sim::kWeaponCount - 1)];
}

Hold equipHold(int weapon, float t) {
    if (t >= equipSeconds(weapon)) return {};
    t = std::max(0.0f, t);
    switch (weapon) {
    case sim::kCarbine: {
        // Carbine: up from the hip muzzle first, then a tap on the side to seat the bolt.
        const float away = 1 - easeOutBack(t / 0.34f), tap = bump((t - 0.34f) / 0.2f);
        return {0.06f * away - 0.006f * tap, -0.32f * away, -0.04f * away, -18 * away, 42 * away, 25 * away - 9 * tap, 0, 0};
    }
    case sim::kSmg: {
        // SMG: small and light, flicked level from its side with one hand.
        const float away = 1 - easeOutBack(t / 0.38f);
        return {0.10f * away, -0.26f * away, 0, 22 * away, -20 * away, -95 * away, 0, 0};
    }
    case sim::kScattergun: {
        // Scattergun: heaved up, then racked.
        const float away = 1 - easeOut(t / 0.34f), rack = bump((t - 0.34f) / 0.3f);
        return {0.02f * away, -0.36f * away - 0.012f * rack, -0.03f * rack, 0, -50 * away + 5 * rack, 12 * away, 0, rack};
    }
    case sim::kLongshot: {
        // Longshot: long and heavy, swung across from the left shoulder.
        const float away = 1 - easeOut(t / 0.62f), settle = bump((t - 0.42f) / 0.28f);
        return {-0.22f * away, -0.28f * away - 0.012f * settle, -0.10f * away, 70 * away, 30 * away, -35 * away, 0, 0};
    }
    case sim::kPeashooter: {
        // Peashooter: the quickest draw in the game, straight up from the belt.
        const float away = 1 - easeOutBack(t / 0.34f);
        return {0.02f * away, -0.24f * away, -0.04f * away, 0, -55 * away, 10 * away, 0, 0};
    }
    case sim::kSawnOff: {
        // Sawn-Off: comes up open, barrels hanging, and is flicked shut.
        const float away = 1 - easeOut(t / 0.3f), shut = bump((t - 0.26f) / 0.24f);
        return {0.04f * away, -0.28f * away + 0.015f * shut, 0, -12 * away, -40 * away + 14 * shut, 30 * away - 8 * shut, 0, 0};
    }
    case sim::kHandCannon: {
        // Hand Cannon: heavy for its size, so it swings past level and is brought back down.
        const float away = 1 - easeOut(t / 0.3f), over = bump((t - 0.2f) / 0.34f);
        return {0.03f * away, -0.28f * away, -0.02f * over, 8 * away, -48 * away + 12 * over, -18 * away, 0, 0};
    }
    default: {
        // Banana: hooked out on one finger, two full turns round its ring, caught, and a
        // flick of the wrist as the hand closes.
        const float away = 1 - easeOut(t / 0.3f), turn = 1 - easeOut(t / 0.7f), caught = bump((t - 0.62f) / 0.23f);
        return {0.05f * away - 0.05f * bump(t / 0.7f), -0.30f * away + 0.05f * bump(t / 0.7f), 0.03f * caught,
                0, 0, 35 * turn - 14 * caught, 720 * turn, 0};
    }
    }
}

Hold swingHold(float t, bool fromLeft) {
    if (t < 0 || t >= 0.42f) return {};
    const float side = fromLeft ? -1.0f : 1.0f;
    // Pull back, cut across by the moment it hits, then drift home.
    const float back = bump(t / 0.1f), cut = t < 0.06f ? 0 : easeOut((t - 0.06f) / 0.1f);
    const float home = 1 - easeOut((t - 0.16f) / 0.26f);
    const float across = cut * home;
    return {side * (0.05f * back - 0.24f * across), 0.04f * back - 0.02f * across, -0.04f * back + 0.14f * across,
            side * (10 * back - 45 * across), 12 * back - 20 * across, side * (15 * back - 60 * across), 0, 0};
}

float pumpAfterShot(float sinceShot) { return bump((sinceShot - 0.36f) / 0.26f); }

}  // namespace viewmodel
