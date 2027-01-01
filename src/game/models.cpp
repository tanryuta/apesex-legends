#include "models.hpp"

#include <cmath>

namespace models {
namespace {

using sim::Vec3;

Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

const Color kBlack{24, 25, 28, 255};
const Color kGunmetal{46, 50, 58, 255};
const Color kSteel{84, 90, 100, 255};
const Color kRubber{30, 30, 32, 255};
const Color kJungle{70, 100, 62, 255};
const Color kTan{182, 158, 112, 255};
const Color kBanana{246, 206, 62, 255};
const Color kBananaTip{92, 66, 32, 255};
const Color kGlass{150, 214, 238, 255};
const Color kFlash{255, 222, 120, 255};
const Color kEyeWhite{246, 244, 236, 255};
const Color kDark{40, 26, 22, 255};

const gfx::Finish kMetal{0, 0.55f, 0, 0.25f};
const gfx::Finish kMatte{0, 0.12f, 0, 0.25f};
const gfx::Finish kFur{0, 0.04f, 0, 0.6f};
const gfx::Finish kSkin{0, 0.2f, 0, 0.45f};
const gfx::Finish kCloth{0, 0.08f, 0, 0.45f};
const gfx::Finish kLens{0, 1.4f, 0.1f, 0.6f};
const gfx::Finish kGlowing{0, 0, 1.0f, 0};

Color maybe(Color c, bool white) { return white ? RAYWHITE : c; }

// Positions in the gun's own frame: along the barrel, up, and to the right.
struct GunFrame {
    Vec3 origin, f, u, r;
    Vec3 at(float along, float up, float side = 0) const { return origin + f * along + u * up + r * side; }
};

// A block in the gun's frame, sized by half lengths along, up and across. `tilt` tips its
// top forward, in degrees.
void part(gfx::Kit& k, const GunFrame& g, float along, float up, float halfAlong, float halfUp, float halfSide,
          Color c, gfx::Finish fin, bool white, float tilt = 0) {
    const float a = sim::radians(tilt);
    const Vec3 fw = g.f * std::cos(a) - g.u * std::sin(a);
    const Vec3 upAxis = g.u * std::cos(a) + g.f * std::sin(a);
    k.block(g.at(along, up), g.r, upAxis, fw, {halfSide, halfUp, halfAlong}, maybe(c, white), fin);
}

void barrel(gfx::Kit& k, const GunFrame& g, float from, float to, float up, float radius, Color c, bool white) {
    k.rod(g.at(from, up), g.at(to, up), radius, maybe(c, white), kMetal);
}

// An open rear sight: two short posts from `base` up to the sight line, `gap` apart, with
// nothing round them, so the view through the sight stays clear.
void rearNotch(gfx::Kit& k, const GunFrame& g, int gun, float along, float base, float gap, bool white) {
    const float s = viewmodel::sightOf(gun).height, half = (s - base) / 2;
    for (const float side : {-1.0f, 1.0f})
        k.block(g.at(along, base + half, side * (gap / 2 + 0.0035f)), g.r, g.u, g.f, {0.0035f, half, 0.004f}, maybe(kBlack, white),
                kMetal);
}

// Pistol sights: two rear posts with a gap, and a bright-tipped front post level with them,
// both ending on the gun's sight line. `base` is the top of the slide they stand on.
void notchAndPost(gfx::Kit& k, const GunFrame& g, int gun, float rear, float front, float base, bool white) {
    const float s = viewmodel::sightOf(gun).height, half = (s - base) / 2, middle = base + half;
    for (const float side : {-1.0f, 1.0f})
        k.block(g.at(rear, middle, side * 0.0075f), g.r, g.u, g.f, {0.0035f, half, 0.004f}, maybe(kBlack, white), kMetal);
    k.block(g.at(front, middle), g.r, g.u, g.f, {0.0022f, half, 0.004f}, maybe(kBlack, white), kMetal);
    k.ellipsoid(g.at(front - 0.004f, s - 0.002f), g.r, g.u, g.f, {0.0021f, 0.0021f, 0.0015f}, maybe(kBanana, white), kGlowing);
}

Hands carbine(gfx::Kit& k, const GunFrame& g, bool white) {
    // Receiver, top rail and the jungle-green handguard.
    part(k, g, 0.05f, 0.0f, 0.17f, 0.045f, 0.028f, kGunmetal, kMetal, white);
    part(k, g, 0.08f, 0.052f, 0.2f, 0.008f, 0.017f, kBlack, kMetal, white);
    part(k, g, 0.34f, 0.0f, 0.13f, 0.038f, 0.033f, kJungle, kMatte, white);
    for (int i = 0; i < 4; ++i)  // vent slots
        part(k, g, 0.26f + 0.05f * static_cast<float>(i), 0.012f, 0.012f, 0.012f, 0.035f, kBlack, kMatte, white);
    barrel(k, g, 0.46f, 0.68f, 0.0f, 0.012f, kBlack, white);
    part(k, g, 0.68f, 0.0f, 0.025f, 0.016f, 0.016f, kSteel, kMetal, white);  // muzzle brake
    // Red dot: a wide, thin window on a short mount, its middle on the sight line.
    const float s = viewmodel::sightOf(sim::kCarbine).height;
    part(k, g, 0.06f, 0.064f, 0.03f, 0.005f, 0.016f, kBlack, kMetal, white);
    for (const float side : {-1.0f, 1.0f}) {
        k.block(g.at(0.06f, s, side * 0.0285f), g.r, g.u, g.f, {0.0025f, 0.021f, 0.012f}, maybe(kGunmetal, white), kMetal);
        // Cut corners, so it reads as a lens hood and not a picture frame.
        for (const float v : {-1.0f, 1.0f})
            k.rod(g.at(0.06f, s + v * 0.019f, side * 0.0285f), g.at(0.06f, s + v * 0.0255f, side * 0.021f), 0.0028f,
                  maybe(kGunmetal, white), kMetal);
    }
    for (const float v : {-1.0f, 1.0f})
        k.block(g.at(0.06f, s + v * 0.026f), g.r, g.u, g.f, {0.022f, 0.0025f, 0.012f}, maybe(kGunmetal, white), kMetal);
    // Grip, trigger, stock and pad.
    part(k, g, -0.04f, -0.08f, 0.022f, 0.062f, 0.022f, kRubber, kMatte, white, -18);
    part(k, g, 0.02f, -0.055f, 0.004f, 0.016f, 0.004f, kBlack, kMetal, white);
    part(k, g, -0.25f, -0.01f, 0.11f, 0.038f, 0.025f, kGunmetal, kMatte, white);
    part(k, g, -0.365f, -0.02f, 0.012f, 0.056f, 0.03f, kRubber, kMatte, white);
    // The banana magazine: curved forward in segments, with a brown tip.
    Vec3 p = g.at(0.11f, -0.045f);
    float angle = 8;
    for (int i = 0; i < 4; ++i) {
        const float a = sim::radians(angle);
        const Vec3 down = g.u * -std::cos(a) + g.f * std::sin(a);
        const Vec3 fw = g.f * std::cos(a) + g.u * std::sin(a);
        const Vec3 centre = p + down * 0.03f;
        k.block(centre, g.r, down * -1.0f, fw, {0.022f, 0.031f, 0.027f}, maybe(i == 3 ? kBananaTip : kBanana, white),
                kMatte);
        p = p + down * 0.058f;
        angle += 11;
    }
    return {g.at(-0.04f, -0.07f), g.at(0.33f, -0.045f), g.at(0.71f, 0)};
}

Hands smg(gfx::Kit& k, const GunFrame& g, bool white) {
    part(k, g, 0.04f, 0.0f, 0.13f, 0.042f, 0.026f, kTan, kMatte, white);
    part(k, g, 0.04f, -0.04f, 0.1f, 0.008f, 0.024f, kGunmetal, kMatte, white);  // lower receiver
    part(k, g, 0.05f, 0.048f, 0.11f, 0.007f, 0.016f, kBlack, kMetal, white);
    barrel(k, g, 0.17f, 0.4f, 0.005f, 0.026f, kBlack, white);  // the suppressor
    k.ring(g.at(0.4f, 0.005f), g.f, 0.026f, 0.004f, maybe(kSteel, white), kMetal);
    // Iron sights, open and quick to read: a notch at the back and a post between two short
    // wings at the front, with a banana-yellow tip exactly on the sight line. No ring.
    const float s = viewmodel::sightOf(sim::kSmg).height;
    part(k, g, -0.05f, 0.058f, 0.01f, 0.006f, 0.011f, kBlack, kMetal, white);
    rearNotch(k, g, sim::kSmg, -0.05f, 0.064f, 0.008f, white);
    part(k, g, 0.15f, 0.056f, 0.012f, 0.006f, 0.014f, kBlack, kMetal, white);
    k.block(g.at(0.15f, (s + 0.056f) / 2 - 0.001f), g.r, g.u, g.f, {0.0016f, (s - 0.056f) / 2 - 0.001f, 0.003f},
            maybe(kBlack, white), kMetal);
    k.ellipsoid(g.at(0.148f, s - 0.0015f), g.r, g.u, g.f, {0.0019f, 0.0019f, 0.0019f}, maybe(kBanana, white), kGlowing);
    for (const float side : {-1.0f, 1.0f})
        k.rod(g.at(0.15f, 0.058f, side * 0.011f), g.at(0.15f, s + 0.004f, side * 0.0155f), 0.0022f, maybe(kBlack, white), kMetal);
    // Foregrip, magazine, pistol grip.
    part(k, g, 0.13f, -0.08f, 0.018f, 0.05f, 0.018f, kBlack, kMatte, white, 6);
    part(k, g, 0.04f, -0.1f, 0.022f, 0.07f, 0.018f, kGunmetal, kMatte, white, 8);
    part(k, g, -0.06f, -0.075f, 0.022f, 0.055f, 0.022f, kRubber, kMatte, white, -16);
    // A folding wire stock and a banana sticker on the side.
    for (const float side : {-0.022f, 0.022f})
        k.rod(g.at(-0.09f, 0.0f, side), g.at(-0.31f, -0.02f, side), 0.006f, maybe(kBlack, white), kMetal);
    part(k, g, -0.31f, -0.025f, 0.01f, 0.045f, 0.03f, kRubber, kMatte, white);
    k.ellipsoid(g.at(0.06f, 0.0f, 0.031f), g.f, g.u, g.r, {0.04f, 0.012f, 0.002f}, maybe(kBanana, white), kMatte);
    return {g.at(-0.06f, -0.06f), g.at(0.13f, -0.1f), g.at(0.42f, 0.005f)};
}

Hands scattergun(gfx::Kit& k, const GunFrame& g, bool white, float pump) {
    const float back = -0.075f * pump;  // how far the pump is pulled
    const Color wood{116, 74, 44, 255}, coconut{88, 58, 36, 255}, husk{140, 104, 66, 255};
    // Receiver, a wide barrel over the tube magazine, and a bell muzzle.
    part(k, g, 0.03f, 0.0f, 0.12f, 0.042f, 0.03f, kGunmetal, kMetal, white);
    part(k, g, 0.03f, 0.047f, 0.12f, 0.006f, 0.014f, kBlack, kMetal, white);
    barrel(k, g, 0.14f, 0.56f, 0.018f, 0.022f, kBlack, white);
    barrel(k, g, 0.14f, 0.46f, -0.028f, 0.015f, kSteel, white);
    k.ring(g.at(0.56f, 0.018f), g.f, 0.026f, 0.007f, maybe(kSteel, white), kMetal);
    part(k, g, 0.47f, -0.005f, 0.012f, 0.026f, 0.014f, kBlack, kMetal, white);  // barrel band
    // The pump: half a coconut shell, husky stripes round it.
    k.ellipsoid(g.at(0.31f + back, -0.032f), g.r, g.u, g.f, {0.038f, 0.034f, 0.075f}, maybe(coconut, white), kMatte);
    for (int i = 0; i < 3; ++i)
        k.ring(g.at(0.26f + back + 0.05f * static_cast<float>(i), -0.032f), g.f, 0.036f, 0.004f, maybe(husk, white), kMatte);
    // A wide open notch at the back and a bead on a tall post at the muzzle: nothing round
    // the view, fast, and precise enough for the ranges it is made for.
    const float s = viewmodel::sightOf(sim::kScattergun).height;
    part(k, g, 0.0f, 0.054f, 0.009f, 0.006f, 0.012f, kBlack, kMetal, white);
    rearNotch(k, g, sim::kScattergun, 0.0f, 0.06f, 0.012f, white);
    part(k, g, 0.53f, 0.044f, 0.016f, 0.006f, 0.006f, kBlack, kMetal, white);
    k.block(g.at(0.53f, (s + 0.04f) / 2 - 0.002f), g.r, g.u, g.f, {0.0028f, (s - 0.04f) / 2 - 0.002f, 0.004f},
            maybe(kSteel, white), kMetal);
    k.ellipsoid(g.at(0.528f, s), g.r, g.u, g.f, {0.0042f, 0.0042f, 0.0042f}, maybe(kBanana, white), kGlowing);
    // Shells on the side saddle, then grip, trigger and a wooden stock.
    for (int i = 0; i < 4; ++i)
        k.rod(g.at(-0.02f + 0.03f * static_cast<float>(i), -0.02f, 0.034f),
              g.at(-0.02f + 0.03f * static_cast<float>(i), 0.025f, 0.034f), 0.009f,
              maybe(Color{196, 50, 44, 255}, white), kMatte);
    part(k, g, -0.07f, -0.075f, 0.024f, 0.058f, 0.024f, wood, kMatte, white, -20);
    part(k, g, 0.0f, -0.052f, 0.004f, 0.015f, 0.004f, kBlack, kMetal, white);
    part(k, g, -0.24f, -0.03f, 0.13f, 0.042f, 0.026f, wood, kMatte, white, 5);
    part(k, g, -0.375f, -0.045f, 0.012f, 0.06f, 0.03f, kRubber, kMatte, white);
    return {g.at(-0.07f, -0.06f), g.at(0.31f + back, -0.05f), g.at(0.59f, 0.018f)};
}

Hands longshot(gfx::Kit& k, const GunFrame& g, bool white) {
    const Color gold{226, 178, 64, 255};
    // A long fluted barrel, a big scope with gold rings, a skeleton stock, a bipod folded up.
    part(k, g, 0.05f, 0.0f, 0.16f, 0.044f, 0.03f, kGunmetal, kMetal, white);
    part(k, g, 0.3f, 0.0f, 0.11f, 0.034f, 0.03f, kBlack, kMatte, white);
    barrel(k, g, 0.4f, 0.98f, 0.005f, 0.014f, kBlack, white);
    for (int i = 0; i < 3; ++i)
        k.ring(g.at(0.5f + 0.12f * static_cast<float>(i), 0.005f), g.f, 0.016f, 0.004f, maybe(kSteel, white), kMetal);
    part(k, g, 0.99f, 0.005f, 0.035f, 0.022f, 0.022f, kSteel, kMetal, white);  // muzzle brake
    // The scope. Once it is at your eye the HUD draws the view through it.
    barrel(k, g, -0.06f, 0.22f, 0.1f, 0.028f, kBlack, white);
    k.ellipsoid(g.at(0.221f, 0.1f), g.r, g.u, g.f, {0.025f, 0.025f, 0.003f}, maybe(kGlass, white), kLens);
    k.ring(g.at(-0.06f, 0.1f), g.f, 0.03f, 0.006f, maybe(gold, white), kMetal);
    k.ring(g.at(0.22f, 0.1f), g.f, 0.03f, 0.007f, maybe(gold, white), kMetal);
    for (const float a : {0.02f, 0.14f}) part(k, g, a, 0.07f, 0.012f, 0.02f, 0.012f, kBlack, kMetal, white);
    // Grip, trigger, the skeleton stock and its pad.
    part(k, g, -0.05f, -0.08f, 0.022f, 0.062f, 0.022f, kRubber, kMatte, white, -18);
    part(k, g, 0.02f, -0.055f, 0.004f, 0.016f, 0.004f, kBlack, kMetal, white);
    k.rod(g.at(-0.1f, 0.02f), g.at(-0.4f, 0.0f), 0.012f, maybe(kGunmetal, white), kMetal);
    k.rod(g.at(-0.1f, -0.04f), g.at(-0.4f, -0.07f), 0.012f, maybe(kGunmetal, white), kMetal);
    part(k, g, -0.41f, -0.035f, 0.014f, 0.065f, 0.03f, kRubber, kMatte, white);
    // Magazine, and the folded bipod under the barrel.
    part(k, g, 0.12f, -0.07f, 0.03f, 0.04f, 0.02f, maybe(gold, white), kMatte, white, 4);
    for (const float side : {-0.012f, 0.012f})
        k.rod(g.at(0.42f, -0.02f, side), g.at(0.68f, -0.03f, side), 0.006f, maybe(kBlack, white), kMetal);
    return {g.at(-0.05f, -0.07f), g.at(0.34f, -0.04f), g.at(1.02f, 0.005f)};
}

// ---- Secondaries. Each is held in the right hand only; the left hand cups
// the grip from below, so `support` sits just under `trigger`.

Hands peashooter(gfx::Kit& k, const GunFrame& g, bool white) {
    const Color green{98, 150, 70, 255}, pea{150, 206, 92, 255};
    // A slim slide over a pea-green frame, a short barrel with a round muzzle like a pea pod.
    part(k, g, 0.07f, 0.03f, 0.1f, 0.022f, 0.016f, kGunmetal, kMetal, white);
    part(k, g, 0.06f, -0.002f, 0.085f, 0.014f, 0.018f, green, kMatte, white);
    for (int i = 0; i < 4; ++i)  // grip serrations on the slide
        part(k, g, -0.01f + 0.012f * static_cast<float>(i), 0.03f, 0.003f, 0.019f, 0.017f, kBlack, kMatte, white);
    k.sphere({g.r * 0.014f, g.u * 0.014f, g.f * 0.014f, g.at(0.175f, 0.03f)}, maybe(pea, white), kMatte);
    notchAndPost(k, g, sim::kPeashooter, -0.02f, 0.165f, 0.05f, white);
    part(k, g, 0.0f, -0.06f, 0.022f, 0.055f, 0.016f, green, kMatte, white, -14);              // grip
    k.ring(g.at(0.05f, -0.03f), g.r, 0.016f, 0.003f, maybe(kBlack, white), kMetal);          // trigger guard
    return {g.at(0.0f, -0.05f), g.at(-0.005f, -0.085f), g.at(0.19f, 0.03f)};
}

Hands sawnOff(gfx::Kit& k, const GunFrame& g, bool white) {
    const Color wood{132, 86, 50, 255}, dark{78, 50, 30, 255};
    // Two short barrels side by side, a hinge block, and a stubby wooden grip cut to a hook.
    for (const float side : {-0.017f, 0.017f}) {
        k.rod(g.at(0.08f, 0.02f, side), g.at(0.36f, 0.02f, side), 0.016f, maybe(kSteel, white), kMetal);
        k.ring(g.at(0.36f, 0.02f, side), g.f, 0.016f, 0.004f, maybe(kBlack, white), kMetal);
    }
    part(k, g, 0.05f, 0.012f, 0.04f, 0.032f, 0.036f, kGunmetal, kMetal, white);  // hinge block
    part(k, g, 0.2f, -0.012f, 0.09f, 0.014f, 0.03f, wood, kMatte, white);       // fore-end
    // A bead at the muzzle, seen along the groove between the barrels.
    const float s = viewmodel::sightOf(sim::kSawnOff).height;
    k.rod(g.at(0.345f, 0.03f), g.at(0.345f, s), 0.0022f, maybe(kBlack, white), kMetal);
    k.ellipsoid(g.at(0.343f, s), g.r, g.u, g.f, {0.0042f, 0.0042f, 0.0042f}, maybe(kBanana, white), kGlowing);
    part(k, g, 0.0f, 0.04f, 0.012f, 0.006f, 0.008f, kBlack, kMetal, white);  // top lever
    part(k, g, -0.035f, -0.05f, 0.03f, 0.05f, 0.022f, wood, kMatte, white, -28);
    part(k, g, -0.058f, -0.086f, 0.022f, 0.018f, 0.021f, dark, kMatte, white, -28);  // the hooked end
    k.ring(g.at(0.03f, -0.025f), g.r, 0.018f, 0.003f, maybe(kBlack, white), kMetal);
    return {g.at(-0.03f, -0.045f), g.at(0.2f, -0.03f), g.at(0.38f, 0.02f)};
}

Hands handCannon(gfx::Kit& k, const GunFrame& g, bool white) {
    const Color brass{196, 160, 82, 255};
    // A heavy square slide, a long barrel with a vented rib, a brass cylinder-shaped
    // chamber band, and a big rubber grip.
    part(k, g, 0.09f, 0.032f, 0.14f, 0.03f, 0.022f, kSteel, kMetal, white);
    part(k, g, 0.13f, 0.068f, 0.11f, 0.006f, 0.008f, kBlack, kMetal, white);  // vented rib
    for (int i = 0; i < 4; ++i)
        part(k, g, 0.06f + 0.05f * static_cast<float>(i), 0.068f, 0.008f, 0.007f, 0.009f, kGunmetal, kMetal, white);
    barrel(k, g, 0.2f, 0.26f, 0.032f, 0.02f, kBlack, white);
    k.ring(g.at(0.02f, 0.03f), g.f, 0.03f, 0.008f, maybe(brass, white), kMetal);
    part(k, g, 0.07f, -0.006f, 0.1f, 0.012f, 0.02f, kGunmetal, kMatte, white);  // frame
    notchAndPost(k, g, sim::kHandCannon, -0.03f, 0.24f, 0.066f, white);
    part(k, g, -0.01f, -0.065f, 0.026f, 0.065f, 0.02f, kRubber, kMatte, white, -16);
    part(k, g, -0.045f, 0.03f, 0.012f, 0.014f, 0.01f, kBlack, kMetal, white, 30);  // hammer
    k.ring(g.at(0.05f, -0.035f), g.r, 0.02f, 0.004f, maybe(kBlack, white), kMetal);
    return {g.at(-0.01f, -0.055f), g.at(-0.015f, -0.095f), g.at(0.27f, 0.032f)};
}

// The banana, held like a claw knife: a finger through the ring in its stem, the fruit
// curving up and forwards from the fist. `g.origin` is the middle of the ring, so turning
// the frame about its right axis spins it on the finger.
Hands banana(gfx::Kit& k, const GunFrame& g, bool white) {
    k.ring(g.origin, g.r, 0.02f, 0.006f, maybe(kBananaTip, white), kMatte);
    Vec3 p = g.at(0.012f, 0.018f);
    constexpr int kParts = 16;
    for (int i = 0; i < kParts; ++i) {
        const float x = static_cast<float>(i) / (kParts - 1);
        const float a = sim::radians(98 - 105 * x);  // from nearly straight up round to forwards
        const Vec3 along = g.f * std::cos(a) + g.u * std::sin(a);
        const Vec3 next = p + along * 0.0165f;
        const float thick = 0.009f + 0.013f * std::sin(sim::kPi * std::min(1.0f, 0.12f + x * 0.85f));
        const Color c = i == 0 ? Color{176, 160, 60, 255} : i == kParts - 1 ? kBananaTip : kBanana;
        k.limb(p, next, thick, maybe(c, white), kMatte);
        p = next;
    }
    return {g.at(0.0f, -0.012f), g.at(-0.1f, -0.3f, -0.2f), p};
}

// The off-hand on a rope, in first person: it lets go of the gun (`from`) and reaches up to
// the rope, then closes round it, the fingers shifting their grip as you climb. The arm comes
// up from the bottom left of the view. Looking away from the rope, it is out of sight.
void drawRopeHand(gfx::Kit& k, const Look& look, Vec3 eye, Vec3 dir, Vec3 up, Vec3 right, Vec3 from,
                  const ViewModel& v) {
    const float t = v.ropeGrip * v.ropeGrip * (3 - 2 * v.ropeGrip);
    const Vec3 along = sim::normalize(v.ropeAlong);
    const Vec3 hold = v.ropeHand + along * (0.025f * std::sin(v.climbed * 6.0f));
    const Vec3 hand = sim::lerp(from, hold, t);
    if (sim::dot(hand - eye, dir) < 0.1f) return;
    const Vec3 shoulder = eye - up * 0.42f - right * 0.24f;
    const Vec3 elbow = sim::lerp(shoulder, hand, 0.55f) - right * 0.09f - up * 0.05f;
    k.capsule(shoulder, elbow, 0.04f, look.fur, kFur);
    k.capsule(elbow, hand, 0.034f, look.fur, kFur);
    k.ring(sim::lerp(elbow, hand, 0.8f), hand - elbow, 0.036f, 0.01f, look.team, kCloth);
    if (t < 0.9f) {
        k.ellipsoid(hand, right, up, dir, {0.03f, 0.028f, 0.034f}, look.skin, kSkin);
        return;
    }
    // A fist round the rope: the palm on your side of it, four fingers wrapped over in two
    // rows of knuckles, and the thumb across the front.
    Vec3 toEye = eye - hold;
    toEye = sim::normalize(toEye - along * sim::dot(toEye, along));
    const Vec3 across = cross(along, toEye);
    k.ellipsoid(hold + toEye * 0.035f, across, along, toEye, {0.034f, 0.042f, 0.022f}, look.skin, kSkin);
    for (const float row : {-0.016f, 0.016f})
        k.ring(hold + along * row, along, 0.046f, 0.013f, look.skin, kSkin);
    k.capsule(hold + toEye * 0.03f - across * 0.03f - along * 0.03f, hold + toEye * 0.05f + across * 0.02f - along * 0.028f,
              0.012f, look.skin, kSkin);
}

}  // namespace

Color teamColour(int team, int yours) { return team == yours ? Color{64, 200, 92, 255} : Color{226, 54, 46, 255}; }

Look lookFor(int slot, int team, int yours) {
    static const Color furs[] = {{124, 80, 48, 255}, {98, 100, 112, 255}, {180, 128, 60, 255}};
    static const Color frames[] = {{26, 26, 30, 255}, {196, 44, 54, 255}, {28, 142, 142, 255}};
    const auto i = static_cast<std::size_t>(slot) % 3;
    const Color t = teamColour(team, yours);
    const Color dark{static_cast<unsigned char>(t.r * 0.55f), static_cast<unsigned char>(t.g * 0.55f),
                     static_cast<unsigned char>(t.b * 0.55f), 255};
    return {furs[i], {234, 198, 160, 255}, frames[i], t, dark};
}

Hands drawGun(gfx::Kit& kit, int gun, Vec3 grip, Vec3 forward, Vec3 up, float flash, bool white, float pump) {
    const GunFrame g{grip, forward, up, cross(forward, up)};
    Hands h;
    switch (gun) {
    case sim::kCarbine: h = carbine(kit, g, white); break;
    case sim::kSmg: h = smg(kit, g, white); break;
    case sim::kScattergun: h = scattergun(kit, g, white, pump); break;
    case sim::kLongshot: h = longshot(kit, g, white); break;
    case sim::kPeashooter: h = peashooter(kit, g, white); break;
    case sim::kSawnOff: h = sawnOff(kit, g, white); break;
    case sim::kHandCannon: h = handCannon(kit, g, white); break;
    default: return banana(kit, g, white);  // no muzzle, no flash
    }
    if (flash > 0) {
        const float s = 0.05f + 0.06f * flash;
        kit.ellipsoid(h.muzzle + forward * s, g.r, g.u, g.f, {s * 0.7f, s * 0.7f, s * 1.4f}, kFlash, kGlowing);
    }
    return h;
}

void drawFallen(gfx::Kit& k, const Look& look, Vec3 middle, Vec3 along, Vec3 belly, float size) {
    const Vec3 side = cross(along, belly);
    // The arc: `t` from -1 at the stalk to 1 at the tip.
    const auto at = [&](float t) { return middle + along * (0.36f * size * t) + belly * (0.15f * size * (0.6f - t * t)); };
    const auto thick = [&](float t) { return size * (0.03f + 0.075f * std::sqrt(std::max(0.0f, 1 - t * t))); };
    constexpr int kParts = 12;
    for (int i = 0; i < kParts; ++i) {
        const float t0 = -1 + 2 * static_cast<float>(i) / kParts, t1 = -1 + 2 * static_cast<float>(i + 1) / kParts;
        k.limb(at(t0), at(t1), thick((t0 + t1) / 2), kBanana, kMatte);
    }
    k.limb(at(-1), at(-1) - along * (0.09f * size) - belly * (0.05f * size), 0.026f * size, kBananaTip, kMatte);
    k.limb(at(0.98f), at(1.04f), 0.03f * size, kBananaTip, kMatte);
    // A ribbon and a fruit label in the team's colour, on the outside of the curve. A label, not a
    // face: round shapes up here start to look like eyes.
    k.ring(at(-0.5f), sim::normalize(at(-0.45f) - at(-0.55f)), thick(-0.5f) * 1.04f, 0.018f * size, look.team, kCloth);
    const float top = thick(0.05f);
    const Vec3 label = at(0.05f) + belly * (top * 0.9f);
    k.block(label, side, along, belly, {0.055f * size, 0.1f * size, 0.02f * size}, RAYWHITE, kMatte);
    k.block(label, side, along, belly, {0.045f * size, 0.09f * size, 0.023f * size}, look.team, kMatte);
    k.block(label, side, along, belly, {0.045f * size, 0.022f * size, 0.025f * size}, RAYWHITE, kMatte);
}

void drawMonkey(gfx::Kit& k, const Look& lookIn, const Pose& pose, float muzzleFlash) {
    const bool w = pose.flash;
    const Look look = w ? Look{RAYWHITE, RAYWHITE, RAYWHITE, RAYWHITE, RAYWHITE} : lookIn;
    const float s = pose.height / 1.8f;  // crouching squashes the body, not the head
    const Vec3 F = sim::forwardFrom(pose.yaw, 0), R = sim::rightFrom(pose.yaw);
    Vec3 U{0, 1, 0};
    if (pose.sliding) U = sim::normalize(U - F * 0.4f);  // lean back into a slide
    const auto P = [&](float x, float y, float z) { return pose.feet + R * x + U * (y * s) + F * z; };

    // Legs: a run cycle from the distance travelled, tucked up in the air.
    for (const float side : {-1.0f, 1.0f}) {
        const float phase = pose.walkPhase + (side > 0 ? 0 : sim::kPi);
        float swing = std::sin(phase) * 0.2f * pose.walkAmount;
        float lift = std::max(0.0f, -std::cos(phase)) * 0.1f * pose.walkAmount;
        float knee = 0.02f;
        if (pose.airborne || pose.onRope) {
            swing = side * 0.06f;
            lift = 0.14f;
            knee = 0.16f;
        }
        if (pose.sliding) {
            swing = side > 0 ? 0.35f : 0.1f;
            lift = 0.05f;
        }
        const Vec3 hip = P(side * 0.12f, 0.8f, 0), kneeAt = P(side * 0.14f, 0.45f + lift, swing * 0.5f + knee);
        const Vec3 ankle = P(side * 0.14f, 0.13f + lift, swing - 0.02f);
        k.capsule(hip, kneeAt, 0.105f, look.fur, kFur);
        k.capsule(kneeAt, ankle, 0.088f, look.fur, kFur);
        k.ellipsoid(ankle + F * 0.075f - U * 0.07f, R, U, F, {0.085f, 0.055f, 0.15f}, look.skin, kSkin);
    }

    // Body: hips, chest, pale belly, and the team vest with its pouches.
    k.ellipsoid(P(0, 0.86f, 0), R, U, F, {0.2f, 0.16f, 0.17f}, look.fur, kFur);
    k.ellipsoid(P(0, 1.13f, 0), R, U, F, {0.25f, 0.27f, 0.2f}, look.fur, kFur);
    k.ellipsoid(P(0, 1.0f, 0.12f), R, U, F, {0.15f, 0.18f, 0.08f}, look.skin, kSkin);
    k.ellipsoid(P(0, 1.24f, 0), R, U, F, {0.265f, 0.17f, 0.215f}, look.team, kCloth);
    for (const float x : {-1.0f, 1.0f})  // shoulder straps
        k.block(P(x * 0.1f, 1.33f, 0.0f), R, U, F, {0.035f, 0.025f, 0.2f}, look.teamDark, kCloth);
    for (const float x : {-0.085f, 0.0f, 0.085f})  // pouches
        k.block(P(x, 1.14f, 0.2f), R, U, F, {0.034f, 0.038f * s, 0.025f}, look.teamDark, kCloth);
    k.ellipsoid(P(0, 1.41f, -0.01f), R, U, F, {0.11f, 0.06f, 0.1f}, look.fur, kFur);  // neck

    // Tail: a curl up behind, tapering.
    Vec3 prev = P(0, 0.84f, -0.17f);
    for (int i = 1; i <= 9; ++i) {
        const float t = static_cast<float>(i) / 9.0f;
        const float wag = std::sin(pose.walkPhase * 0.5f + t * 3) * 0.04f;
        const Vec3 next = P(0.1f * std::sin(t * 2.6f) + wag, 0.84f + 0.6f * t * t, -0.17f - 0.32f * std::sin(t * 2.3f));
        k.capsule(prev, next, 0.045f * (1 - 0.45f * t), look.fur, kFur);
        prev = next;
    }

    // Gun and arms.
    const Vec3 aim = sim::forwardFrom(pose.yaw, pose.pitch);
    const Vec3 aimUp = sim::forwardFrom(pose.yaw, pose.pitch + sim::kPi / 2);
    const Vec3 grip = P(0.16f, 1.2f + 0.08f * pose.lower * -1, 0.26f) - aim * (0.04f * pose.kick);
    const Vec3 gunForward = sim::normalize(aim - aimUp * (0.6f * pose.lower));
    const Vec3 gunUp = sim::normalize(aimUp + aim * (0.6f * pose.lower));
    const float turn = sim::radians(pose.hold.spin);  // the banana's flourish shows to everyone
    const Hands h = drawGun(k, pose.gun, grip, gunForward * std::cos(turn) + gunUp * std::sin(turn),
                            gunUp * std::cos(turn) - gunForward * std::sin(turn), muzzleFlash, w, pose.hold.pump);
    for (const float side : {1.0f, -1.0f}) {
        const Vec3 shoulder = P(side * 0.25f, 1.33f, 0);
        Vec3 hand = pose.gun == sim::kBanana ? (side > 0 ? grip : P(-0.24f, 0.98f, 0.2f))
                    : side > 0               ? h.trigger
                                             : h.support;
        const bool roped = side < 0 && pose.holdRope;
        if (roped) {
            // The off-hand up on the rope, as far as the arm goes.
            const Vec3 reach = pose.ropeHand - shoulder;
            hand = shoulder + reach * std::min(1.0f, 0.75f / std::max(0.01f, sim::length(reach)));
        }
        const Vec3 elbow = (shoulder + hand) * 0.5f - U * (roped ? 0.04f : 0.1f) + R * (side * (roped ? 0.16f : 0.09f));
        k.capsule(shoulder, elbow, 0.066f, look.fur, kFur);
        k.capsule(elbow, hand, 0.058f, look.fur, kFur);
        k.ellipsoid(hand, R, U, F, {0.05f, 0.045f, 0.055f}, look.skin, kSkin);
    }

    // Head: tilts with the aim. Big ears, heart-shaped face, muzzle and brow.
    const float headPitch = pose.pitch * 0.6f;
    const Vec3 HF = sim::forwardFrom(pose.yaw, headPitch), HU = sim::forwardFrom(pose.yaw, headPitch + sim::kPi / 2);
    const Vec3 centre = P(0, 1.36f, 0) + U * 0.22f;  // the head sits on the neck, not squashed
    const auto H = [&](float x, float y, float z) { return centre + R * x + HU * y + HF * z; };
    k.ellipsoid(centre, R, HU, HF, {0.2f, 0.19f, 0.185f}, look.fur, kFur);
    for (const float x : {-1.0f, 1.0f}) {
        k.ellipsoid(H(x * 0.205f, 0.02f, -0.01f), R, HU, HF, {0.035f, 0.078f, 0.072f}, look.fur, kFur);
        k.ellipsoid(H(x * 0.226f, 0.02f, 0.0f), R, HU, HF, {0.012f, 0.052f, 0.048f}, look.skin, kSkin);
        k.ellipsoid(H(x * 0.056f, 0.03f, 0.12f), R, HU, HF, {0.078f, 0.088f, 0.065f}, look.skin, kSkin);
    }
    k.ellipsoid(H(0, -0.068f, 0.13f), R, HU, HF, {0.12f, 0.085f, 0.088f}, look.skin, kSkin);  // muzzle
    k.ellipsoid(H(0, 0.112f, 0.13f), R, HU, HF, {0.15f, 0.036f, 0.055f}, look.fur, kFur);    // brow
    for (const float x : {-1.0f, 1.0f})
        k.ellipsoid(H(x * 0.02f, -0.04f, 0.214f), R, HU, HF, {0.011f, 0.008f, 0.006f}, kDark, kMatte);  // nostrils
    k.ellipsoid(H(0, -0.105f, 0.205f), R, HU, HF, {0.045f, 0.008f, 0.01f}, kDark, kMatte);            // mouth
    for (const float x : {-0.03f, 0.0f, 0.03f})
        k.ellipsoid(H(x, 0.19f, 0.02f), R, HU, HF, {0.035f, 0.04f, 0.035f}, look.fur, kFur);         // tuft

    // Headband in the team colour, with its knot at the back.
    k.ring(H(0, 0.075f, -0.005f), HU, 0.185f, 0.024f, look.team, kCloth);
    k.ellipsoid(H(0.03f, 0.07f, -0.205f), R, HU, HF, {0.03f, 0.02f, 0.02f}, look.team, kCloth);
    k.ellipsoid(H(0.05f, 0.03f, -0.21f), R, HU, HF, {0.015f, 0.04f, 0.012f}, look.team, kCloth);

    // Glasses: round rims, glass, eyes behind, a bridge and arms back to the ears.
    for (const float x : {-1.0f, 1.0f}) {
        k.ellipsoid(H(x * 0.068f, 0.04f, 0.157f), R, HU, HF, {0.034f, 0.037f, 0.02f}, w ? RAYWHITE : kEyeWhite, kSkin);
        k.ellipsoid(H(x * 0.064f, 0.036f, 0.173f), R, HU, HF, {0.015f, 0.016f, 0.006f}, w ? RAYWHITE : kDark, kLens);
        k.ring(H(x * 0.068f, 0.04f, 0.18f), HF, 0.052f, 0.011f, look.frames, kMetal);
        Color glass = kGlass;
        glass.a = 110;
        k.ellipsoid(H(x * 0.068f, 0.04f, 0.18f), R, HU, HF, {0.046f, 0.046f, 0.004f}, w ? RAYWHITE : glass, kLens);
        k.rod(H(x * 0.118f, 0.05f, 0.17f), H(x * 0.19f, 0.04f, 0.0f), 0.007f, look.frames, kMetal);
    }
    k.rod(H(-0.018f, 0.052f, 0.185f), H(0.018f, 0.052f, 0.185f), 0.008f, look.frames, kMetal);
}

void drawViewModel(gfx::Kit& k, const Look& look, Vec3 eye, float yaw, float pitch, const ViewModel& v) {
    const Vec3 dir = sim::forwardFrom(yaw, pitch), up = sim::forwardFrom(yaw, pitch + sim::kPi / 2);
    const Vec3 right = cross(dir, up);
    const bool melee = v.gun == sim::kBanana;
    const bool pistol = sim::weaponAt(v.gun).slot == sim::Slot::Secondary;
    const float hip = 1 - v.ads;
    const viewmodel::Hold a = viewmodel::scaled(v.hold, hip);  // aiming brings the sight straight up
    const float b = std::sin(v.bob) * 0.008f * hip, sway = std::cos(v.bob * 0.5f) * 0.006f * hip;

    // Aiming puts the grip exactly `height` below the line you look along, so the sight, which
    // is modelled that far above the grip, lands on the aim point. Kick only pushes the gun
    // back along the same line, so the sight stays on it while you spray.
    const viewmodel::Sight& sight = viewmodel::sightOf(v.gun);
    const Vec3 hipGrip = melee ? eye + dir * 0.42f + right * (0.2f + sway) - up * (0.16f + b)
                         : pistol ? eye + dir * 0.5f + right * (0.13f + sway) - up * (0.17f + b)
                                  : eye + dir * 0.44f + right * (0.17f + sway) - up * (0.2f + b);
    const Vec3 adsGrip = eye + dir * sight.grip - up * sight.height;
    const Vec3 grip = sim::lerp(hipGrip, adsGrip, v.ads) - dir * (0.05f * v.kick * (1 - 0.6f * v.ads)) -
                      up * (0.12f * v.lower) + right * a.right + up * a.up + dir * a.forward;

    // Turn the weapon: yaw and pitch about the grip, then roll about its barrel.
    // The banana is held side-on, so its curve and its spin are seen from the side.
    const float yw = sim::radians(a.yaw - (melee ? 68 : 0));
    const float pt = sim::radians(a.pitch) + (pistol ? 0.25f : 0.04f) * v.kick * hip  // no stock to soak up the kick
                     - 0.35f * v.lower;
    // Held in one hand on a rope, a gun cants over a little.
    const float rl = sim::radians(a.roll) + (melee ? -0.15f : -0.2f * v.ropeGrip * hip);
    const Vec3 ahead = dir * std::cos(yw) + right * std::sin(yw), side = right * std::cos(yw) - dir * std::sin(yw);
    const Vec3 gunDir = ahead * std::cos(pt) + up * std::sin(pt), upright = up * std::cos(pt) - ahead * std::sin(pt);
    const Vec3 gunUp = upright * std::cos(rl) - side * std::sin(rl);
    const float turn = sim::radians(a.spin);
    const Hands h = drawGun(k, v.gun, grip, gunDir * std::cos(turn) + gunUp * std::sin(turn),
                            gunUp * std::cos(turn) - gunDir * std::sin(turn), v.flash * (1 - 0.8f * v.ads), false, a.pump);

    if (v.gun == sim::kCarbine) {
        // The red dot floats in the window: a tint you can see through, and a glowing point.
        const Vec3 r = cross(gunDir, gunUp), at = grip + gunDir * 0.06f + gunUp * sight.height;
        k.block(at, r, gunUp, gunDir, {0.026f, 0.0235f, 0.0004f}, Color{120, 210, 225, 26}, kGlowing);
        k.ellipsoid(at - gunDir * 0.002f, r, gunUp, gunDir, {0.0027f, 0.0027f, 0.0004f}, Color{255, 40, 30, 80}, kGlowing);
        k.ellipsoid(at - gunDir * 0.003f, r, gunUp, gunDir, {0.0013f, 0.0013f, 0.0004f}, Color{255, 36, 28, 255}, kGlowing);
    }
    // Furry forearms reaching up from below the screen, with team wristbands.
    const auto forearm = [&](Vec3 elbow, Vec3 hand) {
        k.capsule(elbow, hand, 0.034f, look.fur, kFur);
        k.ring(sim::lerp(elbow, hand, 0.78f), hand - elbow, 0.036f, 0.01f, look.team, kCloth);
    };
    for (const float s : {1.0f, -1.0f}) {
        const bool roped = s < 0 && v.ropeGrip > 0;
        if (melee && s < 0 && !roped) continue;  // one-handed
        const Vec3 hand = melee ? (s > 0 ? grip - up * 0.012f : eye - up * 0.4f - right * 0.18f + dir * 0.3f)
                          : s > 0 ? h.trigger
                                  : h.support;
        const Vec3 elbow = eye - up * 0.45f + right * (s > 0 ? 0.32f : -0.02f) + dir * (s > 0 ? 0.12f : 0.22f);
        if (!roped) {
            forearm(elbow, hand);
            k.ellipsoid(hand, right, up, dir, {0.03f, 0.028f, 0.034f}, look.skin, kSkin);
            continue;
        }
        drawRopeHand(k, look, eye, dir, up, right, hand, v);
    }
}

}  // namespace models
