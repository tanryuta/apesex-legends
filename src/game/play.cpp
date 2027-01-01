#include "play.hpp"

#include <algorithm>
#include <chrono>

#include "debug.hpp"
#include "game_audio.hpp"
#include "hud.hpp"
#include "input.hpp"
#include "menu.hpp"
#include "pictures.hpp"
#include "ui.hpp"

namespace {

// What the use key would do where the player stands, or nothing.
std::string promptFor(const Session& session, const Settings& settings) {
    const sim::World& w = session.world();
    const sim::Body& b = session.fighter(kPlayer).body;
    const std::string use = std::string("[") + keyName(settings.key(Action::Use)) + "] ";
    // A teammate's banana comes before doors, as it does in the rules.
    if (const int near = w.bananaInReach(kPlayer); near >= 0 && w.carrying(kPlayer) < 0) {
        const std::string who = fighterName(w.fallen[static_cast<std::size_t>(near)].owner);
        if (!session.fighter(kPlayer).weapon().melee)
            return std::string("[") + keyName(settings.key(Action::Melee)) + "] Take out your banana to pick up " + who;
        return "Hold " + use + "Pick up " + who;
    }
    if (b.rope >= 0)
        return std::string(keyName(settings.key(Action::Jump))) + " jump off    " + keyName(settings.key(Action::Slide)) + " let go";
    // Search and destroy: planting and defusing.
    if (const sim::Match* m = session.match(); m && m->demolition() && m->phase == sim::Phase::Live) {
        const sim::Charge& c = m->charge;
        const bool working = c.worker == kPlayer;
        if (c.state == sim::Charge::State::Carried && c.carrier == kPlayer && m->siteAt(b.position) >= 0)
            return working ? "Planting: keep still" : "Hold " + use + "Plant the charge";
        const sim::Fighter& me = session.fighter(kPlayer);
        if (c.state == sim::Charge::State::Planted && me.team != m->attackers() &&
            sim::length(sim::horizontal(c.position - b.position)) <= m->config.demolition.defuseReach)
            return working ? "Defusing: keep still" : "Hold " + use + "Defuse the charge";
    }
    if (const int door = w.doorInReach(kPlayer); door >= 0)
        return use + (w.doors[static_cast<std::size_t>(door)].open ? "Close door" : "Open door") +
               (session.fighter(kPlayer).weapon().melee ? "    Click to smash it" : "");
    const sim::Vec3 chest = b.position + sim::Vec3{0, w.tuning.ropeHang, 0};
    for (const sim::Rope& r : w.ropes)
        if (sim::length(r.at(r.nearest(chest)) - chest) < w.tuning.ropeReach) return use + "Grab rope";
    return "";
}

// Whose eyes to look through: your own, or a living teammate's while you are out. First you see
// what became of you. Clicking goes straight on, and then to the next teammate.
class Spectator {
public:
    int viewer(const Session& session) {
        const int me = session.me();
        if (session.fighter(me).health.alive() || !session.match()) return watched_ = me;
        const sim::Fallen* banana = session.world().fallenOf(me);
        const bool clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if (watched_ == me && banana && banana->age < kOwnBananaSeconds && !(clicked && banana->age > 0.3f)) return me;
        if (!session.fighter(watched_).health.alive() || clicked)
            for (int k = 1; k <= session.fighters(); ++k) {
                const int next = (watched_ + k) % session.fighters();
                const sim::Fighter& f = session.fighter(next);
                if (f.team != session.fighter(me).team || !f.health.alive()) continue;
                watched_ = next;
                break;
            }
        return session.fighter(watched_).health.alive() ? watched_ : me;
    }

private:
    static constexpr float kOwnBananaSeconds = 2.2f;
    int watched_ = 0;
};

// The pause screen: resume, settings, or leave.
class PauseMenu {
public:
    enum class Choice { Stay, Resume, Leave };
    void open() {
        list_.reset();
        settings_.reset();
        inSettings_ = false;
        fresh_ = true;
    }
    Choice run(Settings& s) {
        DrawRectangleRec({0, 0, ui::width(), ui::height()}, Color{8, 12, 18, 170});
        menuTitle(inSettings_ ? settings_.title() : "PAUSED");
        if (fresh_) {  // the Esc that opened this must not also close it
            fresh_ = false;
            return Choice::Stay;
        }
        if (inSettings_) {
            if (settings_.run(s)) inSettings_ = false;
            return Choice::Stay;
        }
        const MenuResult r = list_.run({{"Resume"}, {"Settings"}, {"Main menu"}}, 240);
        if (r.pressed == 1) inSettings_ = true;
        return r.back || r.pressed == 0 ? Choice::Resume : r.pressed == 2 ? Choice::Leave : Choice::Stay;
    }

private:
    MenuList list_;
    SettingsPages settings_;
    bool inSettings_ = false, fresh_ = false;
};

}  // namespace

bool play(Stage& stage, const Options& options) {
    Settings& settings = stage.settings;
    Session session(options);
    Feedback feedback;
    GameAudio audio(stage.sounds);
    CameraRig rig(settings.fov);
    PlayerInput input(settings, session.spawnYaw());
    input.face(session.spawnYaw(), session.spawnPitch());
    Spectator spectator;
    PauseMenu pause;
    Timing timing;
    stage.scene.loadLevel(session);
    feedback.looks.resize(static_cast<std::size_t>(session.fighters()));
    input.holdAim = options.ads;

    const bool watching = session.watching(), picture = options.shotFrame > 0;
    const bool hasLoadout = session.match() && !watching;
    bool paused = false, choosing = false, leave = false, hadFocus = false, debug = false, pattern = options.pattern;
    float accumulator = 0, seconds = 0, noticeAge = 99;
    int frame = 0, lastViewer = -1;
    float sinceCut = 99;  // seconds since the view jumped to someone else

    // The mouse belongs to the camera, unless a menu is open.
    const auto updateCursor = [&] {
        input.release();
        input.menuOpen = choosing;
        if (paused || choosing || watching) EnableCursor();
        else DisableCursor();
    };
    const auto openLoadout = [&](bool open) {
        choosing = open;
        updateCursor();
    };
    const auto opensByItself = [&] { return hasLoadout && options.loadoutMenu && !session.freeRoam(); };
    openLoadout(opensByItself());

    while (!WindowShouldClose() && !leave) {
        const float frameTime = GetFrameTime();

        // ---- Keys that aren't part of playing ----
        const bool lostFocus = hadFocus && !IsWindowFocused();
        hadFocus = IsWindowFocused();
        const bool escape = IsKeyPressed(KEY_ESCAPE);
        if (watching) {
            leave = escape;
        } else if (!paused) {
            if (escape && choosing) {
                openLoadout(false);
            } else if (escape || lostFocus) {  // nobody should shoot you while you are in another window
                paused = true;
                pause.open();
                updateCursor();
            }
        }
        if (hasLoadout && !paused) {
            const bool canChoose = session.match()->canChoose(kPlayer);
            if (canChoose && settings.key(Action::Loadout) > 0 && IsKeyPressed(settings.key(Action::Loadout))) openLoadout(!choosing);
            if (choosing && !canChoose) openLoadout(false);
        }
        if (!paused) {
            if (IsKeyPressed(KEY_P)) pattern = !pattern;
            if (IsKeyPressed(KEY_H)) settings.help = !settings.help;
            if (IsKeyPressed(KEY_F3)) debug = !debug;
            if (IsKeyPressed(KEY_RIGHT_BRACKET) || IsKeyPressed(KEY_LEFT_BRACKET)) {
                settings.sensitivity *= IsKeyPressed(KEY_RIGHT_BRACKET) ? 1.1f : 1 / 1.1f;
                settings = clamped(settings);
                noticeAge = 0;
            }
        }
        noticeAge += frameTime;
        stage.sounds.effectsVolume = settings.effectsVolume;
        stage.sounds.interfaceVolume = settings.interfaceVolume;
        if (session.match() && session.match()->phase == sim::Phase::MatchOver && !paused && IsKeyPressed(KEY_ENTER)) {
            session.restart();
            input.face(session.spawnYaw(), session.spawnPitch());
            feedback = {};
            audio.reset();
            openLoadout(opensByItself());
        }

        // ---- The simulation ----
        // Fixed timestep: save up real time and spend it in equal steps, so the physics is the
        // same at 30 and 240 FPS. The cap stops a long hitch from piling up steps.
        const float elapsed = paused ? 0.0f : picture ? sim::kStep : std::min(frameTime, 0.1f);
        seconds += elapsed;
        accumulator += elapsed;
        if (!watching && !paused) input.poll(input.aiming(session.fighter(kPlayer)) ? viewmodel::sightOf(session.fighter(kPlayer).activeGun).zoom : 1);
        while (accumulator >= sim::kStep) {
            accumulator -= sim::kStep;
            const auto start = std::chrono::steady_clock::now();
            session.step(watching ? sim::Command{} : input.take(session.fighter(kPlayer)));
            const std::chrono::duration<double, std::micro> took = std::chrono::steady_clock::now() - start;
            timing.stepMicroseconds += (took.count() - timing.stepMicroseconds) * 0.05;
            timing.worstMicroseconds = std::max(took.count(), timing.worstMicroseconds * 0.99);
            feedback.update(session);
            audio.update(session, feedback);
            if (session.roundStarted() && !watching) {
                input.face(session.spawnYaw(), session.spawnPitch());
                if (opensByItself()) openLoadout(true);
            }
            if (session.revived() && !watching) {
                input.release();
                input.face(session.spawnYaw(), session.spawnPitch());
            }
        }
        const float blend = accumulator / sim::kStep;

        // ---- The camera ----
        const int viewer = spectator.viewer(session);
        const sim::Fighter& seen = session.fighter(viewer);
        const bool own = viewer == kPlayer && !watching && seen.health.alive();
        sinceCut = viewer != lastViewer && lastViewer >= 0 ? 0 : sinceCut + elapsed;
        if (viewer != lastViewer) rig.reset();
        lastViewer = viewer;
        sim::View view = sim::blend(seen.before, seen.view(), blend);
        if (own) {
            // Your own look direction uses the newest mouse reading: any delay there is felt
            // immediately. Everything else is blended between the last two steps.
            view.yaw = input.yaw();
            view.pitch = input.pitch();
        }
        rig.update({&seen, view, own ? input.aiming(seen) : session.isAiming(viewer) && !seen.weapon().melee, settings.fov, elapsed, &session.world().ropes});

        // ---- Drawing ----
        const sim::Fallen* out = session.match() ? session.world().fallenOf(viewer) : nullptr;
        const Camera3D camera = out               ? rig.fallen(session.world(), *out, sim::lerp(out->before, out->position, blend))
                                : options.chase ? rig.chase(session.world())
                                                : rig.firstPerson();
        BeginDrawing();
        ClearBackground(kHorizon);
        stage.scene.drawWorld(session, feedback, camera, blend, seconds, options.chase ? -1 : viewer);
        if (!options.chase && seen.health.alive() && !rig.scoped()) stage.scene.drawHands(session, feedback, rig, camera, viewer);

        ui::begin();
        // Jumping to another pair of eyes opens out of black, which is easier to follow than a cut.
        if (sinceCut < 0.25f) DrawRectangleRec({0, 0, ui::width(), ui::height()}, ui::fade(BLACK, 1 - sinceCut / 0.25f));
        HudFrame hud;
        hud.viewer = viewer;
        hud.rig = &rig;
        hud.camera = camera;
        hud.prompt = own && !choosing ? promptFor(session, settings) : "";
        hud.showPattern = pattern;
        hud.scoreboard = IsKeyDown(KEY_TAB) && !paused;
        hud.choosing = choosing && !paused;
        if (!paused) drawHud(session, feedback, stage.scene, settings, hud);
        if (hud.choosing)
            if (const int gun = drawLoadoutMenu(session, stage.scene, settings, options.hover); gun >= 0) input.choose(gun);
        if (noticeAge < 1.5f)
            ui::label(TextFormat("Mouse speed %.2f", static_cast<double>(settings.sensitivity)), ui::width() / 2, 460, 22);
        if (debug && !paused) drawDebug(session, viewer, timing);
        if (paused) {
            const PauseMenu::Choice choice = pause.run(settings);
            if (choice == PauseMenu::Choice::Resume) {
                paused = false;
                updateCursor();
            }
            leave = choice == PauseMenu::Choice::Leave;
        }
        ui::end();
        EndDrawing();

        if (picture && ++frame >= options.shotFrame) {
            savePicture(options.shotFile);
            break;
        }
    }
    stage.scene.unloadLevel();
    EnableCursor();
    return leave;
}

bool mainMenu(Stage& stage, Options& options) {
    Options backdrop;
    setMode(backdrop, Options::Mode::Watch);
    backdrop.seed = options.seed;
    Session session(backdrop);
    Feedback feedback;
    MenuList list;
    SettingsPages settings;
    ModePicker modes;
    stage.scene.loadLevel(session);
    feedback.looks.resize(static_cast<std::size_t>(session.fighters()));
    const bool picture = options.shotFrame > 0;
    bool inSettings = false, start = false, quit = false;
    int picking = -1;  // choosing a mode for this Options::Mode, or -1
    float accumulator = 0, seconds = 0;
    int frame = 0;
    EnableCursor();

    while (!WindowShouldClose() && !start && !quit) {
        const float elapsed = picture ? sim::kStep : std::min(GetFrameTime(), 0.1f);
        seconds += elapsed;
        accumulator += elapsed;
        while (accumulator >= sim::kStep) {
            accumulator -= sim::kStep;
            session.step({});
            feedback.update(session);
            if (session.match()->phase == sim::Phase::MatchOver) session.restart();
        }

        Camera3D camera{};
        const float turn = seconds * 0.06f + 0.6f;
        camera.position = {std::sin(turn) * 30, 15, std::cos(turn) * 24};
        camera.target = {0, 3, 0};
        camera.up = {0, 1, 0};
        camera.fovy = 50;
        BeginDrawing();
        ClearBackground(kHorizon);
        stage.scene.drawWorld(session, feedback, camera, accumulator / sim::kStep, seconds, -1, 0.002f);

        ui::begin();
        // Darker on the left, where the menu is, fading out over the match behind it.
        const int w = static_cast<int>(ui::width()) + 1, h = static_cast<int>(ui::height());
        DrawRectangleGradientH(0, 0, w * 3 / 5, h, Color{8, 12, 18, 225}, Color{8, 12, 18, 40});
        DrawRectangleRec({ui::width() * 0.6f, 0, ui::width() * 0.4f + 1, ui::height()}, Color{8, 12, 18, 40});
        static const Options::Mode kinds[] = {Options::Mode::Match, Options::Mode::FreeRoam, Options::Mode::Practice, Options::Mode::Watch};
        if (picking >= 0) {
            menuTitle(picking == static_cast<int>(Options::Mode::Watch) ? "Watch a mode" : "Choose a mode");
            const ModePicker::Result r = modes.run(200);
            if (r.chosen >= 0) {
                setMode(options, static_cast<Options::Mode>(picking));
                setGameMode(options, static_cast<sim::GameMode>(r.chosen));
                start = true;
            }
            if (r.back) picking = -1;
        } else if (inSettings) {
            menuTitle(settings.title());
            if (settings.run(stage.settings)) inSettings = false;
        } else {
            menuTitle("APEx ARENA");
            ui::caps("3v3 arena shooter", menuLeft(), 150, 18, ui::kDim);
            enum { Play, FreeRoam, Practice, Watch, SettingsRow, Quit };
            const MenuResult r = list.run({{"Play 3v3"}, {"Free roam"}, {"Practice yard"}, {"Watch the bots"}, {"Settings"}, {"Quit"}}, 220);
            // Playing and watching ask which mode first; the yard and free roam have their own rules.
            if (r.pressed == Play || r.pressed == Watch) {
                picking = static_cast<int>(kinds[r.pressed]);
                modes.reset();
            } else if (r.pressed == FreeRoam || r.pressed == Practice) {
                setMode(options, kinds[r.pressed]);
                start = true;
            }
            if (r.pressed == SettingsRow) inSettings = true;
            quit = r.pressed == Quit;
        }
        ui::text("Arrow keys or mouse to choose, Enter to select, Esc to go back", menuLeft(), 676, 20, ui::kDim);
        ui::end();
        EndDrawing();
        if (picture && ++frame >= options.shotFrame) {
            savePicture(options.shotFile);
            quit = true;
        }
    }
    stage.scene.unloadLevel();
    return start;
}
