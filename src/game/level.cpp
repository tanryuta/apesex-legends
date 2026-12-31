#include "level.hpp"

#include <cmath>

#include "models.hpp"

namespace {

using sim::Vec3;

struct Paint {
    Color colour;
    gfx::Finish finish;
};

Paint paintFor(sim::Surface s, int tint) {
    static const Color containers[] = {{58, 150, 148, 255}, {58, 150, 148, 255}, {184, 64, 52, 255},
                                       {224, 172, 52, 255}, {62, 104, 174, 255}};
    switch (s) {
    case sim::Surface::Ground: return {{186, 174, 146, 255}, {0.6f, 0.04f, 0, 0}};
    case sim::Surface::Boundary: return {{70, 110, 74, 255}, {0.25f, 0.05f, 0, 0}};
    case sim::Surface::Concrete: return {{230, 218, 186, 255}, {0.3f, 0.06f, 0, 0}};
    case sim::Surface::Slab: return {{200, 190, 168, 255}, {0.5f, 0.05f, 0, 0}};
    case sim::Surface::Roof: return {{168, 84, 64, 255}, {0.45f, 0.08f, 0, 0}};
    case sim::Surface::Container: return {containers[static_cast<std::size_t>(tint) % 5], {0.9f, 0.25f, 0, 0}};
    case sim::Surface::Crate: return {{170, 122, 72, 255}, {0.8f, 0.05f, 0, 0}};
    case sim::Surface::Metal: return {{128, 140, 150, 255}, {0.35f, 0.6f, 0, 0}};
    case sim::Surface::Trim: return {{98, 104, 112, 255}, {0.2f, 0.2f, 0, 0}};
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

    struct Group {
        Color colour;
        gfx::Finish finish;
        gfx::Batch batch;
    };
    std::vector<Group> groups_;

private:
    const gfx::Kit& kit_;
};

void palm(Baker& k, Vec3 base, float lean, float height) {
    const Color trunk{132, 104, 72, 255}, leaf{62, 132, 68, 255};
    Vec3 p = base;
    for (int i = 1; i <= 6; ++i) {
        const float t = static_cast<float>(i) / 6.0f;
        const Vec3 next = base + Vec3{lean * t * t, height * t, lean * 0.3f * t * t};
        k.capsule(p, next, 0.22f - 0.08f * t, trunk, {0, 0.05f, 0, 0.1f});
        p = next;
    }
    for (int i = 0; i < 7; ++i) {
        const float a = static_cast<float>(i) * 2 * sim::kPi / 7;
        const Vec3 out{std::cos(a), -0.25f, std::sin(a)};
        k.ellipsoid(p + out * 1.3f, sim::normalize({-out.z, 0, out.x}), {0, 1, 0}, sim::normalize(out),
                    {0.45f, 0.06f, 1.5f}, leaf, {0, 0.1f, 0, 0.2f});
    }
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

}  // namespace

void LevelView::build(const gfx::Kit& kit, const std::vector<sim::Box>& solids, const std::vector<sim::Surface>& surfaces,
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
            const float e = 0.05f;
            for (const float x : {b.min.x, b.max.x - e})
                for (const float z : {b.min.z, b.max.z - e}) k.box({x, b.min.y, z}, {x + e, b.max.y, z + e}, edge, p.finish);
            k.box({b.min.x, b.max.y - e, b.min.z}, {b.max.x, b.max.y + 0.005f, b.min.z + e}, edge, p.finish);
            k.box({b.min.x, b.max.y - e, b.max.z - e}, {b.max.x, b.max.y + 0.005f, b.max.z}, edge, p.finish);
            k.box({b.min.x, b.max.y - e, b.min.z}, {b.min.x + e, b.max.y + 0.005f, b.max.z}, edge, p.finish);
            k.box({b.max.x - e, b.max.y - e, b.min.z}, {b.max.x, b.max.y + 0.005f, b.max.z}, edge, p.finish);
        }
    }
    if (scenery) {
        // Banana signs on the Packhouse, palms beyond the fence.
        bananaSign(k, {3, 5.7f, 7.0f}, {1, 0, 0}, {0, 0, 1}, 1.7f);
        bananaSign(k, {-3, 5.7f, -7.0f}, {-1, 0, 0}, {0, 0, -1}, 1.7f);
        for (int i = 0; i < 9; ++i) {
            const float x = -36 + 9.0f * static_cast<float>(i);
            palm(k, {x, 0, 30.0f + static_cast<float>(i % 3)}, 1.2f, 8 + static_cast<float>(i % 3));
            palm(k, {-x, 0, -30.0f - static_cast<float>(i % 3)}, -1.2f, 8 + static_cast<float>(i % 3));
        }
        for (int i = 0; i < 5; ++i) {
            const float z = -20 + 10.0f * static_cast<float>(i);
            palm(k, {42, 0, z}, 1.0f, 9);
            palm(k, {-42, 0, -z}, -1.0f, 9);
        }
    }
    for (const auto& g : k.groups_) baked_.push_back({g.batch.build(), g.colour, g.finish});
    for (const sim::Ramp& r : ramps) baked_.push_back({rampMesh(r), Color{204, 192, 162, 255}, {0.7f, 0.05f, 0, 0}});
}

void LevelView::unload() {
    for (Baked& b : baked_) UnloadMesh(b.mesh);
    baked_.clear();
}

void LevelView::draw(gfx::Kit& k, const sim::World& world, float time) const {
    (void)time;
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

    // Ropes, with an anchor at each end.
    for (const sim::Rope& r : world.ropes) {
        k.rod(r.a, r.b, 0.035f, Color{210, 176, 116, 255}, {0, 0.1f, 0, 0.3f});
        for (const Vec3 end : {r.a, r.b})
            k.box(end - Vec3{0.12f, 0.06f, 0.12f}, end + Vec3{0.12f, 0.06f, 0.12f}, Color{70, 74, 82, 255}, {0, 0.5f, 0, 0});
        // Knots every metre, as hand holds.
        for (float t = 0.1f; t < 1; t += 1 / r.length())
            k.sphere({{0.06f, 0, 0}, {0, 0.05f, 0}, {0, 0, 0.06f}, r.at(t)}, Color{186, 150, 96, 255}, {0, 0.1f, 0, 0.3f});
    }

}

void LevelView::drawZone(gfx::Kit& k, Vec3 centre, float radius, int holder, float time) const {
    Color c = holder == 0 || holder == 1 ? models::teamColour(holder) : holder == 2 ? Color{230, 60, 60, 255}
                                                                                   : Color{240, 240, 230, 255};
    const float pulse = 0.5f + 0.5f * std::sin(time * 4);
    k.ring(centre + Vec3{0, 0.03f, 0}, {0, 1, 0}, radius, 0.05f, c, {0, 0, 0.8f + 0.2f * pulse, 0});
    for (int i = 0; i < 24; ++i) {  // posts around the edge
        const float a = static_cast<float>(i) * 2 * sim::kPi / 24 + time * 0.2f;
        const Vec3 p = centre + Vec3{std::cos(a) * radius, 0, std::sin(a) * radius};
        k.rod(p, p + Vec3{0, 0.35f + 0.1f * pulse, 0}, 0.025f, c, {0, 0, 1, 0});
    }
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
