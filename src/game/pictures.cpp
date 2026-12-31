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
        floor.draw(s.kit, world, 0);
        for (int i = 0; i < 3; ++i) {
            const sim::Fighter& f = world.fighters[static_cast<std::size_t>(i)];
            floor.drawShadow(s.kit, world, f.body.position);
            models::drawMonkey(s.kit, models::lookFor(i, f.team), poseOf(f, f.view(), {}));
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
