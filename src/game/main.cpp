// The playable game. This file only reads input and draws. All rules live in src/sim.
//
//   apesex_legends                      play
//   apesex_legends --demo               a bot plays for you (useful for recording video)
//   apesex_legends --demo --shot F N    save a picture to file F after N frames, then quit
//   apesex_legends --pattern            start with the spray pattern overlay on (P toggles)
//   apesex_legends --showcase F         save a close-up of the three characters to file F
#include <raylib.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "../sim/arena.hpp"
#include "../sim/bot.hpp"

namespace {

constexpr int kPlayer = 0;
constexpr float kRespawnSeconds = 2.5f;

Vector3 rl(sim::Vec3 v) { return {v.x, v.y, v.z}; }

struct Options {
    bool demo = false, pattern = false;
    std::string showcase;  // file to save a close-up of the characters to
    std::string shotFile;
    int shotFrame = 0;
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--demo")) o.demo = true;
        if (!std::strcmp(argv[i], "--pattern")) o.pattern = true;
        if (!std::strcmp(argv[i], "--showcase") && i + 1 < argc) o.showcase = argv[i + 1];
        if (!std::strcmp(argv[i], "--shot") && i + 2 < argc) {
            o.shotFile = argv[i + 1];
            o.shotFrame = std::atoi(argv[i + 2]);
        }
    }
    return o;
}

// Turns keyboard and mouse into a Command.
class PlayerInput {
public:
    explicit PlayerInput(float yaw) : yaw_(yaw) {}

    // Call once per drawn frame.
    void poll(bool zoomed) {
        const float sensitivity = zoomed ? 0.0013f : 0.0022f;
        const Vector2 mouse = GetMouseDelta();
        yaw_ = sim::wrapAngle(yaw_ + mouse.x * sensitivity);
        pitch_ = std::clamp(pitch_ - mouse.y * sensitivity, sim::radians(-89), sim::radians(89));
        // On a fast monitor many frames have no simulation step. A key that was only
        // "just pressed" during one of those would be lost, so remember it until used.
        reload_ |= IsKeyPressed(KEY_R);
        if (IsKeyPressed(KEY_ONE)) select_ = 0;
        if (IsKeyPressed(KEY_TWO)) select_ = 1;
    }

    // Call once per simulation step.
    sim::Command take() {
        sim::Command c;
        c.yaw = yaw_;
        c.pitch = pitch_;
        c.forward = static_cast<float>(IsKeyDown(KEY_W)) - static_cast<float>(IsKeyDown(KEY_S));
        c.strafe = static_cast<float>(IsKeyDown(KEY_D)) - static_cast<float>(IsKeyDown(KEY_A));
        c.jump = IsKeyDown(KEY_SPACE);
        c.crouch = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_C);
        c.sprint = IsKeyDown(KEY_LEFT_SHIFT);
        c.fire = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        c.ads = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
        c.reload = std::exchange(reload_, false);
        c.selectWeapon = std::exchange(select_, -1);
        return c;
    }

    void face(float yaw) { yaw_ = yaw; pitch_ = 0; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }

private:
    float yaw_, pitch_ = 0;
    bool reload_ = false;
    int select_ = -1;
};

// Fake lighting: each side of a box gets a fixed brightness, so shapes are readable
// without needing a shader.
void drawBox(const sim::Box& b, Color fill, Color edge) {
    const sim::Vec3 centre = (b.min + b.max) * 0.5f, size = b.max - b.min;
    const auto quad = [&](Vector3 p, Vector3 q, Vector3 r, Vector3 s, float brightness) {
        const Color c = ColorBrightness(fill, brightness);
        DrawTriangle3D(p, q, r, c);  // corners go anticlockwise as seen from outside
        DrawTriangle3D(p, r, s, c);
    };
    const auto [x0, y0, z0] = b.min;
    const auto [x1, y1, z1] = b.max;
    quad({x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, {x0, y1, z0}, 0.12f);   // top
    quad({x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, -0.5f);   // bottom
    quad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, 0.0f);    // front, +z
    quad({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, -0.3f);   // back, -z
    quad({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, -0.12f);  // right, +x
    quad({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, -0.2f);   // left, -x
    DrawCubeWiresV(rl(centre), rl(size), edge);
}

// ---- Characters: monkeys in glasses ------------------------------------------------
// Drawn from spheres and cylinders, so there are no model files to load. The hit boxes
// (Fighter::headBox and torsoBox) don't change; the monkey is drawn to fill them.

struct MonkeyLook {
    Color fur, face, frames, scarf;
};

// A few looks so the bots are easy to tell apart. The scarf shows the team.
MonkeyLook lookFor(int id, int team) {
    static const Color furs[] = {{122, 78, 46, 255}, {96, 100, 112, 255}, {176, 128, 60, 255}};
    static const Color frames[] = {{24, 24, 28, 255}, {178, 40, 48, 255}, {26, 122, 128, 255}};
    const auto i = static_cast<std::size_t>(id) % 3;
    const Color scarf = team == 0 ? Color{70, 140, 230, 255} : Color{236, 112, 46, 255};
    return {furs[i], {228, 190, 150, 255}, frames[i], scarf};
}

// Positions on the monkey's body: x to its right, y up from its feet, z forward.
struct Frame {
    sim::Vec3 feet, right, forward;
    float scale;  // shorter while crouching
    Vector3 at(float x, float y, float z) const {
        return rl(feet + right * x + sim::Vec3{0, y * scale, 0} + forward * z);
    }
};

void limb(Vector3 from, Vector3 to, float radius, Color c) {
    DrawCylinderEx(from, to, radius, radius * 0.85f, 8, c);
    DrawSphereEx(to, radius * 0.95f, 6, 8, c);
}

void drawMonkey(const sim::Fighter& who, int id, sim::Vec3 feet, bool flash) {
    MonkeyLook look = lookFor(id, who.team);
    if (flash) look = {RAYWHITE, RAYWHITE, RAYWHITE, RAYWHITE};
    const Frame f{feet, sim::rightFrom(who.yaw), sim::forwardFrom(who.yaw, 0),
                  who.body.height() / sim::Body::kStandHeight};

    // Legs and feet
    for (const float side : {-0.13f, 0.13f}) {
        limb(f.at(side, 0.72f, 0), f.at(side * 1.1f, 0.08f, 0.02f), 0.085f, look.fur);
        DrawSphereEx(f.at(side * 1.1f, 0.06f, 0.08f), 0.08f, 6, 8, look.face);
    }
    // Body, belly and scarf
    DrawCapsule(f.at(0, 0.78f, 0), f.at(0, 1.30f, 0), 0.24f, 8, 6, look.fur);
    DrawSphereEx(f.at(0, 0.98f, 0.12f), 0.17f, 8, 10, look.face);
    DrawCylinderEx(f.at(0, 1.36f, 0), f.at(0, 1.47f, 0), 0.25f, 0.2f, 12, look.scarf);
    // Tail: a curl up behind, from short segments
    sim::Vec3 prev{0, 0.80f, -0.2f};
    for (int i = 1; i <= 7; ++i) {
        const float t = static_cast<float>(i) / 7.0f;
        const sim::Vec3 next{0.12f * std::sin(t * 3.0f), 0.80f + 0.65f * t * t, -0.2f - 0.38f * std::sin(t * 2.6f)};
        DrawCylinderEx(f.at(prev.x, prev.y, prev.z), f.at(next.x, next.y, next.z), 0.045f, 0.04f, 6, look.fur);
        prev = next;
    }
    // Arms, both reaching for the gun
    const sim::Vec3 aim = who.viewDirection();
    const sim::Vec3 grip = feet + sim::Vec3{0, who.body.height() * 0.68f, 0} + f.right * 0.3f;
    const sim::Vec3 front = grip + aim * 0.45f;
    limb(f.at(0.24f, 1.28f, 0), rl(grip), 0.07f, look.fur);
    limb(f.at(-0.24f, 1.28f, 0), rl(front - f.right * 0.02f), 0.07f, look.fur);
    DrawSphereEx(rl(grip), 0.07f, 6, 8, look.face);
    DrawSphereEx(rl(front), 0.065f, 6, 8, look.face);
    DrawCylinderEx(rl(grip), rl(grip + aim * 0.8f), 0.05f, 0.04f, 6, DARKGRAY);

    // Head: round, with big ears, a pale face and a muzzle
    const float headY = 1.64f;
    DrawSphereEx(f.at(0, headY, 0), 0.18f, 10, 12, look.fur);
    for (const float side : {-1.0f, 1.0f}) {
        DrawSphereEx(f.at(side * 0.19f, headY + 0.02f, -0.01f), 0.075f, 6, 8, look.fur);
        DrawSphereEx(f.at(side * 0.215f, headY + 0.02f, 0.01f), 0.045f, 6, 8, look.face);
    }
    DrawSphereEx(f.at(0, headY + 0.01f, 0.09f), 0.125f, 8, 10, look.face);
    DrawSphereEx(f.at(0, headY - 0.07f, 0.15f), 0.08f, 8, 10, look.face);  // muzzle
    DrawSphereEx(f.at(0, headY - 0.04f, 0.225f), 0.018f, 4, 6, Color{60, 36, 28, 255});  // nose

    // Glasses: two round lenses with thick rims, a bridge, and arms back to the ears
    for (const float side : {-1.0f, 1.0f}) {
        const Vector3 back = f.at(side * 0.07f, headY + 0.035f, 0.19f);
        const Vector3 rim = f.at(side * 0.07f, headY + 0.035f, 0.205f);
        const Vector3 lens = f.at(side * 0.07f, headY + 0.035f, 0.212f);
        DrawCylinderEx(back, rim, 0.062f, 0.062f, 14, look.frames);
        DrawCylinderEx(rim, lens, 0.048f, 0.048f, 14, Color{190, 226, 240, 255});
        DrawSphereEx(f.at(side * 0.07f, headY + 0.035f, 0.2f), 0.02f, 4, 6, BLACK);  // pupil
        DrawCylinderEx(f.at(side * 0.13f, headY + 0.04f, 0.2f), f.at(side * 0.185f, headY + 0.04f, 0.0f),
                       0.008f, 0.008f, 4, look.frames);
    }
    DrawCylinderEx(f.at(-0.012f, headY + 0.05f, 0.205f), f.at(0.012f, headY + 0.05f, 0.205f), 0.01f, 0.01f, 4,
                   look.frames);
}

void drawFighter(const sim::Fighter& f, int id, float blend, bool flash) {
    const sim::Vec3 feet = sim::lerp(f.previousPosition, f.body.position, blend);
    drawMonkey(f, id, feet, flash);
}

// The top of a ramp is two triangles; each side is one more. Every triangle is drawn
// both ways round, so it shows whichever side you look from.
void drawRamp(const sim::Ramp& r, Color fill) {
    const auto tri = [](Vector3 a, Vector3 b, Vector3 c, Color col) {
        DrawTriangle3D(a, b, c, col);
        DrawTriangle3D(a, c, b, col);
    };
    const float lo = r.min.y;
    const auto h = [&](float x, float z) { return r.surfaceAt({x, 0, z}); };
    const Vector3 a{r.min.x, h(r.min.x, r.min.z), r.min.z}, b{r.max.x, h(r.max.x, r.min.z), r.min.z};
    const Vector3 c{r.max.x, h(r.max.x, r.max.z), r.max.z}, d{r.min.x, h(r.min.x, r.max.z), r.max.z};
    tri(a, b, c, ColorBrightness(fill, 0.1f));
    tri(a, c, d, ColorBrightness(fill, 0.1f));
    for (const float x : {r.min.x, r.max.x}) {
        const Vector3 p{x, lo, r.min.z}, q{x, lo, r.max.z};
        tri(p, q, Vector3{x, h(x, r.max.z), r.max.z}, ColorBrightness(fill, -0.2f));
        tri(p, Vector3{x, h(x, r.max.z), r.max.z}, Vector3{x, h(x, r.min.z), r.min.z}, ColorBrightness(fill, -0.2f));
    }
    DrawLine3D(a, b, Color{34, 40, 50, 255});
    DrawLine3D(c, d, Color{34, 40, 50, 255});
    DrawLine3D(a, d, Color{34, 40, 50, 255});
    DrawLine3D(b, c, Color{34, 40, 50, 255});
}

struct Mark {
    sim::Vec3 position;
    float age = 0;
};

void drawWorld(const sim::World& world, float blend, const std::vector<float>& flash,
               const std::vector<Mark>& marks) {
    for (std::size_t i = 0; i < world.solids.size(); ++i) {
        const bool floor = i == 0, wall = i >= 1 && i <= 4;
        drawBox(world.solids[i],
                floor ? Color{58, 66, 78, 255} : wall ? Color{84, 96, 112, 255} : Color{122, 138, 152, 255},
                Color{34, 40, 50, 255});
    }
    for (const sim::Ramp& r : world.ramps) drawRamp(r, Color{132, 146, 160, 255});
    // Where your own shots hit the level, so you can see your spray on a wall.
    for (const Mark& m : marks) {
        const auto fade = static_cast<unsigned char>(255 * std::clamp(1 - m.age / 8, 0.0f, 1.0f));
        DrawCube(rl(m.position), 0.07f, 0.07f, 0.07f, Color{255, 214, 90, fade});
    }
    for (int i = -28; i <= 28; i += 4) {  // floor lines give a sense of speed
        const auto k = static_cast<float>(i);
        DrawLine3D({k, 0.01f, -30}, {k, 0.01f, 30}, Color{74, 84, 98, 255});
        DrawLine3D({-30, 0.01f, k}, {30, 0.01f, k}, Color{74, 84, 98, 255});
    }
    for (std::size_t i = 0; i < world.fighters.size(); ++i)
        if (static_cast<int>(i) != kPlayer && world.fighters[i].health.alive())
            drawFighter(world.fighters[i], static_cast<int>(i), blend, flash[i] > 0);
    for (const sim::Projectile& p : world.projectiles) {
        // Your own shots start at your eye, where a thin tracer would fill the screen.
        if (p.owner == kPlayer && p.travelled < 6) continue;
        const sim::Vec3 head = sim::lerp(p.previousPosition, p.position, blend);
        const sim::Vec3 tail = head - sim::normalize(p.velocity) * std::min(1.5f, p.travelled);
        DrawCylinderEx(rl(tail), rl(head), 0.01f, 0.02f, 4,
                       p.owner == kPlayer ? Color{255, 224, 130, 255} : Color{255, 120, 90, 255});
    }
}

void drawGun(const sim::Fighter& f, const Camera3D& camera, bool ads) {
    if (ads) return;  // out of the way while aiming
    const sim::Vec3 dir = f.viewDirection();
    const float yaw = f.yaw + f.recoilYaw, pitch = f.pitch + f.recoilPitch;
    const sim::Vec3 right = sim::rightFrom(yaw);
    const sim::Vec3 up = sim::forwardFrom(yaw, pitch + sim::kPi / 2);
    const float dip = (f.gun().reloadTimer > 0 || f.swapTimer > 0) ? 0.12f : 0.0f;
    const sim::Vec3 eye{camera.position.x, camera.position.y, camera.position.z};
    const sim::Vec3 grip = eye + dir * 0.35f + right * 0.2f - up * (0.17f + dip);
    DrawCylinderEx(rl(grip), rl(grip + dir * 0.45f), 0.035f, 0.03f, 8, Color{40, 44, 52, 255});
    DrawCylinderEx(rl(grip + dir * 0.45f), rl(grip + dir * 0.62f), 0.014f, 0.014f, 8, Color{20, 22, 26, 255});
    // Your own furry arms and hands
    const MonkeyLook look = lookFor(kPlayer, f.team);
    const sim::Vec3 elbow = grip - dir * 0.05f + right * 0.08f - up * 0.25f;
    DrawCylinderEx(rl(elbow), rl(grip - up * 0.02f), 0.03f, 0.024f, 8, look.fur);
    DrawSphereEx(rl(grip - up * 0.012f), 0.026f, 6, 8, look.face);
    const sim::Vec3 hold = grip + dir * 0.3f - up * 0.05f;  // under the barrel
    const sim::Vec3 elbow2 = hold - dir * 0.12f - right * 0.2f - up * 0.25f;
    DrawCylinderEx(rl(elbow2), rl(hold), 0.03f, 0.024f, 8, look.fur);
    DrawSphereEx(rl(hold), 0.03f, 6, 8, look.face);
}

void drawBar(int x, int y, int w, int h, float fraction, Color colour) {
    DrawRectangle(x, y, w, h, Color{0, 0, 0, 140});
    DrawRectangle(x, y, static_cast<int>(static_cast<float>(w) * std::clamp(fraction, 0.0f, 1.0f)), h, colour);
}

struct HudInfo {
    float hitMarker = 0, respawnIn = 0, fovy = 60;
    bool headshot = false, demo = false, ads = false, showPattern = false;
    double stepMicroseconds = 0;
};

// Where each shot of a spray lands if you don't pull against it, drawn around the
// crosshair. The next shot is the big dot. Pull your mouse the opposite way to cancel it.
void drawPattern(const sim::Fighter& f, const HudInfo& info) {
    const int w = GetScreenWidth(), h = GetScreenHeight();
    const float perRadian = static_cast<float>(h) / 2 / std::tan(sim::radians(info.fovy) / 2);
    const sim::WeaponDef& def = f.weapon();
    const auto screen = [&](int shot) {
        const sim::RecoilKick p = sim::patternPoint(def, shot);
        return Vector2{static_cast<float>(w) / 2 + sim::radians(p.yaw) * perRadian,
                       static_cast<float>(h) / 2 - sim::radians(p.pitch) * perRadian};
    };
    for (int i = 0; i < def.magazine; ++i) {
        if (i > 0) DrawLineEx(screen(i - 1), screen(i), 1.5f, Color{255, 255, 255, 90});
        const bool next = i == f.gun().burstIndex;
        DrawCircleV(screen(i), next ? 5.0f : 2.5f, next ? Color{255, 214, 90, 255} : Color{255, 255, 255, 170});
    }
}

void drawHud(const sim::Fighter& f, const HudInfo& info) {
    const int w = GetScreenWidth(), h = GetScreenHeight(), cx = w / 2, cy = h / 2;
    if (info.showPattern && f.health.alive()) drawPattern(f, info);
    const int gap = info.ads ? 3 : 9;
    for (const int s : {-1, 1}) {
        DrawRectangle(s < 0 ? cx - gap - 8 : cx + gap, cy - 1, 8, 2, RAYWHITE);
        DrawRectangle(cx - 1, s < 0 ? cy - gap - 8 : cy + gap, 2, 8, RAYWHITE);
    }
    if (info.hitMarker > 0) {
        const Color c = info.headshot ? Color{255, 210, 80, 255} : RAYWHITE;
        for (const float sx : {-1.0f, 1.0f})
            for (const float sy : {-1.0f, 1.0f}) {
                const auto x = static_cast<float>(cx), y = static_cast<float>(cy);
                DrawLineEx({x + sx * 12, y + sy * 12}, {x + sx * 20, y + sy * 20}, 2.5f, c);
            }
    }

    drawBar(30, h - 66, 260, 12, f.health.shield / f.health.maxShield, Color{90, 170, 255, 255});
    drawBar(30, h - 48, 260, 18, f.health.health / f.health.maxHealth, Color{235, 240, 245, 255});

    const bool reloading = f.gun().reloadTimer > 0;
    const std::string ammo = reloading ? "RELOADING" : TextFormat("%d / %d", f.gun().ammo, f.weapon().magazine);
    DrawText(ammo.c_str(), w - 30 - MeasureText(ammo.c_str(), 30), h - 62, 30, RAYWHITE);
    const char* name = f.weapon().name.c_str();
    DrawText(name, w - 30 - MeasureText(name, 20), h - 88, 20, Color{180, 190, 200, 255});

    const float speed = sim::length(sim::horizontal(f.body.velocity));
    const char* state = f.body.mantling ? "  MANTLE" : f.body.sliding ? "  SLIDE" : "";
    DrawText(TextFormat("%.1f m/s%s", static_cast<double>(speed), state), 30, h - 96, 20,
             *state ? Color{130, 230, 170, 255} : Color{180, 190, 200, 255});
    DrawText(TextFormat("Kills %d   Deaths %d", f.stats.kills, f.stats.deaths), 30, 24, 22, RAYWHITE);
    const char* perf = TextFormat("%d FPS   simulation %.0f us per step", GetFPS(), info.stepMicroseconds);
    DrawRectangle(w - 42 - MeasureText(perf, 16), 18, MeasureText(perf, 16) + 24, 28, Color{20, 26, 34, 150});
    DrawText(perf, w - 30 - MeasureText(perf, 16), 24, 16, RAYWHITE);
    if (!info.demo)
        DrawText("WASD move  SHIFT sprint  CTRL or C slide  SPACE jump or mantle  R reload  1/2 weapon  "
                 "P spray pattern  ESC quit", 30, 52, 16,
                 Color{35, 44, 56, 255});

    if (!f.health.alive()) {
        DrawRectangle(0, 0, w, h, Color{70, 10, 10, 120});
        const char* text = TextFormat("Respawning in %.1f", static_cast<double>(std::max(0.0f, info.respawnIn)));
        DrawText(text, cx - MeasureText(text, 36) / 2, cy - 70, 36, RAYWHITE);
    }
}

// The spawn point furthest from the closest living enemy.
sim::Vec3 safestSpawn(const sim::World& world, int team) {
    sim::Vec3 best;
    float bestDistance = -1;
    for (const sim::Vec3 spawn : sim::arenaSpawns()) {
        float closest = 1000;
        for (const sim::Fighter& f : world.fighters)
            if (f.team != team && f.health.alive())
                closest = std::min(closest, sim::length(f.body.position - spawn));
        if (closest > bestDistance) {
            bestDistance = closest;
            best = spawn;
        }
    }
    return best;
}

// Three monkeys side by side, for the README and for checking the models.
void saveShowcase(const std::string& file) {
    sim::World world(sim::makeDuelField(), 1);
    for (int i = 0; i < 3; ++i) world.addFighter(i == 0 ? 0 : 1, {static_cast<float>(i - 1) * 1.1f, 0, 0}, sim::kPi + 0.35f * static_cast<float>(1 - i));
    for (int frame = 0; frame < 3; ++frame) {
        Camera3D camera{};
        camera.position = {0.4f, 1.55f, 3.0f};
        camera.target = {0, 1.05f, 0};
        camera.up = {0, 1, 0};
        camera.fovy = 40;
        BeginDrawing();
        ClearBackground(Color{150, 176, 200, 255});
        BeginMode3D(camera);
        drawBox(world.solids[0], Color{58, 66, 78, 255}, Color{34, 40, 50, 255});
        for (int i = 0; i < 3; ++i) drawFighter(world.fighters[static_cast<std::size_t>(i)], i, 1, false);
        EndMode3D();
        EndDrawing();
    }
    Image image = LoadImageFromScreen();
    ExportImage(image, file.c_str());
    UnloadImage(image);
}

}  // namespace

int main(int argc, char** argv) {
    const Options options = parse(argc, argv);

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(1280, 720, "Apesex Legends");
    if (!options.showcase.empty()) {
        saveShowcase(options.showcase);
        CloseWindow();
        return 0;
    }
    if (!options.demo) DisableCursor();

    const std::vector<sim::Vec3> spawns = sim::arenaSpawns();
    sim::World world(sim::makeArena(), 7);
    world.ramps = sim::makeArenaRamps();
    world.addFighter(0, spawns[0], 0, 0);
    world.addFighter(1, spawns[1], sim::kPi, 0);
    world.addFighter(1, spawns[2], sim::kPi, 1);

    PlayerInput input(0);
    std::vector<sim::Bot> bots;  // bots[0] is only used by --demo
    for (std::uint64_t i = 0; i < world.fighters.size(); ++i) {
        sim::BotConfig config;
        // Enemies are easier than the default so that a new player has a chance.
        if (i != kPlayer) {
            config.reactionSeconds = 0.45f;
            config.aimError = 2.2f;
            config.recoilControl = 0.4f;
        }
        bots.emplace_back(config, 100 + i);
    }

    std::vector<sim::Command> commands(world.fighters.size());
    std::vector<float> respawnIn(world.fighters.size(), 0), flash(world.fighters.size(), 0);
    HudInfo hud;
    hud.demo = options.demo;
    hud.showPattern = options.pattern;
    std::vector<Mark> marks;
    float accumulator = 0, fov = 90;
    int frame = 0;

    while (!WindowShouldClose()) {
        const float frameTime = GetFrameTime();
        if (!options.demo) input.poll(IsMouseButtonDown(MOUSE_BUTTON_RIGHT));
        if (IsKeyPressed(KEY_P)) hud.showPattern = !hud.showPattern;

        // Fixed timestep: save up real time and spend it in equal steps, so the physics is
        // the same at 30 and 240 FPS. The cap stops a long hitch from causing a pile-up of
        // steps that makes the next frame even slower.
        accumulator += options.shotFrame > 0 ? sim::kStep : std::min(frameTime, 0.1f);
        while (accumulator >= sim::kStep) {
            accumulator -= sim::kStep;
            const auto start = std::chrono::steady_clock::now();
            for (std::size_t i = 0; i < commands.size(); ++i)
                commands[i] = (i == kPlayer && !options.demo) ? input.take()
                                                              : bots[i].think(world, static_cast<int>(i));
            world.step(commands);
            const std::chrono::duration<double, std::micro> took = std::chrono::steady_clock::now() - start;
            hud.stepMicroseconds += (took.count() - hud.stepMicroseconds) * 0.05;  // smoothed

            hud.hitMarker -= sim::kStep;
            for (Mark& m : marks) m.age += sim::kStep;
            std::erase_if(marks, [](const Mark& m) { return m.age > 8; });
            for (const sim::ImpactEvent& impact : world.impacts)
                if (impact.owner == kPlayer && marks.size() < 200) marks.push_back({impact.position});
            for (float& f : flash) f -= sim::kStep;
            for (const sim::HitEvent& hit : world.hits) {
                flash[static_cast<std::size_t>(hit.victim)] = 0.06f;
                if (hit.attacker == kPlayer) {
                    hud.hitMarker = hit.killed ? 0.35f : 0.12f;
                    hud.headshot = hit.headshot;
                }
                if (hit.killed) respawnIn[static_cast<std::size_t>(hit.victim)] = kRespawnSeconds;
            }
            for (std::size_t i = 0; i < world.fighters.size(); ++i) {
                if (world.fighters[i].health.alive()) continue;
                respawnIn[i] -= sim::kStep;
                if (respawnIn[i] > 0) continue;
                const sim::Vec3 spawn = safestSpawn(world, world.fighters[i].team);
                const float yaw = sim::yawOf(sim::Vec3{} - spawn);  // face the middle
                world.respawn(static_cast<int>(i), spawn, yaw);
                bots[i].reset();
                if (i == kPlayer) input.face(yaw);
            }
        }

        const float blend = accumulator / sim::kStep;
        const sim::Fighter& me = world.fighters[kPlayer];
        hud.ads = commands[kPlayer].ads && me.health.alive();
        hud.respawnIn = respawnIn[kPlayer];

        // Position is blended between steps, but look direction uses the newest mouse
        // reading: any delay there is felt immediately.
        const float yaw = (options.demo || !me.health.alive()) ? me.yaw : input.yaw();
        const float pitch = (options.demo || !me.health.alive()) ? me.pitch : input.pitch();
        const sim::Vec3 eye = me.body.eye() + sim::lerp(me.previousPosition, me.body.position, blend) -
                              me.body.position;
        fov += ((hud.ads ? 55.0f : 90.0f) - fov) * std::min(1.0f, 14.0f * frameTime);
        Camera3D camera{};
        camera.position = rl(eye);
        camera.target = rl(eye + sim::forwardFrom(yaw + me.recoilYaw, pitch + me.recoilPitch));
        camera.up = {0, 1, 0};
        // raylib wants the vertical angle; players think in horizontal ones.
        const float aspect = static_cast<float>(GetScreenWidth()) / static_cast<float>(std::max(1, GetScreenHeight()));
        camera.fovy = 2 * std::atan(std::tan(sim::radians(fov) / 2) / aspect) * RAD2DEG;
        hud.fovy = camera.fovy;

        BeginDrawing();
        ClearBackground(Color{150, 176, 200, 255});
        BeginMode3D(camera);
        drawWorld(world, blend, flash, marks);
        if (me.health.alive()) drawGun(me, camera, hud.ads);
        EndMode3D();
        drawHud(me, hud);
        EndDrawing();

        if (options.shotFrame > 0 && ++frame >= options.shotFrame) {
            Image image = LoadImageFromScreen();
            ExportImage(image, options.shotFile.c_str());
            UnloadImage(image);
            break;
        }
    }
    CloseWindow();
}
