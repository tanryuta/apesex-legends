#include "pictures.hpp"

#include <functional>

#include "../sim/arena.hpp"
#include "ui.hpp"

namespace {

// Draws a few frames, so everything has loaded, and saves the last one.
void shoot(const std::string& file, const std::function<void()>& draw) {
    for (int frame = 0; frame < 3; ++frame) {
        BeginDrawing();
        draw();
        EndDrawing();
    }
    savePicture(file);
}

Camera3D lookingAt(sim::Vec3 from, sim::Vec3 at, float fov) {
    Camera3D c{};
    c.position = gfx::rl(from);
    c.target = gfx::rl(at);
    c.up = {0, 1, 0};
    c.fovy = fov;
    return c;
}

}  // namespace

void savePicture(const std::string& file) {
    Image image = LoadImageFromScreen();
    ExportImage(image, file.c_str());
    UnloadImage(image);
}

void saveCharacters(Scene& s, const std::string& file) {
    sim::World world(sim::makeDuelField(), 1);
    const float yaws[] = {sim::kPi + 0.5f, sim::kPi + 0.1f, sim::kPi - 0.45f};
    for (int i = 0; i < 3; ++i) {
        world.addFighter(i == 1 ? 1 : 0, {static_cast<float>(i - 1) * 1.15f, 0, 0}, yaws[i], i);
        world.fighters.back().sinceEquip = 1000;  // standing ready, not drawing
    }
    LevelView floor;
    floor.build(s.kit, world.solids, {sim::Surface::Ground}, {0}, {}, false);
    const sim::Vec3 eye{0.5f, 1.6f, 3.1f};
    shoot(file, [&] {
        BeginMode3D(lookingAt(eye, {0, 1.15f, 0}, 38));
        s.kit.sky(eye);
        s.kit.begin(eye, kHorizon, 0.004f);
        floor.draw(s.kit, world);
        for (int i = 0; i < 3; ++i) {
            const sim::Fighter& f = world.fighters[static_cast<std::size_t>(i)];
            floor.drawShadow(s.kit, world, f.body.position);
            models::drawMonkey(s.kit, models::lookFor(i, f.team, 0), poseOf(f, f.view(), {}));
        }
        EndMode3D();
    });
    floor.unload();
}

void saveWeapons(Scene& s, const std::string& file) {
    const sim::Vec3 eye{0, 0, 4};
    shoot(file, [&] {
        ClearBackground(Color{62, 72, 86, 255});
        BeginMode3D(lookingAt(eye, {0, 0, 0}, 30));
        s.kit.begin(eye, kHorizon, 0);
        for (int gun = 0; gun < sim::kWeaponCount; ++gun) {
            const auto row = static_cast<float>(gun % 4);
            const float x = gun < 4 ? -1.15f : 0.75f, y = 0.72f - 0.5f * row;
            models::drawGun(s.kit, gun, {x, y, 0}, {1, 0, 0}, {0, 1, 0});
        }
        EndMode3D();
        ui::begin();
        for (int gun = 0; gun < sim::kWeaponCount; ++gun)
            ui::text(sim::weaponAt(gun).name, ui::width() * (gun < 4 ? 0.05f : 0.56f), 60 + 172 * static_cast<float>(gun % 4), 28);
        ui::end();
    });
}

void saveOverview(Scene& s, const std::string& file) {
    Options options;
    setMode(options, Options::Mode::FreeRoam);
    const Session session(options);
    Feedback feedback;
    feedback.looks.resize(static_cast<std::size_t>(session.fighters()));
    s.loadLevel(session);
    shoot(file, [&] { s.drawWorld(session, feedback, lookingAt({-26, 26, 30}, {1, 1.5f, 0}, 40), 1, 0, -1, 0.002f); });
    s.unloadLevel();
}

void saveVines(Scene& s, const std::string& file) {
    const sim::ArenaMap map = sim::makeBananaworks();
    sim::World world = map.makeWorld(1);
    const sim::Rope& rope = map.ropes[0];
    world.addFighter(1, {rope.a.x, 0.01f, rope.a.z + 0.7f}, 0, sim::kSmg);                 // red, about to climb
    world.addFighter(0, {rope.a.x + 2.0f, 0.01f, rope.a.z + 1.5f}, -2.2f, sim::kCarbine);  // green, at the foot
    for (sim::Fighter& f : world.fighters) f.sinceEquip = 1000;
    std::vector<sim::Command> commands(2);
    commands[0].use = true;
    for (int step = 0; step < 26; ++step) {  // grab it and climb for a moment, turning to look out
        commands[0].yaw = std::min(2.6f, 0.12f * static_cast<float>(step));
        commands[1].yaw = -2.2f;
        commands[1].pitch = 0.35f;
        world.step(commands);
        commands[0].use = false;
    }
    LevelView level;
    level.build(s.kit, map.solids, map.surfaces, map.tints, map.ramps, true);
    const sim::Vec3 eye{0.6f, 2.2f, 13.2f};
    shoot(file, [&] {
        BeginMode3D(lookingAt(eye, {-2.3f, 3.1f, 7.6f}, 42));
        s.kit.sky(eye);
        s.kit.begin(eye, kHorizon, 0.004f);
        level.draw(s.kit, world, eye);
        for (std::size_t i = 0; i < world.fighters.size(); ++i) {
            const sim::Fighter& f = world.fighters[i];
            models::Pose p = poseOf(f, f.view(), {});
            holdRope(p, world, f, f.body.eye());
            level.drawShadow(s.kit, world, f.body.position);
            models::drawMonkey(s.kit, models::lookFor(static_cast<int>(i), f.team, 0), p);
        }
        EndMode3D();
    });
    level.unload();
}
