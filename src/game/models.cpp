#include "models.hpp"

#include "../sim/weapon.hpp"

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

Hands carbine(gfx::Kit& k, const GunFrame& g, bool white, bool aimed) {
    // Receiver, top rail and the jungle-green handguard.
    part(k, g, 0.05f, 0.0f, 0.17f, 0.045f, 0.028f, kGunmetal, kMetal, white);
    part(k, g, 0.08f, 0.052f, 0.2f, 0.008f, 0.017f, kBlack, kMetal, white);
    part(k, g, 0.34f, 0.0f, 0.13f, 0.038f, 0.033f, kJungle, kMatte, white);
    for (int i = 0; i < 4; ++i)  // vent slots
        part(k, g, 0.26f + 0.05f * static_cast<float>(i), 0.012f, 0.012f, 0.012f, 0.035f, kBlack, kMatte, white);
    barrel(k, g, 0.46f, 0.68f, 0.0f, 0.012f, kBlack, white);
    part(k, g, 0.68f, 0.0f, 0.025f, 0.016f, 0.016f, kSteel, kMetal, white);  // muzzle brake
    part(k, g, 0.44f, 0.05f, 0.008f, 0.02f, 0.006f, kBlack, kMatte, white);   // front sight
    // Optic: a short tube with a glass front.
    part(k, g, 0.06f, 0.068f, 0.035f, 0.01f, 0.014f, kBlack, kMetal, white);
    if (!aimed) {
        barrel(k, g, -0.03f, 0.13f, 0.09f, 0.022f, kGunmetal, white);
        k.ellipsoid(g.at(0.131f, 0.09f), g.r, g.u, g.f, {0.019f, 0.019f, 0.003f}, maybe(kGlass, white), kLens);
    } else {
        k.ring(g.at(-0.03f, 0.09f), g.f, 0.024f, 0.004f, maybe(kBlack, white), kMetal);
    }
    k.ring(g.at(0.13f, 0.09f), g.f, 0.024f, 0.006f, maybe(kBlack, white), kMetal);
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

Hands smg(gfx::Kit& k, const GunFrame& g, bool white, bool aimed) {
    part(k, g, 0.04f, 0.0f, 0.13f, 0.042f, 0.026f, kTan, kMatte, white);
    part(k, g, 0.04f, -0.04f, 0.1f, 0.008f, 0.024f, kGunmetal, kMatte, white);  // lower receiver
    part(k, g, 0.05f, 0.048f, 0.11f, 0.007f, 0.016f, kBlack, kMetal, white);
    barrel(k, g, 0.17f, 0.4f, 0.005f, 0.026f, kBlack, white);  // the suppressor
    k.ring(g.at(0.4f, 0.005f), g.f, 0.026f, 0.004f, maybe(kSteel, white), kMetal);
    // Red-dot sight.
    part(k, g, 0.02f, 0.066f, 0.03f, 0.012f, 0.014f, kBlack, kMetal, white);
    k.ring(g.at(0.05f, 0.088f), g.f, 0.018f, 0.004f, maybe(kBlack, white), kMetal);
    if (!aimed)
        k.ellipsoid(g.at(0.05f, 0.088f), g.r, g.u, g.f, {0.014f, 0.014f, 0.002f}, maybe(Color{255, 120, 120, 255}, white),
                    kLens);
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

Hands scattergun(gfx::Kit& k, const GunFrame& g, bool white, bool aimed) {
    const Color wood{116, 74, 44, 255}, coconut{88, 58, 36, 255}, husk{140, 104, 66, 255};
    // Receiver, a wide barrel over the tube magazine, and a bell muzzle.
    part(k, g, 0.03f, 0.0f, 0.12f, 0.042f, 0.03f, kGunmetal, kMetal, white);
    part(k, g, 0.03f, 0.047f, 0.12f, 0.006f, 0.014f, kBlack, kMetal, white);
    barrel(k, g, 0.14f, 0.56f, 0.018f, 0.022f, kBlack, white);
    barrel(k, g, 0.14f, 0.46f, -0.028f, 0.015f, kSteel, white);
    k.ring(g.at(0.56f, 0.018f), g.f, 0.026f, 0.007f, maybe(kSteel, white), kMetal);
    part(k, g, 0.47f, -0.005f, 0.012f, 0.026f, 0.014f, kBlack, kMetal, white);  // barrel band
    // The pump: half a coconut shell, husky stripes round it.
    k.ellipsoid(g.at(0.31f, -0.032f), g.r, g.u, g.f, {0.038f, 0.034f, 0.075f}, maybe(coconut, white), kMatte);
    for (int i = 0; i < 3; ++i)
        k.ring(g.at(0.26f + 0.05f * static_cast<float>(i), -0.032f), g.f, 0.036f, 0.004f, maybe(husk, white), kMatte);
    // Ghost-ring sight: a post at the front, a ring at the back.
    part(k, g, 0.53f, 0.05f, 0.005f, 0.012f, 0.004f, maybe(kBanana, white), kMatte, white);
    if (!aimed) k.ring(g.at(0.0f, 0.075f), g.f, 0.018f, 0.005f, maybe(kBlack, white), kMetal);
    else k.ring(g.at(0.0f, 0.075f), g.f, 0.03f, 0.004f, maybe(kBlack, white), kMetal);
    part(k, g, 0.0f, 0.058f, 0.008f, 0.012f, 0.006f, kBlack, kMetal, white);
    // Shells on the side saddle, then grip, trigger and a wooden stock.
    for (int i = 0; i < 4; ++i)
        k.rod(g.at(-0.02f + 0.03f * static_cast<float>(i), -0.02f, 0.034f),
              g.at(-0.02f + 0.03f * static_cast<float>(i), 0.025f, 0.034f), 0.009f,
              maybe(Color{196, 50, 44, 255}, white), kMatte);
    part(k, g, -0.07f, -0.075f, 0.024f, 0.058f, 0.024f, wood, kMatte, white, -20);
    part(k, g, 0.0f, -0.052f, 0.004f, 0.015f, 0.004f, kBlack, kMetal, white);
    part(k, g, -0.24f, -0.03f, 0.13f, 0.042f, 0.026f, wood, kMatte, white, 5);
    part(k, g, -0.375f, -0.045f, 0.012f, 0.06f, 0.03f, kRubber, kMatte, white);
    return {g.at(-0.07f, -0.06f), g.at(0.31f, -0.05f), g.at(0.59f, 0.018f)};
}

Hands longshot(gfx::Kit& k, const GunFrame& g, bool white, bool aimed) {
    const Color gold{226, 178, 64, 255};
    // A long fluted barrel, a big scope with gold rings, a skeleton stock, a bipod folded up.
    part(k, g, 0.05f, 0.0f, 0.16f, 0.044f, 0.03f, kGunmetal, kMetal, white);
    part(k, g, 0.3f, 0.0f, 0.11f, 0.034f, 0.03f, kBlack, kMatte, white);
    barrel(k, g, 0.4f, 0.98f, 0.005f, 0.014f, kBlack, white);
    for (int i = 0; i < 3; ++i)
        k.ring(g.at(0.5f + 0.12f * static_cast<float>(i), 0.005f), g.f, 0.016f, 0.004f, maybe(kSteel, white), kMetal);
    part(k, g, 0.99f, 0.005f, 0.035f, 0.022f, 0.022f, kSteel, kMetal, white);  // muzzle brake
    // Scope: when aimed only the rings are drawn, so you look through it.
    if (!aimed) {
        barrel(k, g, -0.06f, 0.22f, 0.1f, 0.028f, kBlack, white);
        k.ellipsoid(g.at(0.221f, 0.1f), g.r, g.u, g.f, {0.025f, 0.025f, 0.003f}, maybe(kGlass, white), kLens);
    }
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

// ---- Secondaries and the club. Each is held in the right hand only; the left hand cups
// the grip from below, so `support` sits just under `trigger`.

Hands peashooter(gfx::Kit& k, const GunFrame& g, bool white, bool aimed) {
    const Color green{98, 150, 70, 255}, pea{150, 206, 92, 255};
    // A slim slide over a pea-green frame, a short barrel with a round muzzle like a pea pod.
    part(k, g, 0.07f, 0.03f, 0.1f, 0.022f, 0.016f, kGunmetal, kMetal, white);
    part(k, g, 0.06f, -0.002f, 0.085f, 0.014f, 0.018f, green, kMatte, white);
    for (int i = 0; i < 4; ++i)  // grip serrations on the slide
        part(k, g, -0.01f + 0.012f * static_cast<float>(i), 0.03f, 0.003f, 0.019f, 0.017f, kBlack, kMatte, white);
    k.sphere({g.r * 0.014f, g.u * 0.014f, g.f * 0.014f, g.at(0.175f, 0.03f)}, maybe(pea, white), kMatte);
    part(k, g, 0.165f, 0.06f, 0.004f, 0.008f, 0.003f, maybe(kBanana, white), kMatte, white);  // front sight
    if (!aimed) part(k, g, -0.02f, 0.06f, 0.005f, 0.008f, 0.012f, kBlack, kMetal, white);  // rear sight
    part(k, g, 0.0f, -0.06f, 0.022f, 0.055f, 0.016f, green, kMatte, white, -14);              // grip
    k.ring(g.at(0.05f, -0.03f), g.r, 0.016f, 0.003f, maybe(kBlack, white), kMetal);          // trigger guard
    return {g.at(0.0f, -0.05f), g.at(-0.005f, -0.085f), g.at(0.19f, 0.03f)};
}

Hands sawnOff(gfx::Kit& k, const GunFrame& g, bool white, bool aimed) {
    const Color wood{132, 86, 50, 255}, dark{78, 50, 30, 255};
    // Two short barrels side by side, a hinge block, and a stubby wooden grip cut to a hook.
    for (const float side : {-0.017f, 0.017f}) {
        barrel(k, g, 0.08f, 0.36f, 0.02f, 0.016f, kSteel, white);
        k.rod(g.at(0.08f, 0.02f, side), g.at(0.36f, 0.02f, side), 0.016f, maybe(kSteel, white), kMetal);
        k.ring(g.at(0.36f, 0.02f, side), g.f, 0.016f, 0.004f, maybe(kBlack, white), kMetal);
    }
    part(k, g, 0.05f, 0.012f, 0.04f, 0.032f, 0.036f, kGunmetal, kMetal, white);  // hinge block
    part(k, g, 0.2f, -0.012f, 0.09f, 0.014f, 0.03f, wood, kMatte, white);       // fore-end
    part(k, g, 0.08f, 0.05f, 0.006f, 0.008f, 0.006f, maybe(kBanana, white), kMatte, white);  // bead sight
    if (!aimed) part(k, g, 0.0f, 0.045f, 0.012f, 0.008f, 0.01f, kBlack, kMetal, white);    // top lever
    part(k, g, -0.035f, -0.05f, 0.03f, 0.05f, 0.022f, wood, kMatte, white, -28);
    part(k, g, -0.058f, -0.086f, 0.022f, 0.018f, 0.021f, dark, kMatte, white, -28);  // the hooked end
    k.ring(g.at(0.03f, -0.025f), g.r, 0.018f, 0.003f, maybe(kBlack, white), kMetal);
    return {g.at(-0.03f, -0.045f), g.at(0.2f, -0.03f), g.at(0.38f, 0.02f)};
}

Hands handCannon(gfx::Kit& k, const GunFrame& g, bool white, bool aimed) {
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
    part(k, g, 0.245f, 0.085f, 0.005f, 0.012f, 0.004f, maybe(kBanana, white), kMatte, white);
    if (!aimed) part(k, g, -0.035f, 0.08f, 0.006f, 0.01f, 0.014f, kBlack, kMetal, white);
    part(k, g, -0.01f, -0.065f, 0.026f, 0.065f, 0.02f, kRubber, kMatte, white, -16);
    part(k, g, -0.045f, 0.03f, 0.012f, 0.014f, 0.01f, kBlack, kMetal, white, 30);  // hammer
    k.ring(g.at(0.05f, -0.035f), g.r, 0.02f, 0.004f, maybe(kBlack, white), kMetal);
    return {g.at(-0.01f, -0.055f), g.at(-0.015f, -0.095f), g.at(0.27f, 0.032f)};
}

Hands club(gfx::Kit& k, const GunFrame& g, bool white, bool) {
    const Color handle{150, 110, 64, 255}, wrap{196, 50, 44, 255}, shell{96, 64, 38, 255}, fibre{160, 122, 78, 255};
    // A wooden handle with a red grip wrap, and a whole coconut on the end.
    k.rod(g.at(-0.05f, 0.0f), g.at(0.42f, 0.0f), 0.018f, maybe(handle, white), kMatte);
    for (int i = 0; i < 4; ++i)
        k.ring(g.at(-0.03f + 0.03f * static_cast<float>(i), 0.0f), g.f, 0.021f, 0.006f, maybe(wrap, white), kCloth);
    k.ellipsoid(g.at(0.5f, 0.0f), g.r, g.u, g.f, {0.075f, 0.075f, 0.085f}, maybe(shell, white), kMatte);
    for (int i = 0; i < 3; ++i)  // fibres round the shell
        k.ring(g.at(0.47f + 0.03f * static_cast<float>(i), 0.0f), g.f, 0.072f - 0.006f * std::fabs(static_cast<float>(i) - 1),
               0.005f, maybe(fibre, white), kMatte);
    for (const float a : {-0.02f, 0.0f, 0.02f})  // the three dark "eyes" on the end
        k.ellipsoid(g.at(0.585f, 0.012f, a), g.r, g.u, g.f, {0.009f, 0.009f, 0.004f}, maybe(kDark, white), kMatte);
    return {g.at(0.0f, 0.0f), g.at(0.07f, 0.0f), g.at(0.5f, 0.0f)};
}

}  // namespace

Color teamColour(int team) { return team == 0 ? Color{58, 132, 238, 255} : Color{242, 122, 40, 255}; }

Look lookFor(int slot, int team) {
    static const Color furs[] = {{124, 80, 48, 255}, {98, 100, 112, 255}, {180, 128, 60, 255}};
    static const Color frames[] = {{26, 26, 30, 255}, {196, 44, 54, 255}, {28, 142, 142, 255}};
    const auto i = static_cast<std::size_t>(slot) % 3;
    const Color t = teamColour(team);
    const Color dark{static_cast<unsigned char>(t.r * 0.55f), static_cast<unsigned char>(t.g * 0.55f),
                     static_cast<unsigned char>(t.b * 0.55f), 255};
    return {furs[i], {234, 198, 160, 255}, frames[i], t, dark};
}

Hands drawGun(gfx::Kit& kit, int gun, Vec3 grip, Vec3 forward, Vec3 up, float flash, bool white, bool aimed) {
    const GunFrame g{grip, forward, up, cross(forward, up)};
    Hands h;
    switch (gun) {
    case sim::kCarbine: h = carbine(kit, g, white, aimed); break;
    case sim::kSmg: h = smg(kit, g, white, aimed); break;
    case sim::kScattergun: h = scattergun(kit, g, white, aimed); break;
    case sim::kPeashooter: h = peashooter(kit, g, white, aimed); break;
    case sim::kSawnOff: h = sawnOff(kit, g, white, aimed); break;
    case sim::kHandCannon: h = handCannon(kit, g, white, aimed); break;
    case sim::kClub: return club(kit, g, white, aimed);  // no muzzle, no flash
    default: h = longshot(kit, g, white, aimed); break;
    }
    if (flash > 0) {
        const float s = 0.05f + 0.06f * flash;
        kit.ellipsoid(h.muzzle + forward * s, g.r, g.u, g.f, {s * 0.7f, s * 0.7f, s * 1.4f}, kFlash, kGlowing);
    }
    return h;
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
    const Hands h = drawGun(k, pose.gun, grip, gunForward, sim::normalize(aimUp + aim * (0.6f * pose.lower)),
                            muzzleFlash, w);
    for (const float side : {1.0f, -1.0f}) {
        const Vec3 shoulder = P(side * 0.25f, 1.33f, 0);
        const Vec3 hand = side > 0 ? h.trigger : h.support;
        const Vec3 elbow = (shoulder + hand) * 0.5f - U * 0.1f + R * (side * 0.09f);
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

void drawViewModel(gfx::Kit& k, const Look& look, Vec3 eye, float yaw, float pitch, int gun, float kick,
                   float lower, float bob, float flash, float ads) {
    const Vec3 dir = sim::forwardFrom(yaw, pitch), up = sim::forwardFrom(yaw, pitch + sim::kPi / 2);
    const Vec3 right = cross(dir, up);
    const float hip = 1 - ads;
    const float b = std::sin(bob) * 0.008f * hip, sway = std::cos(bob * 0.5f) * 0.006f * hip;
    const Vec3 hipGrip = eye + dir * 0.44f + right * (0.17f + sway) - up * (0.2f + b);
    const Vec3 adsGrip = eye + dir * 0.34f - up * 0.135f;  // the sight just under the crosshair
    Vec3 grip = sim::lerp(hipGrip, adsGrip, ads) - dir * (0.05f * kick) - up * (0.12f * lower);
    Vec3 gunDir = sim::normalize(dir + up * (0.04f * kick * hip) - up * (0.35f * lower));
    Vec3 gunUp = sim::normalize(up - dir * (0.04f * kick * hip) + dir * (0.35f * lower));
    const bool sidearm = gun == sim::kPeashooter || gun == sim::kSawnOff || gun == sim::kHandCannon;
    if (sidearm) {
        // Held out further and kicked up more: a pistol has no stock to soak it up.
        grip = grip + dir * 0.06f - right * (0.05f * hip) + up * (0.03f * hip);
        gunDir = sim::normalize(gunDir + up * (0.25f * kick));
    }
    if (gun == sim::kClub) {
        // Resting on the shoulder, angled up and across. A swing (kick from 1 down to 0)
        // brings it down and across in front of you.
        const float swing = kick > 0 ? std::sin(sim::kPi * (1 - kick)) : 0.0f;
        const Vec3 rest = sim::normalize(dir * 0.45f + up * 0.75f - right * 0.35f);
        const Vec3 hit = sim::normalize(dir * 1.0f - up * 0.25f - right * 0.55f);
        gunDir = sim::normalize(sim::lerp(rest, hit, swing) - up * (0.35f * lower));
        gunUp = sim::normalize(cross(right, gunDir));
        grip = eye + dir * (0.34f + 0.12f * swing) + right * (0.2f - 0.12f * swing) - up * (0.24f - 0.06f * swing);
    }
    const Hands h = drawGun(k, gun, grip, gunDir, gunUp, flash, false);
    // Furry forearms reaching up from below the screen, with team wristbands.
    for (const float side : {1.0f, -1.0f}) {
        const Vec3 hand = side > 0 ? h.trigger : h.support;
        const Vec3 elbow = eye - up * 0.45f + right * (side > 0 ? 0.32f : -0.02f) + dir * (side > 0 ? 0.12f : 0.22f);
        k.capsule(elbow, hand, 0.034f, look.fur, kFur);
        k.ring(sim::lerp(elbow, hand, 0.78f), hand - elbow, 0.036f, 0.01f, look.team, kCloth);
        k.ellipsoid(hand, right, up, dir, {0.03f, 0.028f, 0.034f}, look.skin, kSkin);
    }
}

}  // namespace models
