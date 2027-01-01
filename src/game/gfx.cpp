#include "gfx.hpp"

#include <rlgl.h>

#include <cstdlib>
#include <cstring>
#include <tuple>

namespace gfx {
namespace {

const char* kVertex = R"(#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
out vec3 fragPosition;
out vec3 fragNormal;
void main() {
    fragPosition = vec3(matModel * vec4(vertexPosition, 1.0));
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

const char* kFragment = R"(#version 330
in vec3 fragPosition;
in vec3 fragNormal;
uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 fogColor;
uniform float fogDensity;
uniform float grid;
uniform float shine;
uniform float glow;
uniform float rim;
uniform sampler2D shadowMap;   // how far the sun's light gets, seen from the sun
uniform mat4 sunView, sunProjection;  // from the world to that picture
uniform float shadows;         // 0 until there is one
out vec4 finalColor;

const vec3 sun = normalize(vec3(-0.45, 0.8, 0.35));
const vec3 sunColour = vec3(1.0, 0.93, 0.78);
const vec3 sky = vec3(0.58, 0.72, 0.64);      // light off a green, hazy jungle sky
const vec3 bounce = vec3(0.32, 0.33, 0.22);   // and off leaf litter

// 0 in the sun, 1 in shade, in between at the edges.
float shade(vec3 n) {
    vec4 p = sunProjection * sunView * vec4(fragPosition + n * 0.06, 1.0);  // off the surface, so it doesn't shade itself
    vec3 at = p.xyz * 0.5 + 0.5;
    if (any(lessThan(at, vec3(0.0))) || any(greaterThan(at, vec3(1.0)))) return 0.0;
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    float dark = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y) dark += at.z - 0.0002 > texture(shadowMap, at.xy + vec2(x, y) * texel).r ? 1.0 : 0.0;
    return dark / 9.0;
}

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

void main() {
    vec3 n = normalize(fragNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 base = colDiffuse.rgb;

    if (grid > 0.0) {
        // A thin line every metre, on whichever plane this face lies in, plus a faint
        // checker every two metres. Level geometry reads as a size at a glance.
        vec3 a = abs(n);
        vec2 uv = a.y > 0.5 ? fragPosition.xz : (a.x > 0.5 ? fragPosition.zy : fragPosition.xy);
        vec2 g = abs(fract(uv) - 0.5);
        float line = smoothstep(0.465, 0.5, max(g.x, g.y));
        float check = mod(floor(uv.x * 0.5) + floor(uv.y * 0.5), 2.0);
        base *= 1.0 - grid * (0.35 * line + 0.05 * check);
        base *= 0.93 + 0.1 * noise(uv * 0.45) + 0.04 * noise(uv * 3.0);  // weathering, so big walls aren't one flat colour
    }

    vec3 v = normalize(viewPos - fragPosition);
    float diffuse = max(dot(n, sun), 0.0);
    if (grid > 0.0 && shadows > 0.0) diffuse *= 1.0 - 0.6 * shade(n);
    vec3 ambient = mix(bounce, sky, 0.5 + 0.5 * n.y) * 0.62;
    vec3 colour = base * (ambient + sunColour * diffuse * 0.78);
    vec3 h = normalize(sun + v);
    colour += sunColour * pow(max(dot(n, h), 0.0), 40.0) * shine;
    colour += vec3(1.0, 0.97, 0.9) * pow(1.0 - max(dot(n, v), 0.0), 3.0) * rim * 0.35;
    colour = mix(colour, base * 1.6, glow);

    float d = length(viewPos - fragPosition);
    float fog = 1.0 - exp(-fogDensity * d);
    finalColor = vec4(mix(colour, fogColor, fog), colDiffuse.a);
}
)";

// Drawn on the inside of a big box round the camera, coloured by direction alone.
const char* kSkyVertex = R"(#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
out vec3 direction;
void main() {
    direction = vertexPosition;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

const char* kSkyFragment = R"(#version 330
in vec3 direction;
out vec4 finalColor;

const vec3 sun = normalize(vec3(-0.45, 0.8, 0.35));  // the same as in the world's shader
const vec3 horizon = vec3(176.0, 202.0, 176.0) / 255.0;  // the same as kHorizon in scene.cpp: humid haze
const vec3 zenith = vec3(0.30, 0.54, 0.64);

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

void main() {
    vec3 d = normalize(direction);
    float up = max(d.y, 0.0);
    vec3 c = mix(horizon, zenith, pow(up, 0.55));
    float s = max(dot(d, sun), 0.0);
    c += vec3(1.0, 0.92, 0.74) * (0.18 * pow(s, 12.0) + smoothstep(0.9988, 0.9994, s));
    vec2 p = d.xz / (up + 0.12) * 1.6;  // a flat layer of cloud, stretching out at the horizon
    float cloud = 0.55 * noise(p) + 0.3 * noise(p * 2.3 + 7.0) + 0.15 * noise(p * 5.1 + 3.0);
    c = mix(c, vec3(1.0), 0.6 * smoothstep(0.48, 0.85, cloud) * smoothstep(0.03, 0.3, up));
    finalColor = vec4(c, 1.0);
}
)";

Matrix toMatrix(const Frame& f) {
    Matrix m{};
    m.m15 = 1;
    m.m0 = f.x.x; m.m1 = f.x.y; m.m2 = f.x.z;
    m.m4 = f.y.x; m.m5 = f.y.y; m.m6 = f.y.z;
    m.m8 = f.z.x; m.m9 = f.z.y; m.m10 = f.z.z;
    m.m12 = f.at.x; m.m13 = f.at.y; m.m14 = f.at.z;
    return m;
}

// Two unit vectors at right angles to `d`, for orienting rods and rings.
void perpendiculars(sim::Vec3 d, sim::Vec3& a, sim::Vec3& b) {
    const sim::Vec3 helper = std::fabs(d.y) < 0.9f ? sim::Vec3{0, 1, 0} : sim::Vec3{1, 0, 0};
    a = sim::normalize(sim::Vec3{d.y * helper.z - d.z * helper.y, d.z * helper.x - d.x * helper.z,
                                 d.x * helper.y - d.y * helper.x});
    b = sim::Vec3{d.y * a.z - d.z * a.y, d.z * a.x - d.x * a.z, d.x * a.y - d.y * a.x};
}

// Shapes are often given as (right, up, forward), which is a mirrored set of axes. Drawn
// that way a shape turns inside out: the shader sees its back faces and lights them from the
// wrong side. Every unit shape looks the same from left and right, so flipping one axis
// puts it right without changing its outline.
Frame unmirrored(Frame f) {
    const sim::Vec3 c{f.x.y * f.y.z - f.x.z * f.y.y, f.x.z * f.y.x - f.x.x * f.y.z, f.x.x * f.y.y - f.x.y * f.y.x};
    if (sim::dot(c, f.z) < 0) f.x = f.x * -1.0f;
    return f;
}

}  // namespace

void Kit::load() {
    shader = LoadShaderFromMemory(kVertex, kFragment);
    shader.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(shader, "matModel");
    shader.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(shader, "matNormal");
    gridLoc_ = GetShaderLocation(shader, "grid");
    shineLoc_ = GetShaderLocation(shader, "shine");
    glowLoc_ = GetShaderLocation(shader, "glow");
    rimLoc_ = GetShaderLocation(shader, "rim");
    viewLoc_ = GetShaderLocation(shader, "viewPos");
    fogLoc_ = GetShaderLocation(shader, "fogColor");
    fogDensityLoc_ = GetShaderLocation(shader, "fogDensity");
    shadowMapLoc_ = GetShaderLocation(shader, "shadowMap");
    sunViewLoc_ = GetShaderLocation(shader, "sunView");
    sunProjectionLoc_ = GetShaderLocation(shader, "sunProjection");
    shadowsLoc_ = GetShaderLocation(shader, "shadows");
    cube_ = GenMeshCube(1, 1, 1);
    sphere_ = GenMeshSphere(1, 14, 20);
    sphereLow_ = GenMeshSphere(1, 8, 12);
    cylinder_ = GenMeshCylinder(1, 1, 18);
    torus_ = GenMeshTorus(0.16f, 2.0f, 12, 40);
    material_ = LoadMaterialDefault();
    material_.shader = shader;
    skyShader_ = LoadShaderFromMemory(kSkyVertex, kSkyFragment);
    skyMaterial_ = LoadMaterialDefault();
    skyMaterial_.shader = skyShader_;
}

void Kit::unload() {
    UnloadMesh(cube_);
    UnloadMesh(sphere_);
    UnloadMesh(sphereLow_);
    UnloadMesh(cylinder_);
    UnloadMesh(torus_);
    if (shadowMap_ != 0) rlUnloadFramebuffer(shadowBuffer_);  // takes the texture with it
    UnloadShader(shader);
    UnloadShader(skyShader_);
}

void Kit::sky(sim::Vec3 eye) {
    constexpr float kSize = 500;  // well inside raylib's far plane, well outside the map
    rlDisableDepthMask();
    DrawMesh(cube_, skyMaterial_, toMatrix({{kSize, 0, 0}, {0, kSize, 0}, {0, 0, kSize}, eye}));
    rlEnableDepthMask();
}

void Kit::begin(sim::Vec3 eye, Color fog, float fogDensity) {
    const float e[3] = {eye.x, eye.y, eye.z};
    const float f[3] = {fog.r / 255.0f, fog.g / 255.0f, fog.b / 255.0f};
    SetShaderValue(shader, viewLoc_, e, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, fogLoc_, f, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, fogDensityLoc_, &fogDensity, SHADER_UNIFORM_FLOAT);
    last_ = {-1, -1, -1, -1};
    const float shadows = shadowMap_ != 0 ? 1.0f : 0.0f;
    SetShaderValue(shader, shadowsLoc_, &shadows, SHADER_UNIFORM_FLOAT);
    if (shadowMap_ == 0) return;
    const int slot = 10;  // raylib uses the first few for its own textures
    rlEnableShader(shader.id);
    rlActiveTextureSlot(slot);
    rlEnableTexture(shadowMap_);
    rlSetUniform(shadowMapLoc_, &slot, RL_SHADER_UNIFORM_INT, 1);
    rlActiveTextureSlot(0);
}

void Kit::bakeShadows(const std::function<void()>& drawLevel) {
    constexpr int kSize = 4096;
    constexpr float kAcross = 96;  // metres: the whole arena, corner to corner
    if (shadowMap_ == 0) {
        shadowBuffer_ = rlLoadFramebuffer();
        shadowMap_ = rlLoadTextureDepth(kSize, kSize, false);
        rlFramebufferAttach(shadowBuffer_, shadowMap_, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    }
    RenderTexture2D target{};
    target.id = shadowBuffer_;
    target.texture.width = target.texture.height = kSize;

    Camera3D sun{};  // looking along the light in kFragment, from outside the arena
    sun.position = {-0.45f * 80, 0.8f * 80, 0.35f * 80};
    sun.up = {0, 1, 0};
    sun.fovy = kAcross;
    sun.projection = CAMERA_ORTHOGRAPHIC;
    BeginTextureMode(target);
    rlClearScreenBuffers();
    BeginMode3D(sun);
    const Matrix view = rlGetMatrixModelview(), projection = rlGetMatrixProjection();
    const float off = 0;
    SetShaderValue(shader, shadowsLoc_, &off, SHADER_UNIFORM_FLOAT);
    drawLevel();
    EndMode3D();
    EndTextureMode();
    SetShaderValueMatrix(shader, sunViewLoc_, view);
    SetShaderValueMatrix(shader, sunProjectionLoc_, projection);
}

void Kit::draw(const Mesh& m, const Frame& f, Color c, const Finish& finish) {
    if (finish.grid != last_.grid) SetShaderValue(shader, gridLoc_, &finish.grid, SHADER_UNIFORM_FLOAT);
    if (finish.shine != last_.shine) SetShaderValue(shader, shineLoc_, &finish.shine, SHADER_UNIFORM_FLOAT);
    if (finish.glow != last_.glow) SetShaderValue(shader, glowLoc_, &finish.glow, SHADER_UNIFORM_FLOAT);
    if (finish.rim != last_.rim) SetShaderValue(shader, rimLoc_, &finish.rim, SHADER_UNIFORM_FLOAT);
    last_ = finish;
    material_.maps[MATERIAL_MAP_DIFFUSE].color = c;
    DrawMesh(m, material_, toMatrix(unmirrored(f)));
}

void Kit::cube(const Frame& f, Color c, Finish finish) { draw(cube_, f, c, finish); }
void Kit::sphere(const Frame& f, Color c, Finish finish) { draw(sphere_, f, c, finish); }
void Kit::cylinder(const Frame& f, Color c, Finish finish) { draw(cylinder_, f, c, finish); }
void Kit::torus(const Frame& f, Color c, Finish finish) { draw(torus_, f, c, finish); }
void Kit::mesh(const Mesh& m, Color c, Finish finish) { draw(m, Frame{}, c, finish); }

void Kit::box(sim::Vec3 min, sim::Vec3 max, Color c, Finish finish) {
    const sim::Vec3 size = max - min;
    cube({{size.x, 0, 0}, {0, size.y, 0}, {0, 0, size.z}, (min + max) * 0.5f}, c, finish);
}

void Kit::ellipsoid(sim::Vec3 centre, sim::Vec3 right, sim::Vec3 up, sim::Vec3 forward, sim::Vec3 radii, Color c,
                    Finish finish) {
    sphere({right * radii.x, up * radii.y, forward * radii.z, centre}, c, finish);
}

void Kit::rod(sim::Vec3 a, sim::Vec3 b, float radius, Color c, Finish finish) {
    const sim::Vec3 d = b - a;
    const float len = sim::length(d);
    if (len < 1e-5f) return;
    sim::Vec3 p, q;
    perpendiculars(d * (1 / len), p, q);
    cylinder({p * radius, d, q * radius, a}, c, finish);
}

void Kit::limb(sim::Vec3 a, sim::Vec3 b, float radius, Color c, Finish finish) {
    // The rod is a touch thinner than its round ends, so their surfaces don't fight.
    rod(a, b, radius * 0.97f, c, finish);
    const float r = radius;
    sphere({{r, 0, 0}, {0, r, 0}, {0, 0, r}, a}, c, finish);
    sphere({{r, 0, 0}, {0, r, 0}, {0, 0, r}, b}, c, finish);
}

Frame capsuleFrame(sim::Vec3 a, sim::Vec3 b, float radius) {
    const sim::Vec3 d = b - a;
    const float len = std::max(1e-5f, sim::length(d));
    sim::Vec3 p, q;
    const sim::Vec3 axis = d * (1 / len);
    perpendiculars(axis, p, q);
    return {p * radius, axis * (len / 2 + radius * 0.75f), q * radius, (a + b) * 0.5f};
}

void Kit::capsule(sim::Vec3 a, sim::Vec3 b, float radius, Color c, Finish finish) {
    sphere(capsuleFrame(a, b, radius), c, finish);
}

void Kit::ring(sim::Vec3 centre, sim::Vec3 axis, float radius, float thickness, Color c, Finish finish) {
    // The torus mesh has radius 1 and a tube of 0.16; scale its depth separately so a thin
    // ring stays round in section.
    sim::Vec3 p, q;
    const sim::Vec3 n = sim::normalize(axis);
    perpendiculars(n, p, q);
    const float tube = thickness / 0.16f;
    torus({p * radius, q * radius, n * tube, centre}, c, finish);
}

void Kit::block(sim::Vec3 centre, sim::Vec3 right, sim::Vec3 up, sim::Vec3 forward, sim::Vec3 half, Color c,
                Finish finish) {
    cube({right * (2 * half.x), up * (2 * half.y), forward * (2 * half.z), centre}, c, finish);
}

Mesh triangles(const float* xyz, int vertexCount) {
    Mesh m{};
    m.vertexCount = vertexCount;
    m.triangleCount = vertexCount / 3;
    m.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned>(vertexCount * 3 * sizeof(float))));
    m.normals = static_cast<float*>(MemAlloc(static_cast<unsigned>(vertexCount * 3 * sizeof(float))));
    std::memcpy(m.vertices, xyz, static_cast<std::size_t>(vertexCount) * 3 * sizeof(float));
    for (int t = 0; t < m.triangleCount; ++t) {
        const float* v = xyz + t * 9;
        const sim::Vec3 a{v[0], v[1], v[2]}, b{v[3], v[4], v[5]}, c{v[6], v[7], v[8]};
        const sim::Vec3 e1 = b - a, e2 = c - a;
        const sim::Vec3 n = sim::normalize({e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x});
        for (int k = 0; k < 3; ++k) {
            m.normals[t * 9 + k * 3] = n.x;
            m.normals[t * 9 + k * 3 + 1] = n.y;
            m.normals[t * 9 + k * 3 + 2] = n.z;
        }
    }
    UploadMesh(&m, false);
    return m;
}

}  // namespace gfx

namespace gfx {

void Batch::add(const Mesh& unit, const Frame& given) {
    const Frame f = unmirrored(given);
    // Normals go through the inverse transpose, which for right-angled axes is each axis
    // divided by its squared length.
    const auto inv = [](sim::Vec3 a) { return a * (1 / std::max(1e-12f, sim::dot(a, a))); };
    const sim::Vec3 nx = inv(f.x), ny = inv(f.y), nz = inv(f.z);
    const int count = unit.indices ? unit.triangleCount * 3 : unit.vertexCount;
    for (int k = 0; k < count; ++k) {
        const int v = unit.indices ? unit.indices[k] : k;
        const float* p = unit.vertices + v * 3;
        const float* n = unit.normals + v * 3;
        const sim::Vec3 at = f.at + f.x * p[0] + f.y * p[1] + f.z * p[2];
        const sim::Vec3 normal = sim::normalize(nx * n[0] + ny * n[1] + nz * n[2]);
        positions_.insert(positions_.end(), {at.x, at.y, at.z});
        normals_.insert(normals_.end(), {normal.x, normal.y, normal.z});
    }
}

void Batch::box(sim::Vec3 min, sim::Vec3 max) {
    // Built by hand rather than from the cube mesh, whose faces share corners.
    const sim::Vec3 c[8] = {{min.x, min.y, min.z}, {max.x, min.y, min.z}, {max.x, max.y, min.z}, {min.x, max.y, min.z},
                            {min.x, min.y, max.z}, {max.x, min.y, max.z}, {max.x, max.y, max.z}, {min.x, max.y, max.z}};
    const int faces[6][4] = {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 4, 7, 3}, {1, 2, 6, 5}, {3, 7, 6, 2}, {0, 1, 5, 4}};
    const sim::Vec3 normals[6] = {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    for (int f = 0; f < 6; ++f)
        for (const int k : {0, 1, 2, 0, 2, 3}) {
            const sim::Vec3 p = c[faces[f][k]];
            positions_.insert(positions_.end(), {p.x, p.y, p.z});
            normals_.insert(normals_.end(), {normals[f].x, normals[f].y, normals[f].z});
        }
}

void Batch::sheet(sim::Vec3 a, sim::Vec3 b, sim::Vec3 c) {
    const sim::Vec3 u = b - a, v = c - a;
    const sim::Vec3 n = sim::normalize({u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x});
    for (const auto& [p, q, r, normal] : {std::tuple{a, b, c, n}, std::tuple{a, c, b, n * -1.0f}})
        for (const sim::Vec3 corner : {p, q, r}) {
            positions_.insert(positions_.end(), {corner.x, corner.y, corner.z});
            normals_.insert(normals_.end(), {normal.x, normal.y, normal.z});
        }
}

Mesh Batch::build() const {
    Mesh m{};
    m.vertexCount = static_cast<int>(positions_.size() / 3);
    m.triangleCount = m.vertexCount / 3;
    const auto bytes = static_cast<unsigned>(positions_.size() * sizeof(float));
    m.vertices = static_cast<float*>(MemAlloc(bytes));
    m.normals = static_cast<float*>(MemAlloc(bytes));
    std::memcpy(m.vertices, positions_.data(), bytes);
    std::memcpy(m.normals, normals_.data(), bytes);
    UploadMesh(&m, false);
    return m;
}

}  // namespace gfx
