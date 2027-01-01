#pragma once
// A small kit for drawing lit shapes: one shader with sun, sky light, rim light and fog,
// and four unit meshes (cube, sphere, cylinder, torus) that every model is made from.
// Shapes are placed with a frame (three axes and a position), so an ellipsoid is just a
// sphere with axes of different lengths.
#include <raylib.h>

#include <functional>
#include <vector>

#include "../sim/math.hpp"

namespace gfx {

inline Vector3 rl(sim::Vec3 v) { return {v.x, v.y, v.z}; }

// How a surface catches the light.
struct Finish {
    float grid = 0;      // 0 to 1: darkens a 1 m grid on level geometry, so speed reads
    float shine = 0.15f; // specular highlight strength
    float glow = 0;      // 0 to 1: lit from inside (muzzle flash, pickup beam)
    float rim = 0.35f;   // edge light that separates characters from the background
};

// Three axes (with length) and a position.
struct Frame {
    sim::Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, at;
};

class Kit {
public:
    void load();
    void unload();

    // The sky: a gradient, a sun where the light comes from, and thin clouds. Call first, inside
    // BeginMode3D.
    void sky(sim::Vec3 eye);
    // Call once a frame inside BeginMode3D, before drawing anything lit.
    void begin(sim::Vec3 eye, Color fog, float fogDensity);

    // Sun shadows. Whatever `drawLevel` draws casts them, on level surfaces only: fighters are
    // never darkened, so standing in shade doesn't hide anyone. The level doesn't move, so this
    // is drawn once when it loads.
    void bakeShadows(const std::function<void()>& drawLevel);

    void cube(const Frame& f, Color c, Finish finish = {});
    void sphere(const Frame& f, Color c, Finish finish = {});
    void cylinder(const Frame& f, Color c, Finish finish = {});  // unit cylinder runs along f.y from 0 to 1
    void torus(const Frame& f, Color c, Finish finish = {});     // ring of radius 1 around f.z
    void mesh(const Mesh& m, Color c, Finish finish = {});        // a mesh already in world space

    // Helpers built on those.
    void box(sim::Vec3 min, sim::Vec3 max, Color c, Finish finish = {});
    void ellipsoid(sim::Vec3 centre, sim::Vec3 right, sim::Vec3 up, sim::Vec3 forward, sim::Vec3 radii, Color c,
                   Finish finish = {});
    void rod(sim::Vec3 a, sim::Vec3 b, float radius, Color c, Finish finish = {});  // a cylinder from a to b
    void limb(sim::Vec3 a, sim::Vec3 b, float radius, Color c, Finish finish = {}); // a rod with round ends
    // A smooth, soft-ended shape from a to b: an ellipsoid stretched along the segment.
    // Two that overlap at a joint blend into each other, which reads as a toy figure.
    void capsule(sim::Vec3 a, sim::Vec3 b, float radius, Color c, Finish finish = {});
    void ring(sim::Vec3 centre, sim::Vec3 axis, float radius, float thickness, Color c, Finish finish = {});
    // A box along arbitrary axes: centre, unit axes, and half sizes along each.
    void block(sim::Vec3 centre, sim::Vec3 right, sim::Vec3 up, sim::Vec3 forward, sim::Vec3 half, Color c,
               Finish finish = {});

    Shader shader{};
    const Mesh& unitSphereLow() const { return sphereLow_; }  // for scenery baked by the thousand

private:
    void draw(const Mesh& m, const Frame& f, Color c, const Finish& finish);
    Mesh cube_{}, sphere_{}, sphereLow_{}, cylinder_{}, torus_{};
    Material material_{}, skyMaterial_{};
    Shader skyShader_{};
    int gridLoc_ = -1, shineLoc_ = -1, glowLoc_ = -1, rimLoc_ = -1, viewLoc_ = -1, fogLoc_ = -1, fogDensityLoc_ = -1;
    int shadowMapLoc_ = -1, sunViewLoc_ = -1, sunProjectionLoc_ = -1, shadowsLoc_ = -1;
    unsigned int shadowBuffer_ = 0, shadowMap_ = 0;  // OpenGL names; 0 until baked
    Finish last_{-1, -1, -1, -1};
};

// The frame Kit::capsule uses for a stretched sphere from a to b.
Frame capsuleFrame(sim::Vec3 a, sim::Vec3 b, float radius);

// A mesh built from triangles, with flat normals. For ramps and other one-off shapes.
Mesh triangles(const float* xyz, int vertexCount);

// Many shapes of one colour merged into a single mesh, so a whole level draws in a few
// calls instead of a thousand. Frames must have axes at right angles (they always do here).
class Batch {
public:
    void add(const Mesh& unit, const Frame& f);
    void box(sim::Vec3 min, sim::Vec3 max);
    // A flat triangle, seen from both sides: a few of them make a leaf.
    void sheet(sim::Vec3 a, sim::Vec3 b, sim::Vec3 c);
    bool empty() const { return positions_.empty(); }
    Mesh build() const;

private:
    std::vector<float> positions_, normals_;
};

}  // namespace gfx
