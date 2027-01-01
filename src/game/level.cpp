#include "level.hpp"

#include <cmath>

#include "models.hpp"

namespace {

using sim::Vec3;

struct Paint {
    Color colour;
    gfx::Finish finish;
};

// The jungle has taken back an old banana plant: mossy stone, weathered wood, palm thatch on
// the roof, and the shipping containers faded and rusted under the canopy.
Paint paintFor(sim::Surface s, int tint) {
    static const Color containers[] = {{62, 118, 92, 255}, {62, 118, 92, 255}, {146, 70, 48, 255},
                                       {176, 144, 62, 255}, {78, 96, 120, 255}};
    switch (s) {
    case sim::Surface::Ground: return {{110, 102, 64, 255}, {0.5f, 0.03f, 0, 0}};   // jungle earth
    case sim::Surface::Boundary: return {{40, 78, 42, 255}, {0.15f, 0.05f, 0, 0}};  // a wall of leaves
    case sim::Surface::Concrete: return {{164, 164, 130, 255}, {0.3f, 0.05f, 0, 0}}; // old, mossy stone
    case sim::Surface::Slab: return {{148, 114, 74, 255}, {0.5f, 0.05f, 0, 0}};      // plank floor
    case sim::Surface::Roof: return {{168, 136, 76, 255}, {0.45f, 0.04f, 0, 0}};     // palm thatch
    case sim::Surface::Container: return {containers[static_cast<std::size_t>(tint) % 5], {0.9f, 0.2f, 0, 0}};
    case sim::Surface::Crate: return {{160, 116, 68, 255}, {0.8f, 0.05f, 0, 0}};
    case sim::Surface::Metal: return {{110, 122, 102, 255}, {0.35f, 0.45f, 0, 0}};  // weathered, greening
    case sim::Surface::Trim: return {{96, 80, 56, 255}, {0.2f, 0.1f, 0, 0}};        // dark timber
    }
    return {{200, 200, 200, 255}, {}};
}

Mesh rampMesh(const sim::Ramp& r) {
    const auto h = [&](float x, float z) { return r.surfaceAt({x, 0, z}); };
    const Vec3 a{r.min.x, h(r.min.x, r.min.z), r.min.z}, b{r.max.x, h(r.max.x, r.min.z), r.min.z};
    const Vec3 c{r.max.x, h(r.max.x, r.max.z), r.max.z}, d{r.min.x, h(r.min.x, r.max.z), r.max.z};
    const float lo = r.min.y;
    const Vec3 a0{a.x, lo, a.z}, b0{b.x, lo, b.z}, c0{c.x, lo, c.z}, d0{d.x, lo, d.z};
    std::vector<float> v;
    const auto tri = [&](Vec3 p, Vec3 q, Vec3 s) {
        for (const Vec3 x : {p, q, s}) v.insert(v.end(), {x.x, x.y, x.z});
    };
    const auto quad = [&](Vec3 p, Vec3 q, Vec3 s, Vec3 t) { tri(p, q, s); tri(p, s, t); };
    quad(d, c, b, a);        // top
    quad(a0, b0, b, a);      // the four sides (the low ones have no height and vanish)
    quad(b0, c0, c, b);
    quad(c0, d0, d, c);
    quad(d0, a0, a, d);
    return gfx::triangles(v.data(), static_cast<int>(v.size() / 3));
}

// Collects static shapes by colour and finish, to bake into one mesh each.
class Baker {
public:
    explicit Baker(const gfx::Kit& kit) : kit_(kit) {}
    gfx::Batch& in(Color c, gfx::Finish f) {
        for (auto& g : groups_)
            if (g.colour.r == c.r && g.colour.g == c.g && g.colour.b == c.b && g.colour.a == c.a && g.finish.grid == f.grid &&
                g.finish.shine == f.shine && g.finish.glow == f.glow && g.finish.rim == f.rim)
                return g.batch;
        groups_.push_back({c, f, {}});
        return groups_.back().batch;
    }
    void box(Vec3 min, Vec3 max, Color c, gfx::Finish f) { in(c, f).box(min, max); }
    void ellipsoid(Vec3 centre, Vec3 right, Vec3 up, Vec3 forward, Vec3 radii, Color c, gfx::Finish f) {
        in(c, f).add(kit_.unitSphereLow(), {right * radii.x, up * radii.y, forward * radii.z, centre});
    }
    void capsule(Vec3 a, Vec3 b, float r, Color c, gfx::Finish f) { in(c, f).add(kit_.unitSphereLow(), gfx::capsuleFrame(a, b, r)); }
    void sheet(Vec3 a, Vec3 b, Vec3 c, Color colour, gfx::Finish f) { in(colour, f).sheet(a, b, c); }

    struct Group {
        Color colour;
        gfx::Finish finish;
        gfx::Batch batch;
    };
    std::vector<Group> groups_;

private:
    const gfx::Kit& kit_;
};

constexpr gfx::Finish kLeafy{0, 0.08f, 0, 0.15f};
constexpr gfx::Finish kBark{0, 0.03f, 0, 0.1f};
const Color kLeaves[] = {{52, 112, 52, 255}, {70, 134, 58, 255}, {40, 92, 46, 255}, {88, 146, 62, 255}};
const Color kTrunk{104, 86, 62, 255};

// A number from 0 to 1 that looks random but is the same every time for the same inputs,
// so the jungle grows the same way on every machine.
float rnd(int i, int salt) {
    auto h = static_cast<unsigned>(i) * 374761393u + static_cast<unsigned>(salt) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65536.0f;
}

Vec3 crossOf(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// A leaf from `base` out along `out`, `width` across at its widest, its tip dropping by
// `droop` of its length, with a fold down the middle. Four flat triangles, so thousands are cheap.
void leaf(Baker& k, Vec3 base, Vec3 out, float length, float width, float droop, Color c) {
    out = sim::normalize(out);
    Vec3 side = crossOf(out, {0, 1, 0});
    if (sim::length(side) < 0.1f) side = {1, 0, 0};
    side = sim::normalize(side);
    const Vec3 up = crossOf(side, out);
    const Vec3 tip = base + out * length - Vec3{0, droop * length, 0};
    const Vec3 mid = base + out * (length * 0.45f) - Vec3{0, droop * length * 0.3f, 0};
    const Vec3 vein = mid + up * (width * 0.25f);
    k.sheet(base, mid + side * width, vein, c, kLeafy);
    k.sheet(vein, mid + side * width, tip, c, kLeafy);
    k.sheet(base, vein, mid - side * width, c, kLeafy);
    k.sheet(vein, tip, mid - side * width, c, kLeafy);
}

void palm(Baker& k, Vec3 base, float lean, float height) {
    const Color trunk{132, 104, 72, 255}, fronds{62, 132, 68, 255};
    Vec3 p = base;
    for (int i = 1; i <= 6; ++i) {
        const float t = static_cast<float>(i) / 6.0f;
        const Vec3 next = base + Vec3{lean * t * t, height * t, lean * 0.3f * t * t};
        k.capsule(p, next, 0.22f - 0.08f * t, trunk, kBark);
        p = next;
    }
    for (int i = 0; i < 9; ++i) {
        const float a = static_cast<float>(i) * 2 * sim::kPi / 9;
        leaf(k, p, {std::cos(a), 0.25f, std::sin(a)}, 3.2f, 0.5f, 0.45f, fronds);
    }
}

// A rainforest giant: buttress roots, a tall grey-brown trunk, a crown of leaf clumps, and
// lianas hanging from it.
void jungleTree(Baker& k, Vec3 base, float height, int seed) {
    const float lean = (rnd(seed, 1) - 0.5f) * 1.2f;
    const Vec3 top = base + Vec3{lean, height, lean * 0.5f};
    for (int i = 1; i <= 7; ++i) {
        const float t0 = static_cast<float>(i - 1) / 7, t1 = static_cast<float>(i) / 7;
        k.capsule(sim::lerp(base, top, t0), sim::lerp(base, top, t1), 0.65f - 0.3f * t1, kTrunk, kBark);
    }
    for (int i = 0; i < 5; ++i) {
        const float a = (static_cast<float>(i) + rnd(seed, 10 + i)) * 2 * sim::kPi / 5;
        const Vec3 out{std::cos(a), 0, std::sin(a)};
        k.capsule(base + out * 1.7f, base + out * 0.3f + Vec3{0, 2.2f, 0}, 0.2f, kTrunk, kBark);
    }
    for (int i = 0; i < 4; ++i) {  // branches out to the crown
        const float a = (static_cast<float>(i) + rnd(seed, 20 + i)) * 2 * sim::kPi / 4;
        k.capsule(top - Vec3{0, 1.5f, 0}, top + Vec3{std::cos(a) * 3.5f, 1.2f, std::sin(a) * 3.5f}, 0.2f, kTrunk, kBark);
    }
    for (int i = 0; i < 9; ++i) {
        const float a = rnd(seed, 30 + i) * 2 * sim::kPi, r = 1.5f + 3 * rnd(seed, 40 + i);
        const Vec3 c = top + Vec3{std::cos(a) * r, 0.6f + 1.6f * rnd(seed, 50 + i), std::sin(a) * r};
        const float size = 2.4f + 1.4f * rnd(seed, 60 + i);
        k.ellipsoid(c, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {size, size * 0.55f, size}, kLeaves[(seed + i) % 4], kLeafy);
    }
    for (int i = 0; i < 4; ++i) {  // lianas: sagging strands hanging from the crown
        const float a = rnd(seed, 70 + i) * 2 * sim::kPi, r = 2 + 2.5f * rnd(seed, 80 + i);
        Vec3 p = top + Vec3{std::cos(a) * r, -0.4f, std::sin(a) * r};
        const float drop = 4 + 5 * rnd(seed, 90 + i);
        for (int j = 1; j <= 8; ++j) {
            const Vec3 next = p + Vec3{0.12f * std::sin(static_cast<float>(j + i)), -drop / 8, 0.1f * std::cos(static_cast<float>(j))};
            k.capsule(p, next, 0.05f, Color{78, 90, 44, 255}, kBark);
            if (j % 2 == 0) leaf(k, next, {std::cos(a + static_cast<float>(j)), -0.3f, std::sin(a + static_cast<float>(j))}, 0.35f, 0.1f, 0.3f, kLeaves[j % 4]);
            p = next;
        }
    }
}

// A banana plant: a soft stem, great paddle leaves arching out, and a bunch of green bananas.
void bananaPlant(Baker& k, Vec3 base, float height, int seed) {
    const Vec3 top = base + Vec3{0, height, 0};
    k.capsule(base, top, 0.14f, Color{96, 122, 60, 255}, kLeafy);
    for (int i = 0; i < 7; ++i) {
        const float a = (static_cast<float>(i) + rnd(seed, i)) * 2 * sim::kPi / 7;
        leaf(k, top - Vec3{0, 0.1f * static_cast<float>(i % 3), 0}, {std::cos(a), 0.55f, std::sin(a)}, 1.9f, 0.34f, 0.7f,
             kLeaves[(seed + i) % 4]);
    }
    const Vec3 bunch = top + Vec3{0.25f, -0.55f, 0};
    for (int i = 0; i < 6; ++i) {
        const float a = static_cast<float>(i) * sim::kPi / 3;
        const Vec3 at = bunch + Vec3{std::cos(a) * 0.12f, -0.05f * static_cast<float>(i % 3), std::sin(a) * 0.12f};
        k.capsule(at, at + Vec3{std::cos(a) * 0.1f, 0.18f, std::sin(a) * 0.1f}, 0.045f, Color{150, 170, 60, 255}, kLeafy);
    }
    k.ellipsoid(bunch - Vec3{0, 0.32f, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0.08f, 0.14f, 0.08f}, Color{120, 48, 70, 255}, kLeafy);
}

// A fern: fronds from one point, kept under half a metre so nobody hides in it.
void fern(Baker& k, Vec3 base, float size, int seed) {
    for (int i = 0; i < 8; ++i) {
        const float a = (static_cast<float>(i) + rnd(seed, i)) * 2 * sim::kPi / 8;
        leaf(k, base, {std::cos(a), 0.9f, std::sin(a)}, size, size * 0.18f, 0.75f, kLeaves[(seed + i) % 4]);
    }
}

// Ivy spreading down a wall from its top: columns of small leaves lying flat on the wall,
// `out` from it, between u0 and u1 along it, each column stopping at its own height.
void ivy(Baker& k, Vec3 origin, Vec3 along, Vec3 out, float u0, float u1, float top, float lowest, int seed) {
    int n = 0;
    for (float u = u0; u < u1; u += 0.2f, ++n) {
        const float edge = std::min(u - u0, u1 - u) / 0.8f;  // shorter near the patch's ends
        const float bottom = top - (top - lowest) * (0.35f + 0.65f * rnd(seed, n)) * std::min(1.0f, 0.4f + edge);
        int m = 0;
        for (float y = top - 0.05f; y > bottom; y -= 0.17f, ++m) {
            const Vec3 at = origin + along * (u + 0.08f * (rnd(seed + m, n) - 0.5f)) + Vec3{0, y, 0} + out * 0.03f;
            const Vec3 dir = sim::normalize(along * (rnd(seed, n * 31 + m) - 0.5f) - Vec3{0, 1, 0});
            // Flat on the wall: the leaf's fold points out of it.
            const Vec3 side = crossOf(dir, out);
            const Vec3 tip = at + dir * 0.17f, mid = at + dir * 0.08f;
            const Color c = kLeaves[(n + m) % 4];
            k.sheet(at, mid + side * 0.07f, mid + out * 0.02f, c, kLeafy);
            k.sheet(mid + out * 0.02f, mid + side * 0.07f, tip, c, kLeafy);
            k.sheet(at, mid + out * 0.02f, mid - side * 0.07f, c, kLeafy);
            k.sheet(mid + out * 0.02f, tip, mid - side * 0.07f, c, kLeafy);
        }
    }
}

// Moss: a thin green skin on the low part of a wall, or over the top of something.
void moss(Baker& k, const sim::Box& b, int seed) {
    const Color green{84, 118, 56, 255};
    const float low = 0.2f + 0.25f * rnd(seed, 1);
    if (b.min.y <= 0.01f && b.max.y - b.min.y > 1.6f)
        k.box(b.min - Vec3{0.012f, 0, 0.012f}, Vec3{b.max.x + 0.012f, low, b.max.z + 0.012f}, green, {0.2f, 0.03f, 0, 0.1f});
    else if (b.max.y < 1.6f)  // low walls: moss along the top
        k.box({b.min.x - 0.01f, b.max.y - 0.03f, b.min.z - 0.01f}, {b.max.x + 0.01f, b.max.y + 0.012f, b.max.z + 0.01f}, green,
              {0.2f, 0.03f, 0, 0.1f});
}

// The jungle round the yard, and growing over the Packhouse. None of it is solid: all of it
// is outside the fence, flat on a wall, or too low to hide behind.
void jungle(Baker& k, const std::vector<sim::Box>& solids, const std::vector<sim::Surface>& surfaces) {
    // The fence: a hedge of leaf clumps along its top, so it reads as jungle, not as a wall.
    int n = 0;
    for (float x = -39; x <= 39; x += 1.7f, ++n)
        for (const float z : {26.5f, -26.5f}) {
            const float r = 1.1f + 0.6f * rnd(n, z > 0 ? 1 : 2);
            k.ellipsoid({x, 8 + 0.2f * rnd(n, 3), z}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {r * 1.2f, r, r}, kLeaves[n % 4], kLeafy);
        }
    for (float z = -26; z <= 26; z += 1.7f, ++n)
        for (const float x : {38.5f, -38.5f}) {
            const float r = 1.1f + 0.6f * rnd(n, x > 0 ? 4 : 5);
            k.ellipsoid({x, 8 + 0.2f * rnd(n, 6), z}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {r, r, r * 1.2f}, kLeaves[n % 4], kLeafy);
        }

    // Ferns at the foot of the fence, but not in the spawn rooms.
    for (int i = 0; i < 40; ++i) {
        const float x = -36 + 72 * rnd(i, 7);
        for (const float side : {1.0f, -1.0f}) fern(k, {x * side, 0, 25.6f * side}, 0.45f + 0.15f * rnd(i, 8), i);
    }
    for (int i = 0; i < 24; ++i) {
        const float z = -24 + 48 * rnd(i, 9);
        if (std::fabs(z) < 7.5f) continue;
        for (const float side : {1.0f, -1.0f}) fern(k, {-37.6f * side, 0, z * side}, 0.45f + 0.15f * rnd(i, 10), i + 50);
    }

    // Outside: rainforest giants, palms and banana plants, in rings round the fence.
    for (int i = 0; i < 12; ++i) {
        const float x = -44 + 8.0f * static_cast<float>(i) + 3 * rnd(i, 11);
        jungleTree(k, {x, 0, 33.0f + 4 * rnd(i, 12)}, 15 + 5 * rnd(i, 13), i);
        jungleTree(k, {-x, 0, -33.0f - 4 * rnd(i, 12)}, 15 + 5 * rnd(i, 13), i + 20);
        palm(k, {x + 4, 0, 29.5f + rnd(i, 14)}, 1.2f, 8 + 3 * rnd(i, 15));
        palm(k, {-x - 4, 0, -29.5f - rnd(i, 14)}, -1.2f, 8 + 3 * rnd(i, 15));
        bananaPlant(k, {x + 1.5f, 0, 28.0f}, 3.4f, i);
        bananaPlant(k, {-x - 1.5f, 0, -28.0f}, 3.4f, i + 20);
    }
    for (int i = 0; i < 7; ++i) {
        const float z = -24 + 8.0f * static_cast<float>(i) + 2 * rnd(i, 16);
        jungleTree(k, {46.0f + 3 * rnd(i, 17), 0, z}, 16 + 4 * rnd(i, 18), i + 40);
        jungleTree(k, {-46.0f - 3 * rnd(i, 17), 0, -z}, 16 + 4 * rnd(i, 18), i + 60);
        palm(k, {41.5f, 0, z + 3}, 1.0f, 9);
        palm(k, {-41.5f, 0, -z - 3}, -1.0f, 9);
        bananaPlant(k, {40.2f, 0, z - 2}, 3.2f, i + 40);
        bananaPlant(k, {-40.2f, 0, -z + 2}, 3.2f, i + 60);
    }

    // Ivy down the Packhouse's outside walls, where no door, window or rope is.
    const float top = 7.3f;
    for (const float t : {1.0f, -1.0f}) {
        const Vec3 north{0, 0, 7.0f * t}, west{-10.0f * t, 0, 0};
        const Vec3 alongX{t, 0, 0}, alongZ{0, 0, t}, outN{0, 0, t}, outW{-t, 0, 0};
        ivy(k, north, alongX, outN, -9.6f, -4.2f, top, 2.0f, 100 + static_cast<int>(t));
        ivy(k, west, alongZ, outW, -2.4f, 2.2f, top, 3.2f, 120 + static_cast<int>(t));
        ivy(k, west, alongZ, outW, 4.8f, 6.8f, top, 1.5f, 130 + static_cast<int>(t));
    }

    // Moss on the stone.
    for (std::size_t i = 0; i < solids.size(); ++i)
        if (surfaces[i] == sim::Surface::Concrete) moss(k, solids[i], static_cast<int>(i));
    // Old plank boards over the Packhouse's earth floor.
    k.box({-9.6f, 0, -6.6f}, {9.6f, 0.012f, 6.6f}, Color{128, 102, 70, 255}, {0.7f, 0.04f, 0, 0});
}

// A banana, as a curve of ellipsoids, flat against a wall facing `out`.
void bananaSign(Baker& k, Vec3 centre, Vec3 along, Vec3 out, float size) {
    const Color yellow{248, 210, 60, 255}, tip{96, 70, 36, 255};
    const Vec3 up{0, 1, 0};
    for (int i = 0; i <= 6; ++i) {
        const float t = static_cast<float>(i) / 6.0f * 2 - 1;  // -1 to 1
        const Vec3 p = centre + along * (t * size) + up * (-0.35f * size * (1 - t * t)) + out * 0.05f;
        const float r = size * (0.22f - 0.12f * t * t);
        k.ellipsoid(p, along, up, out, {r * 1.2f, r, 0.06f}, (i == 0 || i == 6) ? tip : yellow, {0, 0.25f, 0, 0.2f});
    }
}

// A climbing vine where a rope is: two woody strands twisted round each other, leaves
// sprouting along it, roots where it meets the ground and a knot of it round its top anchor.
// Drawn every frame, not baked, so leaves right by your face can get out of the way.
void drawVine(gfx::Kit& k, const sim::Rope& r, Vec3 eye) {
    const Color strands[] = {{96, 104, 48, 255}, {120, 112, 60, 255}};
    const Color leaves[] = {{60, 130, 56, 255}, {82, 148, 62, 255}};
    const gfx::Finish wood{0, 0.08f, 0, 0.25f}, leafy{0, 0.12f, 0, 0.2f};
    const float length = r.length();
    const Vec3 along = (r.b - r.a) * (1 / length);
    Vec3 s1 = crossOf(along, std::fabs(along.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
    s1 = sim::normalize(s1);
    const Vec3 s2 = crossOf(along, s1);
    const auto round = [&](float a) { return s1 * std::cos(a) + s2 * std::sin(a); };
    constexpr float kStep = 0.16f, kTwist = 3.2f;  // a segment, and radians of twist per metre
    for (int strand = 0; strand < 2; ++strand) {
        const float phase = static_cast<float>(strand) * sim::kPi;
        Vec3 prev = r.a + round(phase) * 0.022f;
        for (float d = kStep; d < length + kStep * 0.5f; d += kStep) {
            const float at = std::min(d, length);
            const Vec3 next = r.a + along * at + round(phase + at * kTwist) * 0.022f;
            k.limb(prev, next, 0.024f, strands[strand], wood);
            prev = next;
        }
    }
    // Leaves every 40 cm, turning round the vine, drooping. Any within reach of your eyes
    // bend away, so the vine never blocks your view while you ride it.
    int n = 0;
    for (float d = 0.35f; d < length - 0.2f; d += 0.4f, ++n) {
        const Vec3 base = r.a + along * d;
        const Vec3 out = round(static_cast<float>(n) * 2.4f);
        const Vec3 tip = base + out * 0.2f - along * 0.08f;
        if (sim::length(sim::lerp(base, tip, 0.5f) - eye) < 0.55f) continue;
        k.rod(base, base + out * 0.05f, 0.006f, strands[0], leafy);  // its stalk
        Vec3 side = sim::normalize(crossOf(out, along));
        k.ellipsoid(sim::lerp(base + out * 0.05f, tip, 0.5f), side, crossOf(side, sim::normalize(tip - base)),
                    sim::normalize(tip - base), {0.045f, 0.006f, 0.085f}, leaves[n % 2], leafy);
    }
    // The top: wound round a timber beam out from the parapet, with a tuft of leaves.
    Vec3 back = r.hasExit ? sim::horizontal(r.exit - r.b) : Vec3{};
    back = sim::length(back) > 0.1f ? sim::normalize(back) : s1;
    const Vec3 beamSide = crossOf(back, {0, 1, 0});
    k.block(r.b + back * 0.3f, beamSide, {0, 1, 0}, back, {0.08f, 0.08f, 0.42f}, Color{92, 74, 52, 255}, wood);
    for (const float y : {-0.08f, 0.0f, 0.08f}) k.ring(r.b + Vec3{0, y, 0}, along, 0.075f, 0.022f, strands[1], wood);
    for (int i = 0; i < 5; ++i) {
        const Vec3 out = round(static_cast<float>(i) * 1.3f);
        k.ellipsoid(r.b + out * 0.15f - along * 0.1f, sim::normalize(crossOf(out, along)), along, out, {0.06f, 0.08f, 0.006f},
                    leaves[i % 2], leafy);
    }
    // The bottom: roots spreading into the ground, or a knot if it starts up in the air.
    if (r.a.y > 0.6f) {
        for (const float y : {-0.06f, 0.06f}) k.ring(r.a + along * y, along, 0.07f, 0.022f, strands[1], wood);
        return;
    }
    for (int i = 0; i < 4; ++i) {
        const Vec3 out = round(static_cast<float>(i) * sim::kPi / 2 + 0.4f);
        k.limb(r.a, Vec3{r.a.x, 0.02f, r.a.z} + out * 0.35f, 0.028f, strands[i % 2], wood);
    }
    k.limb(r.a, Vec3{r.a.x, 0, r.a.z}, 0.04f, strands[0], wood);
}

}  // namespace

void LevelView::build(gfx::Kit& kit, const std::vector<sim::Box>& solids, const std::vector<sim::Surface>& surfaces,
                      const std::vector<int>& tints, const std::vector<sim::Ramp>& ramps, bool scenery) {
    Baker k(kit);
    for (std::size_t i = 0; i < solids.size(); ++i) {
        const Paint p = surfaces.empty() ? Paint{i == 0 ? Color{170, 164, 150, 255} : Color{196, 188, 170, 255}, {0.6f, 0.05f, 0, 0}}
                                         : paintFor(surfaces[i], tints[i]);
        const sim::Box& b = solids[i];
        k.box(b.min, b.max, p.colour, p.finish);
        if (!surfaces.empty() && surfaces[i] == sim::Surface::Container) {
            // Ribs along the long sides and a darker frame round the top.
            const Color rib = ColorBrightness(p.colour, -0.25f);
            const bool alongX = b.max.x - b.min.x > b.max.z - b.min.z;
            const float len = alongX ? b.max.x - b.min.x : b.max.z - b.min.z;
            for (float s = 0.3f; s < len - 0.2f; s += 0.6f) {
                const float c = (alongX ? b.min.x : b.min.z) + s;
                if (alongX) k.box({c - 0.04f, b.min.y, b.min.z - 0.03f}, {c + 0.04f, b.max.y, b.max.z + 0.03f}, rib, p.finish);
                else k.box({b.min.x - 0.03f, b.min.y, c - 0.04f}, {b.max.x + 0.03f, b.max.y, c + 0.04f}, rib, p.finish);
            }
            k.box({b.min.x - 0.04f, b.max.y - 0.12f, b.min.z - 0.04f}, {b.max.x + 0.04f, b.max.y + 0.01f, b.max.z + 0.04f},
                  rib, p.finish);
        }
        if (!surfaces.empty() && surfaces[i] == sim::Surface::Crate) {
            // Dark edges, so a crate reads as a crate and its height is easy to judge.
            const Color edge = ColorBrightness(p.colour, -0.35f);
            // They stand 5 mm proud of the faces: at the same depth, the two would flicker.
            const float e = 0.05f;
            const Vec3 lo = b.min - Vec3{0.005f, 0, 0.005f}, hi = b.max + Vec3{0.005f, 0.005f, 0.005f};
            for (const float x : {lo.x, hi.x - e})
                for (const float z : {lo.z, hi.z - e}) k.box({x, lo.y, z}, {x + e, hi.y, z + e}, edge, p.finish);
            for (const float z : {lo.z, hi.z - e}) k.box({lo.x, hi.y - e, z}, {hi.x, hi.y, z + e}, edge, p.finish);
            for (const float x : {lo.x, hi.x - e}) k.box({x, hi.y - e, lo.z}, {x + e, hi.y, hi.z}, edge, p.finish);
        }
    }
    if (scenery) {
        // Banana signs on the Packhouse, and the jungle.
        bananaSign(k, {3, 5.7f, 7.0f}, {1, 0, 0}, {0, 0, 1}, 1.7f);
        bananaSign(k, {-3, 5.7f, -7.0f}, {-1, 0, 0}, {0, 0, -1}, 1.7f);
        jungle(k, solids, surfaces);
    }
    for (const auto& g : k.groups_) baked_.push_back({g.batch.build(), g.colour, g.finish});
    for (const sim::Ramp& r : ramps) baked_.push_back({rampMesh(r), Color{142, 108, 70, 255}, {0.7f, 0.05f, 0, 0}});  // timber
    kit.bakeShadows([&] {
        for (const Baked& b : baked_) kit.mesh(b.mesh, b.colour);
    });
}

void LevelView::unload() {
    for (Baked& b : baked_) UnloadMesh(b.mesh);
    baked_.clear();
}

void LevelView::draw(gfx::Kit& k, const sim::World& world, Vec3 eye) const {
    for (const Baked& b : baked_) k.mesh(b.mesh, b.colour, b.finish);

    // Doors swing about their hinges; a broken one is gone.
    for (const sim::Door& d : world.doors) {
        if (d.broken()) continue;
        const Vec3 along = d.along == 0 ? Vec3{d.width > 0 ? 1.0f : -1.0f, 0, 0} : Vec3{0, 0, d.width > 0 ? 1.0f : -1.0f};
        const Vec3 across = d.along == 0 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
        const float angle = d.swing * sim::kPi / 2;
        const Vec3 dir = along * std::cos(std::fabs(angle)) + across * (std::sin(angle));
        const Vec3 normal = sim::normalize(Vec3{-dir.z, 0, dir.x});
        const float w = std::fabs(d.width);
        const Vec3 centre = d.hinge + dir * (w / 2) + Vec3{0, d.height / 2, 0};
        const float damage = 1 - d.health / d.maxHealth;
        const Color wood = ColorBrightness(Color{62, 128, 86, 255}, -0.4f * damage);
        k.block(centre, dir, {0, 1, 0}, normal, {w / 2, d.height / 2, d.thickness / 2}, wood, {0, 0.1f, 0, 0.1f});
        k.block(centre + Vec3{0, 0.45f, 0}, dir, {0, 1, 0}, normal, {w / 2 - 0.15f, 0.25f, d.thickness / 2 + 0.01f},
                ColorBrightness(wood, -0.2f), {0, 0.1f, 0, 0.1f});  // a panel
        for (const float side : {-1.0f, 1.0f})
            k.sphere({{0.04f, 0, 0}, {0, 0.04f, 0}, {0, 0, 0.04f},
                      d.hinge + dir * (w - 0.18f) + Vec3{0, 1.0f, 0} + normal * (side * (d.thickness / 2 + 0.03f))},
                     Color{214, 184, 90, 255}, {0, 0.8f, 0, 0.2f});  // handles
    }

    for (const sim::Rope& r : world.ropes) drawVine(k, r, eye);
}

void LevelView::drawShadow(gfx::Kit& k, const sim::World& world, Vec3 feet) const {
    float ground = -100;
    for (const sim::Box& b : world.solids)
        if (feet.x > b.min.x && feet.x < b.max.x && feet.z > b.min.z && feet.z < b.max.z && b.max.y <= feet.y + 0.05f)
            ground = std::max(ground, b.max.y);
    for (const sim::Ramp& r : world.ramps)
        if (r.inside(feet) && r.surfaceAt(feet) <= feet.y + 0.05f) ground = std::max(ground, r.surfaceAt(feet));
    if (ground < -50) return;
    const float fade = std::clamp(1 - (feet.y - ground) / 4, 0.2f, 1.0f);
    k.cylinder({{0.34f, 0, 0}, {0, 0.01f, 0}, {0, 0, 0.34f}, {feet.x, ground + 0.012f, feet.z}},
               Color{20, 18, 16, static_cast<unsigned char>(80 * fade)}, {0, 0, 0, 0});
}
