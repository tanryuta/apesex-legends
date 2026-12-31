// The playable game. This file reads input and draws. All rules live in src/sim.
//
//   apesex_legends                      the main menu
//   apesex_legends --play               straight into a 3v3 Arena match on Bananaworks
//   apesex_legends --practice           the old open arena, free for all with respawns
//   apesex_legends --demo               bots play every slot; the camera rides with one of them
//   apesex_legends --watch N            in a demo, ride with fighter N (0 to 5)
//   apesex_legends --chase N            in a demo, follow fighter N from behind
//   apesex_legends --seed S             a different match
//   apesex_legends --bots easy          easy, normal or hard bots
//   apesex_legends --shot F N           save a picture to file F after N frames, then quit
//   apesex_legends --overview F         save a picture of the whole map to F
//   apesex_legends --showcase F         save a close-up of the characters to F
//   apesex_legends --guns F             save a close-up of the two guns to F
//   apesex_legends --gun N              start holding weapon N: 0 to 2 guns, 3 Longshot, 4 banana
//   apesex_legends --ads                hold aim, for pictures of the sights
//   apesex_legends --pattern            start with the spray pattern overlay on (P toggles)
//   apesex_legends --sounds DIR         write every sound effect to DIR as a WAV file, then quit
#include <raylib.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../sim/arena.hpp"
#include "../sim/match.hpp"
#include "level.hpp"
#include "menu.hpp"
#include "models.hpp"
#include "sound.hpp"

// One OpenGL call that raylib doesn't wrap: clearing only the depth buffer, so your own arms
// and gun draw over the world even when you stand against a wall.
#ifdef _WIN32
extern "C" __declspec(dllimport) void __stdcall glClear(unsigned int mask);
#else
extern "C" void glClear(unsigned int mask);
#endif

namespace {

constexpr unsigned int kDepthBufferBit = 0x00000100;
constexpr int kPlayer = 0;
const Color kSky{164, 196, 224, 255};

using sim::Vec3;

// --freeroam: Bananaworks with no bots and no clock. The other five stand still as targets,
// so you can learn the routes and the movement tech, and try the guns on someone.
bool gFreeRoam = false;

struct Options {
    bool menu = false, difficultySet = false;
    bool demo = false, practice = false, pattern = false, chase = false, freeRoam = false;
    int watch = 0;
    std::uint64_t seed = 7;
    sim::MatchConfig config;
    std::string showcase, guns, overview, shotFile;
    int shotFrame = 0;
    int gun = -1;  // --gun: start holding this weapon
    bool ads = false;       // --ads: hold aim
    std::vector<int> buys;  // --buy: bought for you at the start (for pictures and testing)
    int banner = 0;         // --banner: show a kill banner with this many bananas (for pictures)
    bool buyMenu = true;    // --nobuy: don't open the buy menu by itself
    int page = 0;           // --page: start paused on 1 the settings or 2 the controls (for pictures)
};

void setDifficulty(sim::MatchConfig& c, int difficulty) {
    const sim::MatchConfig normal;
    c.botAimError = difficulty == 0 ? 2.6f : difficulty == 2 ? 0.9f : normal.botAimError;
    c.botReaction = difficulty == 0 ? 0.5f : difficulty == 2 ? 0.22f : normal.botReaction;
}

void setFreeRoam(Options& o) {
    o.freeRoam = true;
    o.config.roundSeconds = o.config.zoneOpensAt = 1e6f;
    o.config.roundsToWin = 99;
    o.config.countdownSeconds = 1;
    o.config.freeBuy = o.config.buyAnytime = true;  // try every gun, any time
}

Options parse(int argc, char** argv) {
    Options o;
    o.menu = argc == 1;
    for (int i = 1; i < argc; ++i) {
        const auto is = [&](const char* s) { return !std::strcmp(argv[i], s); };
        const bool more = i + 1 < argc;
        if (is("--demo")) o.demo = true;
        if (is("--practice")) o.practice = true;
        if (is("--menu")) o.menu = true;
        if (is("--freeroam")) setFreeRoam(o);
        if (is("--pattern")) o.pattern = true;
        if (is("--watch") && more) {
            o.demo = true;
            o.watch = std::atoi(argv[++i]);
        }
        if (is("--chase") && more) {
            o.demo = o.chase = true;
            o.watch = std::atoi(argv[++i]);
        }
        if (is("--seed") && more) o.seed = std::strtoull(argv[++i], nullptr, 10);
        if (is("--bots") && more) {
            const std::string level = argv[++i];
            setDifficulty(o.config, level == "easy" ? 0 : level == "hard" ? 2 : 1);
            o.difficultySet = true;
        }
        if (is("--showcase") && more) o.showcase = argv[++i];
        if (is("--guns") && more) o.guns = argv[++i];
        if (is("--gun") && more) o.gun = std::clamp(std::atoi(argv[++i]), 0, sim::kWeaponSlots - 1);
        if (is("--ads")) o.ads = true;
        if (is("--buy") && more) o.buys.push_back(std::clamp(std::atoi(argv[++i]), 0, sim::kWeaponSlots - 1));
        if (is("--credits") && more) o.config.startCredits = std::atoi(argv[++i]);
        if (is("--banner") && more) o.banner = std::clamp(std::atoi(argv[++i]), 1, 3);
        if (is("--nobuy")) o.buyMenu = false;
        if (is("--page") && more) o.page = std::clamp(std::atoi(argv[++i]), 0, 2);
        if (is("--overview") && more) o.overview = argv[++i];
        if (is("--shot") && i + 2 < argc) {
            o.shotFile = argv[i + 1];
            o.shotFrame = std::atoi(argv[i + 2]);
            i += 2;
        }
    }
    return o;
}

const char* nameOf(int fighter, bool player) {
    static const char* names[] = {"Bonzo", "Kiki", "Mochi", "Pippin", "Taro", "Zuzu"};
    return player ? "You" : names[fighter % 6];
}

// Turns keyboard and mouse into a Command, using the keys from the settings.
class PlayerInput {
public:
    explicit PlayerInput(float yaw) : yaw_(yaw) {}

    // Call once per drawn frame.
    // Dividing by the zoom keeps the world moving past the sight at the same speed on screen
    // whatever you are looking through.
    void poll(float zoom) {
        const float sensitivity = 0.0022f / zoom * scale;
        const Vector2 mouse = GetMouseDelta();
        yaw_ = sim::wrapAngle(yaw_ + mouse.x * sensitivity);
        pitch_ = std::clamp(pitch_ - mouse.y * sensitivity, sim::radians(-89), sim::radians(89));
        // On a fast monitor many frames have no simulation step. A key that was only
        // "just pressed" during one of those would be lost, so remember it until used.
        reload_ |= pressed(Action::Reload);
        const float wheel = GetMouseWheelMove();
        jumpTapped_ |= wheel < 0;    // wheel down jumps, as many players bind it for hops
        forwardTapped_ |= wheel > 0; // wheel up taps forward, for tap strafing
        if (pressed(Action::Primary)) select_ = kMain;
        if (pressed(Action::Secondary)) select_ = kSecondary;
        if (pressed(Action::Melee)) select_ = sim::kBanana;
        if (pressed(Action::Longshot)) select_ = sim::kLongshot;
        if (pressed(Action::LastWeapon)) select_ = kSwapBack;
    }

    static constexpr int kSwapBack = 99, kMain = 98, kSecondary = 97;

    // Call once per simulation step.
    sim::Command take(const sim::Fighter& me) {
        sim::Command c;
        c.yaw = yaw_;
        c.pitch = pitch_;
        // A wheel notch is held for one step and let go the next, so each notch is a press.
        const bool wheelForward = forwardTapped_ && !forwardWasTapped_;
        forwardWasTapped_ = wheelForward;
        forwardTapped_ = false;
        const bool wheelJump = jumpTapped_ && !jumpWasTapped_;
        jumpWasTapped_ = wheelJump;
        jumpTapped_ = false;
        c.forward = static_cast<float>(down(Action::Forward) || wheelForward) - static_cast<float>(down(Action::Back));
        c.strafe = static_cast<float>(down(Action::Right)) - static_cast<float>(down(Action::Left));
        c.jump = down(Action::Jump) || wheelJump;
        c.crouch = down(Action::Slide);
        c.sprint = down(Action::Sprint);
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) holdFire = false;
        c.fire = IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !holdFire && !menuOpen;
        c.ads = aiming(me) && !menuOpen;
        c.use = down(Action::Use);
        c.reload = std::exchange(reload_, false);
        const int pick = std::exchange(select_, -1);
        c.selectWeapon = pick == kMain ? me.loadout.main : pick == kSecondary ? me.loadout.secondary
                       : pick == kSwapBack ? (me.owns(me.lastGun) && me.lastGun != me.activeGun ? me.lastGun : me.bestGun())
                                           : pick;
        c.buy = std::exchange(buy_, -1);
        return c;
    }

    // There is nothing to look down on a banana.
    bool aiming(const sim::Fighter& me) const {
        return (holdAim || IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) && me.activeGun != sim::kBanana;
    }
    bool holdAim = false;  // --ads

    void face(float yaw) {
        yaw_ = yaw;
        pitch_ = 0;
    }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float scale = 1;  // mouse sensitivity, changed with [ and ]
    bool holdFire = false;  // the click that closed a menu must not also fire the gun
    bool menuOpen = false;  // the buy menu has the mouse
    const Settings* settings = nullptr;
    void pick(int gun) { select_ = gun; }
    void buy(int gun) { buy_ = gun; }

private:
    int key(Action a) const { return settings ? settings->key(a) : defaultKeys()[static_cast<std::size_t>(a)]; }
    bool down(Action a) const { return key(a) > 0 && IsKeyDown(key(a)); }
    bool pressed(Action a) const { return key(a) > 0 && IsKeyPressed(key(a)); }

    float yaw_, pitch_ = 0;
    bool reload_ = false, jumpTapped_ = false, jumpWasTapped_ = false, forwardTapped_ = false,
         forwardWasTapped_ = false;
    int select_ = -1, buy_ = -1;
};

// What the renderer remembers about each fighter between frames.
struct Look {
    float walkPhase = 0, flash = 0, lower = 0;
};

struct Mark {
    Vec3 position;
    float age = 0;
};

// A number that floats up from where your shot landed, and a spark where any shot hit.
struct Floater {
    Vec3 position;
    float damage = 0, age = 0;
    bool headshot = false;
};

const char* techName(sim::Tech t) {
    switch (t) {
    case sim::Tech::SlideHop: return "SLIDE HOP";
    case sim::Tech::TapStrafe: return "TAP STRAFE";
    case sim::Tech::WallBounce: return "WALL BOUNCE";
    case sim::Tech::MantleJump: return "MANTLE JUMP";
    case sim::Tech::RopeJump: return "ROPE JUMP";
    default: return "";
    }
}

struct Scene {
    gfx::Kit kit;
    LevelView level;
    Sounds sound;
    // A white picture of each weapon, drawn once at start, for the inventory and buy menu.
    std::array<RenderTexture2D, sim::kWeaponCount> icons{};
    bool iconsReady = false;
};

void makeIcons(Scene& s) {
    // Where the middle of each weapon is from its grip, and how wide a view takes it all
    // in (the long ones by length, the pistols by height), in metres.
    struct Framing {
        float x, y, span;
    };
    static const Framing framing[] = {{0.165f, -0.04f, 1.15f}, {0.05f, -0.03f, 0.8f}, {0.1f, -0.03f, 1.04f},
                                      {0.3f, -0.02f, 1.52f},   {0.08f, -0.03f, 0.56f}, {0.14f, -0.03f, 0.56f},
                                      {0.105f, -0.015f, 0.66f}, {0.07f, 0.12f, 0.75f}};
    for (int gun = 0; gun < sim::kWeaponCount; ++gun) {
        RenderTexture2D& t = s.icons[static_cast<std::size_t>(gun)];
        t = LoadRenderTexture(300, 112);
        const Framing& fr = framing[gun];
        const float span = fr.span;
        BeginTextureMode(t);
        ClearBackground(BLANK);
        Camera3D camera{};
        camera.projection = CAMERA_ORTHOGRAPHIC;
        camera.fovy = span * 112.0f / 300.0f;  // an orthographic view's height, in metres
        const Vec3 centre{fr.x, fr.y, 0};
        camera.position = gfx::rl(centre + Vec3{0, 0, 3});
        camera.target = gfx::rl(centre);
        camera.up = {0, 1, 0};
        BeginMode3D(camera);
        s.kit.begin(centre + Vec3{0.6f, 0.8f, 3}, BLANK, 0.0f);
        models::drawGun(s.kit, gun, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 0, true);
        EndMode3D();
        EndTextureMode();
    }
    s.iconsReady = true;
}

void unloadIcons(Scene& s) {
    if (!s.iconsReady) return;
    for (RenderTexture2D& t : s.icons) UnloadRenderTexture(t);
    s.iconsReady = false;
}

// Draws a weapon's picture into `box`, keeping its shape.
void drawIcon(const Scene& s, int gun, Rectangle box, Color tint) {
    if (!s.iconsReady || gun < 0 || gun >= sim::kWeaponCount) return;
    const Texture2D& t = s.icons[static_cast<std::size_t>(gun)].texture;
    const float scale = std::min(box.width / static_cast<float>(t.width), box.height / static_cast<float>(t.height));
    const float w = static_cast<float>(t.width) * scale, h = static_cast<float>(t.height) * scale;
    // Render textures come out upside down, hence the negative height.
    DrawTexturePro(t, {0, 0, static_cast<float>(t.width), -static_cast<float>(t.height)},
                   {box.x + (box.width - w) / 2, box.y + (box.height - h) / 2, w, h}, {0, 0}, 0, tint);
}

// What the hands are doing: drawing, racking the pump, or swinging. `delay` is how long the
// old weapon takes to drop out of view first, which only the player holding it sees.
viewmodel::Hold holdOf(const sim::Fighter& f, float delay = 0) {
    if (f.activeGun == sim::kBanana && f.sinceSwing < 0.5f) return viewmodel::swingHold(f.sinceSwing, f.swings % 2 == 0);
    viewmodel::Hold h;
    // Shooting cuts the flourish short: the rules let you fire before it ends.
    if (f.gun().sinceShot > f.sinceEquip) h = viewmodel::equipHold(f.activeGun, f.sinceEquip - delay);
    if (f.activeGun == 2 && f.gun().reloadTimer <= 0) h.pump = std::max(h.pump, viewmodel::pumpAfterShot(f.gun().sinceShot));
    return h;
}

models::Pose poseOf(const sim::Fighter& f, Vec3 feet, const Look& look) {
    models::Pose p;
    p.feet = feet;
    p.yaw = f.yaw + f.recoilYaw;
    p.pitch = f.pitch + f.recoilPitch;
    p.height = f.body.height();
    p.walkPhase = look.walkPhase;
    p.walkAmount = std::clamp(sim::length(sim::horizontal(f.body.velocity)) / 7.0f, 0.0f, 1.0f);
    p.sliding = f.body.sliding;
    p.airborne = !f.body.grounded && !f.body.mantling;
    p.onRope = f.body.rope >= 0;
    p.gun = f.activeGun;
    p.kick = std::clamp(1 - f.gun().sinceShot / 0.08f, 0.0f, 1.0f);
    p.lower = std::max(look.lower, 1 - std::clamp(f.sinceEquip / 0.35f, 0.0f, 1.0f));
    p.hold = holdOf(f);
    if (f.activeGun == sim::kBanana) p.lower = -1.2f * std::clamp(1 - f.sinceSwing / 0.3f, 0.0f, 1.0f);
    p.flash = look.flash > 0;
    return p;
}

void drawShots(Scene& s, const sim::World& world, float blend, int viewer, const std::vector<Mark>& marks) {
    for (const sim::Projectile& p : world.projectiles) {
        if (p.owner == viewer && p.travelled < 6) continue;  // your own shots start at your eye
        const Vec3 head = sim::lerp(p.previousPosition, p.position, blend);
        const Vec3 tail = head - sim::normalize(p.velocity) * std::min(1.6f, p.travelled);
        const Color c = world.fighters[static_cast<std::size_t>(p.owner)].team == 0 ? Color{150, 200, 255, 255}
                                                                                  : Color{255, 170, 110, 255};
        s.kit.rod(tail, head, 0.012f, c, {0, 0, 1, 0});
    }
    for (const Mark& m : marks) {
        const auto fade = static_cast<unsigned char>(255 * std::clamp(1 - m.age / 8, 0.0f, 1.0f));
        s.kit.box(m.position - Vec3{0.035f, 0.035f, 0.035f}, m.position + Vec3{0.035f, 0.035f, 0.035f},
                  Color{255, 214, 90, fade}, {0, 0, 1, 0});
    }
}

// ---- HUD ---------------------------------------------------------------------------

void text(const char* t, int x, int y, int size, Color c, bool centred = false, bool shadow = true) {
    const int w = MeasureText(t, size);
    const int px = centred ? x - w / 2 : x;
    if (shadow) DrawText(t, px + 2, y + 2, size, Color{0, 0, 0, 120});
    DrawText(t, px, y, size, c);
}

void bar(int x, int y, int w, int h, float fraction, Color colour) {
    DrawRectangle(x, y, w, h, Color{0, 0, 0, 140});
    DrawRectangle(x, y, static_cast<int>(static_cast<float>(w) * std::clamp(fraction, 0.0f, 1.0f)), h, colour);
}

void drawPattern(const sim::Fighter& f, float fovy) {
    const int w = GetScreenWidth(), h = GetScreenHeight();
    const float perRadian = static_cast<float>(h) / 2 / std::tan(sim::radians(fovy) / 2);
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

struct Hud {
    float hitMarker = 0, fovy = 60, techAge = 99;
    float shownHealth = sim::kMaxHealth;  // trails the real health, to show what a hit took
    float bannerAge = 99;                  // seconds since your last kill
    int bannerKills = 0;                   // your kills this round, for the banner
    std::string bannerVictim;
    bool buyOpen = false;
    bool scoped = false;  // looking through the Longshot's scope
    bool sighted = false; // looking along a gun's own sight, so no crosshair is needed
    float clear = 1;      // 0 to 1: how far the scope has opened up after coming to the eye
    bool headshot = false, ads = false, showPattern = false, help = true;
    double stepMicroseconds = 0;
    std::string tech, prompt;
};

const Color kGold{255, 214, 90, 255};
const Color kPanel{10, 14, 20, 150};

// Bottom left: your health as a number and a bar. What a hit just took shows in red for a
// moment, and a soft green pulse shows when you are healing.
void drawHealth(const sim::Fighter& f, const Hud& hud) {
    const int h = GetScreenHeight();
    const int x = 24, y = h - 88, barW = 300;
    const float hp = std::max(0.0f, f.health.health), fraction = hp / f.health.maxHealth;
    DrawRectangle(x - 8, y - 8, barW + 16, 72, kPanel);
    const Color tone = fraction < 0.3f ? Color{255, 96, 86, 255} : fraction < 0.6f ? Color{255, 196, 92, 255} : RAYWHITE;
    text(TextFormat("%d", static_cast<int>(std::ceil(hp))), x, y - 2, 40, tone);
    text("HP", x + MeasureText(TextFormat("%d", static_cast<int>(std::ceil(hp))), 40) + 8, y + 14, 18,
         Color{200, 206, 214, 255});
    const float speed = sim::length(sim::horizontal(f.body.velocity));
    const char* pace = TextFormat("%.1f m/s", static_cast<double>(speed));
    text(pace, x + barW - MeasureText(pace, 16), y + 18, 16, speed > 9 ? Color{130, 230, 170, 255} : Color{190, 196, 204, 255});
    const int by = y + 42;
    DrawRectangle(x, by, barW, 14, Color{0, 0, 0, 150});
    const int filled = static_cast<int>(static_cast<float>(barW) * fraction);
    const int was = static_cast<int>(static_cast<float>(barW) * std::clamp(hud.shownHealth / f.health.maxHealth, 0.0f, 1.0f));
    if (was > filled) DrawRectangle(x + filled, by, was - filled, 14, Color{230, 70, 60, 220});
    DrawRectangle(x, by, filled, 14, tone);
    const bool healing = f.health.alive() && f.health.sinceDamage >= sim::kRegenDelay && fraction < 1;
    if (healing) {
        const auto a = static_cast<unsigned char>(110 + 80 * std::sin(static_cast<float>(GetTime()) * 6));
        DrawRectangle(x + filled - 3, by - 2, 6, 18, Color{130, 230, 170, a});
        text("+", x + filled + 6, by - 8, 22, Color{130, 230, 170, a}, false, false);
    }
    // A notch every 50, so a hit can be read at a glance.
    for (int k = 1; k < 3; ++k) DrawRectangle(x + barW * k / 3 - 1, by, 2, 14, Color{0, 0, 0, 120});
}

// Bottom right: the inventory. Primary, secondary and melee, the one in hand lit up, with
// its ammo above. The Longshot joins on top while you carry it.
void drawInventory(const Scene& scene, const sim::Fighter& f, const Settings& settings) {
    const int w = GetScreenWidth(), h = GetScreenHeight();
    struct Row {
        int gun;
        Action key;
        const char* empty;
    };
    std::vector<Row> rows = {{f.loadout.main, Action::Primary, "No primary"},
                             {f.loadout.secondary, Action::Secondary, "No secondary"},
                             {sim::kBanana, Action::Melee, ""}};
    if (f.carryingLongshot) rows.insert(rows.begin(), Row{sim::kLongshot, Action::Longshot, ""});
    constexpr int kRowH = 50, kW = 290;
    const int x = w - kW - 20;
    int y = h - 20 - kRowH * static_cast<int>(rows.size());

    // Ammo for the gun in hand.
    const sim::WeaponDef& held = f.weapon();
    if (f.activeGun != sim::kBanana) {
        const bool reloading = f.gun().reloadTimer > 0;
        const char* ammo = reloading ? "RELOADING" : TextFormat("%d", f.gun().ammo);
        const char* mag = TextFormat("/ %d", held.magazine);
        const int ammoSize = reloading ? 26 : 44;
        const int magW = reloading ? 0 : MeasureText(mag, 22) + 8;
        const Color c = !reloading && f.gun().ammo <= held.magazine / 4 ? Color{255, 150, 110, 255} : RAYWHITE;
        text(ammo, x + kW - magW - MeasureText(ammo, ammoSize), y - ammoSize - 8, ammoSize, c);
        if (!reloading) text(mag, x + kW - magW + 8, y - 30, 22, Color{190, 196, 204, 255});
    }

    for (const Row& r : rows) {
        const bool active = r.gun >= 0 && r.gun == f.activeGun;
        DrawRectangle(x, y, kW, kRowH - 4, active ? Color{24, 30, 40, 210} : Color{10, 14, 20, 120});
        if (active) DrawRectangle(x, y, 4, kRowH - 4, r.gun == sim::kLongshot ? kGold : kGold);
        const unsigned char a = active ? 255 : 150;
        DrawText(keyName(settings.key(r.key)), x + 10, y + 4, 14, Color{170, 176, 186, a});
        if (r.gun < 0) {
            DrawText(r.empty, x + 34, y + 15, 18, Color{140, 146, 156, 170});
        } else {
            drawIcon(scene, r.gun, {static_cast<float>(x + 26), static_cast<float>(y + 3), 118, kRowH - 10},
                     Color{255, 255, 255, a});
            const char* name = sim::weaponAt(r.gun).name.c_str();
            DrawText(name, x + kW - 12 - MeasureText(name, 18), y + 15, 18,
                     r.gun == sim::kLongshot ? Color{255, 214, 90, a} : Color{236, 240, 244, a});
        }
        y += kRowH;
    }
}

void drawSelf(const sim::Fighter& f, const Hud& hud, const Scene& scene, const Settings& settings) {
    const int w = GetScreenWidth(), h = GetScreenHeight(), cx = w / 2, cy = h / 2;
    if (hud.showPattern && f.health.alive() && f.activeGun != sim::kBanana) drawPattern(f, hud.fovy);
    if (hud.scoped) {
        // The scope: a round window, darker towards its rim, black outside it.
        const float r = static_cast<float>(h) * 0.46f;
        const Vector2 c{static_cast<float>(cx), static_cast<float>(cy)};
        DrawRing(c, r - 1, static_cast<float>(w), 0, 360, 96, BLACK);
        for (int i = 0; i < 12; ++i)
            DrawRing(c, r - 6.0f * static_cast<float>(12 - i), r, 0, 360, 96, Color{0, 0, 0, 16});
        DrawRing(c, r - 3, r, 0, 360, 96, Color{60, 50, 26, 255});
        // Thick posts from the edge, fine lines to the middle, marks along them, a red point.
        const int ri = static_cast<int>(r), inner = ri * 45 / 100;
        for (const int s : {-1, 1}) {
            DrawRectangle(s < 0 ? cx - ri : cx + inner, cy - 2, ri - inner, 4, BLACK);
            DrawLine(cx + s * 5, cy, cx + s * inner, cy, BLACK);
            for (int i = 1; i <= 4; ++i) DrawRectangle(cx + s * inner * i / 5, cy - 4, 1, 9, BLACK);
        }
        DrawRectangle(cx - 2, cy + inner, 4, ri - inner, BLACK);
        DrawLine(cx, cy + 5, cx, cy + inner, BLACK);
        DrawLine(cx, cy - 5, cx, cy - inner, BLACK);
        for (int i = 1; i <= 4; ++i) DrawRectangle(cx - 4, cy + inner * i / 5, 9, 1, BLACK);
        DrawCircle(cx, cy, 2.5f, Color{235, 40, 30, 255});
        text("3x", cx + ri * 55 / 100, cy + ri * 62 / 100, 20, Color{20, 20, 20, 220}, true, false);
        if (hud.clear < 1) DrawCircleV(c, r, Color{0, 0, 0, static_cast<unsigned char>(255 * (1 - hud.clear))});
    }
    const float speed = sim::length(sim::horizontal(f.body.velocity));
    const int gap = 8 + static_cast<int>(std::min(8.0f, speed));
    for (const int s : {-1, 1}) {
        if (hud.scoped || hud.sighted) break;  // the sight is the crosshair
        DrawRectangle(s < 0 ? cx - gap - 8 : cx + gap, cy - 1, 8, 2, RAYWHITE);
        DrawRectangle(cx - 1, s < 0 ? cy - gap - 8 : cy + gap, 2, 8, RAYWHITE);
    }
    if (!hud.scoped && !hud.sighted) DrawRectangle(cx - 1, cy - 1, 2, 2, RAYWHITE);
    if (hud.hitMarker > 0) {
        const Color c = hud.headshot ? Color{255, 210, 80, 255} : RAYWHITE;
        for (const float sx : {-1.0f, 1.0f})
            for (const float sy : {-1.0f, 1.0f}) {
                const auto x = static_cast<float>(cx), y = static_cast<float>(cy);
                DrawLineEx({x + sx * 12, y + sy * 12}, {x + sx * 20, y + sy * 20}, 2.5f, c);
            }
    }

    if (hud.techAge < 1.1f) {
        const auto a = static_cast<unsigned char>(255 * std::clamp(1.3f - hud.techAge, 0.0f, 1.0f));
        const int size = 30 + static_cast<int>(50 * std::max(0.0f, 0.15f - hud.techAge));
        text(hud.tech.c_str(), cx, cy + 70, size, Color{150, 240, 180, a}, true);
    }
    drawHealth(f, hud);
    drawInventory(scene, f, settings);

    if (!hud.prompt.empty()) text(hud.prompt.c_str(), cx, cy + 40, 22, RAYWHITE, true);
}

void drawScoreboard(const sim::Match& m, int myTeam) {
    const int cx = GetScreenWidth() / 2;
    DrawRectangle(cx - 200, 12, 400, 62, Color{10, 14, 20, 150});
    for (int team = 0; team < 2; ++team) {
        const Color c = models::teamColour(team);
        const int side = team == 0 ? -1 : 1;
        text(TextFormat("%d", m.score[static_cast<std::size_t>(team)]), cx + side * 125, 18, 40, c, true);
        text(team == myTeam ? "YOU" : "THEM", cx + side * 172, 24, 14, c, true);
        // A pip for each fighter: filled while alive.
        for (int k = 0; k < m.config.teamSize; ++k) {
            const sim::Fighter& f = m.world.fighters[static_cast<std::size_t>(team * m.config.teamSize + k)];
            const int x = cx + side * (84 - k * 15) - 5;
            if (f.health.alive()) DrawRectangle(x, 58, 10, 8, c);
            else DrawRectangleLines(x, 58, 10, 8, c);
        }
    }
    const float left =
        m.phase == sim::Phase::Live ? std::max(0.0f, m.config.roundSeconds - m.roundClock) : m.config.roundSeconds;
    const int secs = static_cast<int>(std::ceil(left));
    if (gFreeRoam) {
        text("FREE ROAM", cx, 22, 24, RAYWHITE, true);
        return;
    }
    text(TextFormat("%d:%02d", secs / 60, secs % 60), cx, 18, 30, left < 10 ? Color{255, 120, 100, 255} : RAYWHITE, true);
    text(TextFormat("ROUND %d", m.round), cx, 52, 14, Color{190, 196, 204, 255}, true);

    // The zone: when it opens, and who is taking it.
    if (m.phase != sim::Phase::Live) return;
    if (m.zoneOpen()) {
        const int holder = m.zoneHolder();
        const char* status = holder == 2 ? "ZONE CONTESTED" : holder < 0 ? "ZONE OPEN: hold the upper floor"
                           : holder == myTeam ? "HOLDING THE ZONE" : "THEY HOLD THE ZONE";
        text(status, cx, 82, 18, holder == 2 ? Color{255, 110, 100, 255} : RAYWHITE, true);
        for (int team = 0; team < 2; ++team)
            bar(team == 0 ? cx - 152 : cx + 2, 104, 150, 8, m.capture[static_cast<std::size_t>(team)] / m.config.captureSeconds,
                models::teamColour(team));
    } else {
        const int z = static_cast<int>(std::ceil(m.config.zoneOpensAt - m.roundClock));
        text(TextFormat("Zone opens in %d", z), cx, 82, 16, Color{214, 220, 228, 230}, true);
    }
}

void drawFeed(const sim::Match& m, int player) {
    const int w = GetScreenWidth();
    int y = 54, shown = 0;
    for (auto it = m.feed.rbegin(); it != m.feed.rend() && shown < 5; ++it, ++shown) {
        if (m.matchTime - it->time > 7) break;
        const char* a = nameOf(it->attacker, it->attacker == player);
        if (it->victim < 0) {  // a Longshot pickup
            const char* took = "  took the Longshot";
            const int aw = MeasureText(a, 18), tw = MeasureText(took, 18);
            const int x = w - 24 - aw - tw;
            DrawRectangle(x - 8, y - 4, aw + tw + 16, 26, Color{10, 14, 20, 140});
            text(a, x, y, 18, models::teamColour(m.teamOf(it->attacker)), false, false);
            text(took, x + aw, y, 18, Color{255, 214, 90, 255}, false, false);
            y += 30;
            continue;
        }
        const char* v = nameOf(it->victim, it->victim == player);
        const std::string mid = std::string("  ") + sim::weaponAt(it->gun).name +
                                (it->headshot ? " (head)  " : "  ");
        const int aw = MeasureText(a, 18), mw = MeasureText(mid.c_str(), 18), vw = MeasureText(v, 18);
        int x = w - 24 - aw - mw - vw;
        DrawRectangle(x - 8, y - 4, aw + mw + vw + 16, 26, Color{10, 14, 20, 140});
        text(a, x, y, 18, models::teamColour(m.teamOf(it->attacker)), false, false);
        text(mid.c_str(), x += aw, y, 18, it->headshot ? Color{255, 210, 80, 255} : Color{200, 206, 214, 255}, false,
             false);
        text(v, x += mw, y, 18, models::teamColour(m.teamOf(it->victim)), false, false);
        y += 30;
    }
}

// Under the zone line: where the Longshot is.
void drawLongshotStatus(const sim::Match& m, int player) {
    if (m.phase != sim::Phase::Live || gFreeRoam) return;
    const int cx = GetScreenWidth() / 2, y = m.zoneOpen() ? 122 : 104;
    const Color gold{255, 214, 90, 255};
    if (m.longshot == sim::Match::Longshot::Waiting) {
        const int n = static_cast<int>(std::ceil(m.config.longshotAt - m.roundClock));
        text(TextFormat("Longshot on the roof in %d", n), cx, y, 16, gold, true);
    } else if (m.longshot == sim::Match::Longshot::Ready) {
        text("LONGSHOT ON THE ROOF", cx, y, 18, gold, true);
    } else if (m.longshotTakenBy >= 0) {
        const sim::Fighter& f = m.world.fighters[static_cast<std::size_t>(m.longshotTakenBy)];
        if (!f.carryingLongshot || !f.health.alive()) return;
        const bool mine = m.longshotTakenBy == player;
        text(mine ? "You have the Longshot: 4 rounds, aim down sights" : TextFormat("%s has the Longshot", nameOf(m.longshotTakenBy, false)),
             cx, y, 16, models::teamColour(f.team), true);
    }
}

void drawBanner(const sim::Match& m, int myTeam, bool shopping) {
    const int w = GetScreenWidth(), h = GetScreenHeight(), cx = w / 2;
    if (m.phase == sim::Phase::Countdown) {
        if (shopping) return;  // the buy menu shows the time itself
        const int n = static_cast<int>(std::ceil(m.config.countdownSeconds - m.phaseTime));
        if (gFreeRoam) {
            text("FREE ROAM", cx, h / 2 - 150, 54, RAYWHITE, true);
            text("Nobody fights back. Learn the routes, practise the tech, try the guns on the dummies.", cx,
                 h / 2 - 90, 20, Color{226, 232, 240, 255}, true);
            return;
        }
        // The buy phase. The big number moves out of the way of the buy menu.
        text(TextFormat("ROUND %d   BUY PHASE  %d", m.round, n), cx, 128, 30, RAYWHITE, true);
        text(TextFormat("First to %d. The zone on the upper floor opens at 0:%02d.", m.config.roundsToWin,
                        static_cast<int>(m.config.zoneOpensAt)),
             cx, 164, 18, Color{226, 232, 240, 255}, true);
        return;
    }
    if (m.phase != sim::Phase::RoundOver && m.phase != sim::Phase::MatchOver) return;
    const bool over = m.phase == sim::Phase::MatchOver;
    const bool won = over ? m.score[static_cast<std::size_t>(myTeam)] > m.score[static_cast<std::size_t>(1 - myTeam)]
                          : m.lastWinner == myTeam;
    const char* head = over ? (won ? "VICTORY" : "DEFEAT") : m.lastWinner < 0 ? "ROUND DRAWN" : won ? "ROUND WON"
                                                                                                   : "ROUND LOST";
    const Color c = over ? (won ? Color{255, 214, 90, 255} : Color{230, 120, 110, 255})
                  : m.lastWinner < 0 ? RAYWHITE : models::teamColour(m.lastWinner);
    DrawRectangle(0, h / 2 - 160, w, 124, Color{10, 14, 20, 140});
    text(head, cx, h / 2 - 150, 58, c, true);
    const char* why = m.lastEnd == sim::RoundEnd::Elimination ? "Team eliminated"
                    : m.lastEnd == sim::RoundEnd::Zone        ? "Zone captured"
                    : m.lastEnd == sim::RoundEnd::Time        ? "Out of time: the team with more health left wins"
                                                              : "Nobody left standing";
    text(over ? TextFormat("%d - %d     Press ENTER to play again", m.score[static_cast<std::size_t>(myTeam)],
                           m.score[static_cast<std::size_t>(1 - myTeam)])
              : why,
         cx, h / 2 - 84, 22, RAYWHITE, true);
}

// ---- Kill banner -----------------------------------------------------------------------

// A monkey face in a ring, with a banana for each of your kills this round round it: left,
// top, right. It pops in on a kill and fades after a couple of seconds.
void drawKillBanner(const Hud& hud) {
    if (hud.bannerKills <= 0 || hud.bannerAge > 2.6f) return;
    const float t = hud.bannerAge;
    const float pop = t < 0.12f ? 1.35f - 2.9f * t : 1.0f;     // overshoots, then settles
    const float fade = std::clamp((2.6f - t) / 0.5f, 0.0f, 1.0f);
    const auto A = [&](int a) { return static_cast<unsigned char>(static_cast<float>(a) * fade); };
    const float cx = static_cast<float>(GetScreenWidth()) / 2, cy = static_cast<float>(GetScreenHeight()) * 0.7f;
    const float S = pop;  // scale
    const Vector2 c{cx, cy};

    // The badge: a dark disc with a gold rim.
    DrawCircleV(c, 58 * S, Color{14, 18, 26, A(200)});
    DrawRing(c, 54 * S, 59 * S, 0, 360, 64, Color{255, 214, 90, A(255)});

    // The monkey: ears, head, a pale face, eyes behind round glasses, a nose and a smile.
    const Color fur{124, 80, 48, A(255)}, skin{234, 198, 160, A(255)}, dark{40, 26, 22, A(255)};
    for (const float side : {-1.0f, 1.0f}) {
        DrawCircleV({cx + side * 30 * S, cy - 4 * S}, 12 * S, fur);
        DrawCircleV({cx + side * 30 * S, cy - 4 * S}, 7 * S, skin);
    }
    DrawCircleV({cx, cy - 2 * S}, 28 * S, fur);
    for (const float side : {-1.0f, 1.0f}) DrawCircleV({cx + side * 10 * S, cy - 7 * S}, 11 * S, skin);
    DrawEllipse(static_cast<int>(cx), static_cast<int>(cy + 10 * S), 17 * S, 12 * S, skin);
    for (const float side : {-1.0f, 1.0f}) {
        DrawCircleV({cx + side * 10 * S, cy - 7 * S}, 3.2f * S, dark);
        DrawRing({cx + side * 10 * S, cy - 7 * S}, 8 * S, 10.5f * S, 0, 360, 32, Color{26, 26, 30, A(255)});
    }
    DrawLineEx({cx - 2 * S, cy - 7 * S}, {cx + 2 * S, cy - 7 * S}, 2.5f * S, Color{26, 26, 30, A(255)});
    for (const float side : {-1.0f, 1.0f}) DrawCircleV({cx + side * 3 * S, cy + 6 * S}, 1.8f * S, dark);
    DrawRing({cx, cy + 9 * S}, 6 * S, 8 * S, 20, 160, 16, dark);  // the smile

    // Bananas: curved arcs that follow the rim, with brown tips. The newest one pops in.
    static const float slots[] = {180, 270, 360};  // left, top, right (raylib angles run clockwise)
    for (int k = 0; k < std::min(hud.bannerKills, 3); ++k) {
        const bool fresh = k == hud.bannerKills - 1;
        const float grow = fresh ? std::clamp(t / 0.18f, 0.0f, 1.0f) : 1.0f;
        const float r = (75 + (fresh ? 14 * (1 - grow) : 0)) * S;
        const float mid = slots[k], half = 24 * grow;
        DrawRing(c, r - 7 * S, r + 7 * S, mid - half, mid + half, 24, Color{246, 206, 62, A(255)});
        DrawRing(c, r - 9 * S, r + 9 * S, mid - half * 0.55f, mid + half * 0.55f, 16, Color{246, 206, 62, A(255)});  // fatter middle
        DrawRing(c, r - 9 * S, r - 4 * S, mid - half * 0.8f, mid + half * 0.8f, 20, Color{220, 172, 40, A(255)});  // shade
        for (const float end : {mid - half, mid + half}) {
            const float rad = end * DEG2RAD;
            DrawCircleV({cx + std::cos(rad) * r, cy + std::sin(rad) * r}, 4.5f * S, Color{92, 66, 32, A(255)});
        }
        if (fresh && t < 0.25f) {  // a flash where it lands
            const float rad = mid * DEG2RAD;
            DrawCircleV({cx + std::cos(rad) * r, cy + std::sin(rad) * r}, 22 * (0.25f - t) / 0.25f * S,
                        Color{255, 250, 220, A(180)});
        }
    }

    const char* head = hud.bannerKills >= 3 ? "CLEAN SWEEP" : hud.bannerKills == 2 ? "DOUBLE" : "TAKEDOWN";
    text(head, static_cast<int>(cx), static_cast<int>(cy + 90), 26, Color{255, 214, 90, A(255)}, true);
    text(hud.bannerVictim.c_str(), static_cast<int>(cx), static_cast<int>(cy + 120), 18, Color{236, 240, 244, A(230)}, true);
}

// ---- Buy menu ------------------------------------------------------------------------

// What each weapon is for, in a line.
const char* blurb(int gun) {
    switch (gun) {
    case sim::kCarbine: return "Steady at any range. 8 body shots.";
    case sim::kSmg: return "Fast and light. Best up close.";
    case sim::kScattergun: return "Pump shotgun. 2 blasts point blank.";
    case sim::kPeashooter: return "Free sidearm. 3 headshots.";
    case sim::kSawnOff: return "2 wide blasts, then a long reload.";
    case sim::kHandCannon: return "1 headshot kills. Stand still to aim.";
    default: return "";
    }
}

// Two columns of cards. Click one to buy it; click what you just bought to sell it back.
// Returns the weapon clicked, or -1.
int drawBuyMenu(const Scene& scene, const sim::Match& m, int me, const Settings& settings) {
    const int w = GetScreenWidth(), h = GetScreenHeight();
    constexpr int kCardW = 330, kCardH = 112, kGap = 14;
    const int panelW = 2 * kCardW + 3 * kGap + 20, panelH = 3 * (kCardH + kGap) + 120;
    const int px = (w - panelW) / 2, py = std::max(70, (h - panelH) / 2 - 20);
    DrawRectangle(px, py, panelW, panelH, Color{8, 12, 18, 215});
    DrawRectangleLines(px, py, panelW, panelH, Color{255, 214, 90, 120});
    text("BUY", px + 24, py + 16, 32, kGold);
    const int money = m.credits[static_cast<std::size_t>(me)];
    const char* cash = TextFormat("$%d", money);
    text(cash, px + panelW - 24 - MeasureText(cash, 32), py + 16, 32, Color{130, 230, 170, 255});
    const int left = static_cast<int>(std::ceil(m.config.countdownSeconds - m.phaseTime));
    if (m.phase == sim::Phase::Countdown)
        text(TextFormat("%d s left", std::max(0, left)), px + panelW / 2, py + 24, 20, RAYWHITE, true);

    const sim::Fighter& f = m.world.fighters[static_cast<std::size_t>(me)];
    const Vector2 mouse = GetMousePosition();
    int clicked = -1;
    const int columns[2][3] = {{sim::kSmg, sim::kScattergun, sim::kCarbine}, {sim::kPeashooter, sim::kSawnOff, sim::kHandCannon}};
    for (int col = 0; col < 2; ++col) {
        const int cx = px + kGap + 10 + col * (kCardW + kGap);
        text(col == 0 ? "PRIMARY" : "SECONDARY", cx, py + 66, 18, Color{190, 196, 204, 255});
        for (int row = 0; row < 3; ++row) {
            const int gun = columns[col][row];
            const sim::WeaponDef& def = sim::weaponAt(gun);
            const Rectangle card{static_cast<float>(cx), static_cast<float>(py + 92 + row * (kCardH + kGap)), kCardW, kCardH};
            const bool owned = col == 0 ? f.loadout.main == gun : f.loadout.secondary == gun;
            const int cost = m.netCost(me, gun);
            const bool sellable = owned && m.boughtThisPhase(me, gun);
            const bool affordable = !owned && cost >= 0 && cost <= money;
            const bool hover = CheckCollisionPointRec(mouse, card);
            Color back{22, 28, 38, 230};
            if (owned) back = Color{34, 62, 46, 235};
            if (hover && (affordable || sellable)) back = Color{58, 52, 26, 240};
            DrawRectangleRec(card, back);
            if (owned) DrawRectangleLinesEx(card, 2, Color{130, 230, 170, 255});
            else if (hover && affordable) DrawRectangleLinesEx(card, 2, kGold);
            const unsigned char a = owned || affordable ? 255 : 110;
            drawIcon(scene, gun, {card.x + 10, card.y + 8, 150, 64}, Color{255, 255, 255, a});
            DrawText(def.name.c_str(), static_cast<int>(card.x) + 170, static_cast<int>(card.y) + 14, 22,
                     Color{240, 244, 248, a});
            const char* price = owned ? (sellable ? "OWNED - click to sell" : "OWNED") : def.price == 0 ? "FREE"
                                                                                        : TextFormat("$%d", def.price);
            DrawText(price, static_cast<int>(card.x) + 170, static_cast<int>(card.y) + 44, 18,
                     owned ? Color{130, 230, 170, 255} : affordable ? kGold : Color{200, 110, 100, 255});
            DrawText(blurb(gun), static_cast<int>(card.x) + 12, static_cast<int>(card.y) + 82, 16, Color{190, 196, 204, a});
            if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && (affordable || sellable)) clicked = gun;
        }
    }
    const char* hint = TextFormat("%s or ESC to close. Melee is always with you.", keyName(settings.key(Action::BuyMenu)));
    text(hint, px + panelW / 2, py + panelH - 26, 16, Color{170, 176, 186, 255}, true);
    return clicked;
}

void drawHelp(const Settings& st) {
    const auto k = [&](Action a) { return keyName(st.key(a)); };
    const std::string first = std::string(k(Action::Forward)) + k(Action::Left) + k(Action::Back) + k(Action::Right) +
                              " move   " + k(Action::Sprint) + " sprint   " + k(Action::Slide) + " slide   " +
                              k(Action::Jump) + " or wheel down jump   " + k(Action::Use) + " doors and ropes   " +
                              k(Action::Reload) + " reload   " + k(Action::BuyMenu) + " buy";
    const char* lines[] = {
        first.c_str(),
        "Air strafe: hold left or right and turn the mouse the same way.   Tap strafe: tap forward (or wheel up) in the air and turn.",
        "Wall bounce: jump just after you hit a wall, or let go of forward and jump as a mantle starts.   Mantle jump: jump at the top.",
        "P spray pattern   H hide this   ESC menu, settings and controls",
    };
    int y = GetScreenHeight() - 330;
    for (const char* l : lines) {
        text(l, 30, y, 15, Color{240, 244, 248, 230});
        y += 20;
    }
}

// ---- Pictures for the README --------------------------------------------------------

void savePicture(const std::string& file) {
    Image image = LoadImageFromScreen();
    ExportImage(image, file.c_str());
    UnloadImage(image);
}

void saveShowcase(Scene& s, const std::string& file) {
    sim::World world(sim::makeDuelField(), 1);
    const float yaws[] = {sim::kPi + 0.5f, sim::kPi + 0.1f, sim::kPi - 0.45f};
    for (int i = 0; i < 3; ++i)
        world.addFighter(i == 1 ? 1 : 0, {static_cast<float>(i - 1) * 1.15f, 0, 0}, yaws[i], i == 1 ? 1 : 0);
    LevelView floor;
    floor.build(s.kit, world.solids, {sim::Surface::Ground}, {0}, {}, false);
    const Vec3 eye{0.5f, 1.6f, 3.1f};
    for (int frame = 0; frame < 3; ++frame) {
        Camera3D camera{};
        camera.position = gfx::rl(eye);
        camera.target = {0, 1.15f, 0};
        camera.up = {0, 1, 0};
        camera.fovy = 38;
        BeginDrawing();
        ClearBackground(kSky);
        BeginMode3D(camera);
        s.kit.begin(eye, kSky, 0.0f);
        floor.draw(s.kit, world, 0);
        for (int i = 0; i < 3; ++i) {
            sim::Fighter& f = world.fighters[static_cast<std::size_t>(i)];
            f.sinceEquip = 1000;  // standing ready, not drawing
            models::Pose p = poseOf(f, f.body.position, Look{});
            p.pitch = -0.05f;
            floor.drawShadow(s.kit, world, p.feet);
            models::drawMonkey(s.kit, models::lookFor(i, f.team), p);
        }
        EndMode3D();
        EndDrawing();
    }
    savePicture(file);
    floor.unload();
}

void saveGuns(Scene& s, const std::string& file) {
    // The primaries and the Longshot on the left, the sidearms and the club on the right.
    const Vec3 eye{0.55f, -0.12f, 2.6f};
    struct Place {
        int gun;
        Vec3 grip;
        const char* label;
    };
    const Place places[] = {
        {sim::kCarbine, {-0.4f, 0.42f, 0}, "Carbine: 28 rounds in a banana magazine"},
        {sim::kSmg, {-0.35f, 0.08f, 0}, "SMG: suppressed, folding stock, 27 rounds"},
        {sim::kScattergun, {-0.4f, -0.26f, 0}, "Scattergun: coconut pump, 5 shells"},
        {sim::kLongshot, {-0.5f, -0.6f, 0}, "Longshot: the roof's power weapon, 4 rounds"},
        {sim::kPeashooter, {1.05f, 0.42f, 0}, "Peashooter: free sidearm, 12 rounds"},
        {sim::kSawnOff, {1.05f, 0.12f, 0}, "Sawn-Off: two wide blasts"},
        {sim::kHandCannon, {1.05f, -0.2f, 0}, "Hand Cannon: one headshot kills"},
        {sim::kBanana, {1.05f, -0.74f, 0}, "Banana: melee, on a finger ring"},
    };
    Camera3D camera{};
    for (int frame = 0; frame < 3; ++frame) {
        camera.position = gfx::rl(eye);
        camera.target = gfx::rl(eye - Vec3{0, 0.04f, 2.6f});
        camera.up = {0, 1, 0};
        camera.fovy = 40;
        BeginDrawing();
        ClearBackground(Color{62, 72, 86, 255});
        BeginMode3D(camera);
        s.kit.begin(eye, kSky, 0.0f);
        for (const Place& p : places) models::drawGun(s.kit, p.gun, p.grip, {1, 0, 0}, {0, 1, 0});
        EndMode3D();
        for (const Place& p : places) {
            const Vector2 at = GetWorldToScreen(gfx::rl(p.grip + Vec3{-0.35f, p.gun == sim::kBanana ? 0.3f : 0.17f, 0}), camera);
            text(p.label, static_cast<int>(at.x), static_cast<int>(at.y), 18, RAYWHITE);
        }
        EndDrawing();
    }
    savePicture(file);
}

// ---- The game ------------------------------------------------------------------------

// Runs one game until the player leaves it. Returns true to go to the main menu, or false
// to quit.
bool play(Scene& scene, const Options& options, Settings& settings) {
    gFreeRoam = options.freeRoam;
    const bool overview = !options.overview.empty();
    const bool watching = options.demo || overview;
    const bool fixedSteps = options.shotFrame > 0 || overview;  // pictures come out the same every run
    if (!watching) DisableCursor();
    bool paused = false, toMenu = false, inSettings = false, inControls = false, hadFocus = false;
    MenuList pauseList;
    ControlsPage controls;
    float sensitivityToast = 99;

    // The arena, or the old practice yard.
    const sim::ArenaMap map = sim::makeBananaworks();
    std::shared_ptr<const sim::NavGraph> nav;
    std::unique_ptr<sim::Match> match;
    std::unique_ptr<sim::World> practice;
    std::vector<sim::Bot> practiceBots;
    std::uint64_t seed = options.seed;
    const auto newMatch = [&] {
        std::vector<bool> bots(6, !options.freeRoam);
        if (!watching) bots[kPlayer] = false;
        match = std::make_unique<sim::Match>(map, nav, options.config, seed++, bots);
        if (!watching) {
            for (const int gun : options.buys) match->buy(kPlayer, gun);
            if (options.gun == sim::kLongshot) match->world.giveLongshot(kPlayer);
        }
    };
    if (options.practice) {
        practice = std::make_unique<sim::World>(sim::makeArena(), options.seed);
        practice->ramps = sim::makeArenaRamps();
        const auto spawns = sim::arenaSpawns();
        practice->addFighter(0, spawns[0], 0, 0);
        practice->addFighter(1, spawns[1], sim::kPi, 0);
        practice->addFighter(1, spawns[2], sim::kPi, 1);
        for (std::uint64_t i = 0; i < 3; ++i) {
            sim::BotConfig config;
            if (i != kPlayer) {
                config.reactionSeconds = 0.45f;
                config.aimError = 2.2f;
                config.recoilControl = 0.4f;
            }
            practiceBots.emplace_back(config, 100 + i);
        }
        scene.level.build(scene.kit, practice->solids, {}, {}, practice->ramps, false);
    } else {
        nav = std::make_shared<const sim::NavGraph>(sim::NavGraph::build(map));
        newMatch();
        scene.level.build(scene.kit, map.solids, map.surfaces, map.tints, map.ramps, true);
    }
    const auto world = [&]() -> sim::World& { return practice ? *practice : match->world; };
    const int fighters = static_cast<int>(world().fighters.size());
    const int me = options.demo ? std::clamp(options.watch, 0, fighters - 1) : kPlayer;

    PlayerInput input(options.practice ? 0.0f : map.spawnYaw[0]);
    input.scale = settings.sensitivity;
    input.settings = &settings;
    input.holdAim = options.ads;
    if (options.gun >= 0 && options.gun != sim::kLongshot) input.pick(options.gun);
    std::vector<Look> looks(static_cast<std::size_t>(fighters));
    std::vector<float> respawnIn(static_cast<std::size_t>(fighters), 0);
    std::vector<Mark> marks, sparks;
    std::vector<Floater> floaters;
    Hud hud;
    hud.showPattern = options.pattern;
    hud.help = !watching && settings.help;
    if (options.banner > 0) {
        hud.bannerKills = options.banner;
        hud.bannerAge = 0.6f;
        hud.bannerVictim = "Taro";
    }
    // What you owned and had to spend last step, so a purchase can click.
    int creditsBefore = match ? match->credits[kPlayer] : 0;
    float accumulator = 0, fov = settings.fov, time = 0, ads = 0;
    float roll = 0, dip = 0, wasFalling = 0;  // camera feel
    bool wasGrounded = true;
    float scopeAge = 0;  // seconds the scope has been at the eye
    // What the last step looked like, so sounds play when something changes.
    std::vector<int> shotsBefore(static_cast<std::size_t>(fighters), 0);
    std::vector<int> doorsBefore, equipsBefore(static_cast<std::size_t>(fighters), 1), swingsBefore(static_cast<std::size_t>(fighters), 0);
    int ropeBefore = -1;
    float stepPhase = 0;
    bool groundBefore = true;
    sim::Phase phaseBefore = sim::Phase::Countdown;
    int frame = 0, spectate = -1, lastTechCount = 0;

    const auto setPaused = [&](bool on) {
        paused = on;
        inSettings = inControls = false;
        pauseList.reset();
        controls.reset();
        input.holdFire = true;
        if (on || hud.buyOpen) EnableCursor();
        else DisableCursor();
    };
    // The buy menu takes the mouse while it is open; your keys still move you about spawn.
    const auto setBuyOpen = [&](bool on) {
        if (hud.buyOpen == on) return;
        hud.buyOpen = input.menuOpen = on;
        input.holdFire = true;
        if (on) EnableCursor();
        else if (!paused) DisableCursor();
    };
    if (options.page > 0 && !watching) {
        setPaused(true);
        inSettings = true;
        inControls = options.page == 2;
    }
    const bool canShop = match && !watching;
    if (canShop && options.buyMenu && match->canBuy() && !options.freeRoam) setBuyOpen(true);
    while (!WindowShouldClose() && !toMenu) {
        // Pause when the player switches to another window, so nobody shoots them meanwhile.
        const bool focused = IsWindowFocused();
        const bool lostFocus = hadFocus && !focused;
        hadFocus = focused;
        const bool pausedBefore = paused;  // the Esc that opens the menu must not also close it
        if (!watching && !paused && hud.buyOpen && IsKeyPressed(KEY_ESCAPE)) setBuyOpen(false);
        else if (!watching && !paused && (IsKeyPressed(KEY_ESCAPE) || lostFocus)) setPaused(true);
        if (canShop && !paused) {
            const int buyKey = settings.key(Action::BuyMenu);
            if (buyKey > 0 && IsKeyPressed(buyKey) && match->canBuy()) setBuyOpen(!hud.buyOpen);
            if (hud.buyOpen && !match->canBuy()) setBuyOpen(false);  // the buy phase ended
        }
        scene.sound.effectsVolume = settings.effectsVolume;
        scene.sound.interfaceVolume = settings.interfaceVolume;
        if (watching && IsKeyPressed(KEY_ESCAPE)) toMenu = true;
        if (IsKeyPressed(KEY_RIGHT_BRACKET) || IsKeyPressed(KEY_LEFT_BRACKET)) {
            input.scale = std::clamp(input.scale * (IsKeyPressed(KEY_RIGHT_BRACKET) ? 1.1f : 1 / 1.1f), 0.2f, 5.0f);
            settings.sensitivity = input.scale;
            sensitivityToast = 0;
        }
        sensitivityToast += GetFrameTime();
        const float frameTime = paused ? 0.0f : fixedSteps ? sim::kStep : GetFrameTime();
        time += frameTime;
        if (!watching && !paused && !hud.buyOpen)
            input.poll(input.aiming(world().fighters[kPlayer]) ? viewmodel::sightOf(world().fighters[kPlayer].activeGun).zoom : 1);
        if (IsKeyPressed(KEY_P)) hud.showPattern = !hud.showPattern;
        if (IsKeyPressed(KEY_H)) settings.help = hud.help = !hud.help;
        if (match && match->phase == sim::Phase::MatchOver && IsKeyPressed(KEY_ENTER)) {
            newMatch();
            input.face(map.spawnYaw[0]);
        }

        // Fixed timestep: save up real time and spend it in equal steps, so the physics is
        // the same at 30 and 240 FPS. The cap stops a long hitch from piling up steps.
        accumulator += std::min(frameTime, 0.1f);
        while (accumulator >= sim::kStep) {
            accumulator -= sim::kStep;
            sim::World& w = world();
            const auto start = std::chrono::steady_clock::now();
            if (match) {
                const sim::Phase before = match->phase;
                std::vector<sim::Command> human(static_cast<std::size_t>(fighters));
                if (!watching) human[kPlayer] = input.take(w.fighters[kPlayer]);
                match->step(human);
                if (before != sim::Phase::Countdown && match->phase == sim::Phase::Countdown) {
                    input.face(map.spawnYaw[0]);
                    hud.bannerKills = 0;
                    if (canShop && options.buyMenu && !gFreeRoam) setBuyOpen(true);
                }
                if (!watching) {
                    if (match->credits[kPlayer] != creditsBefore) scene.sound.play(Sfx::Buy, 0.6f);
                    creditsBefore = match->credits[kPlayer];
                }
            } else {
                std::vector<sim::Command> commands(w.fighters.size());
                for (std::size_t i = 0; i < commands.size(); ++i)
                    commands[i] = (static_cast<int>(i) == kPlayer && !watching) ? input.take(w.fighters[i])
                                                                                : practiceBots[i].think(w, static_cast<int>(i));
                w.step(commands);
            }
            const std::chrono::duration<double, std::micro> took = std::chrono::steady_clock::now() - start;
            hud.stepMicroseconds += (took.count() - hud.stepMicroseconds) * 0.05;

            hud.hitMarker -= sim::kStep;
            hud.bannerAge += sim::kStep;
            {
                // The red part of the health bar catches up after a short pause.
                const sim::Fighter& mine = w.fighters[static_cast<std::size_t>(me)];
                const float hp = std::max(0.0f, mine.health.health);
                if (hp > hud.shownHealth || mine.health.sinceDamage > 0.5f)
                    hud.shownHealth = hp > hud.shownHealth ? hp : std::max(hp, hud.shownHealth - 120 * sim::kStep);
            }
            hud.techAge += sim::kStep;
            for (Mark& m : marks) m.age += sim::kStep;
            std::erase_if(marks, [](const Mark& m) { return m.age > 8; });
            for (Mark& m : sparks) m.age += sim::kStep;
            std::erase_if(sparks, [](const Mark& m) { return m.age > 0.15f; });
            for (Floater& f : floaters) f.age += sim::kStep;
            std::erase_if(floaters, [](const Floater& f) { return f.age > 0.9f; });
            for (const sim::ImpactEvent& impact : w.impacts) {
                if (impact.owner == me && marks.size() < 200) marks.push_back({impact.position});
                if (sparks.size() < 100) sparks.push_back({impact.position});
            }
            for (std::size_t i = 0; i < w.fighters.size(); ++i) {
                const sim::Fighter& f = w.fighters[i];
                Look& l = looks[i];
                l.flash -= sim::kStep;
                if (f.body.grounded) l.walkPhase += sim::length(sim::horizontal(f.body.velocity)) * sim::kStep * 2.6f;
                const float target = f.gun().reloadTimer > 0 ? 1.0f : 0.0f;
                l.lower += (target - l.lower) * std::min(1.0f, 12 * sim::kStep);
            }
            for (const sim::HitEvent& hit : w.hits) {
                looks[static_cast<std::size_t>(hit.victim)].flash = 0.06f;
                if (hit.attacker == me && hit.killed) {
                    hud.bannerKills = match ? match->roundKills[static_cast<std::size_t>(me)] : hud.bannerKills + 1;
                    hud.bannerAge = 0;
                    hud.bannerVictim = nameOf(hit.victim, false);
                }
                if (hit.attacker == me) {
                    hud.hitMarker = hit.killed ? 0.35f : 0.12f;
                    hud.headshot = hit.headshot;
                    // Pellets that land together show as one number.
                    if (!floaters.empty() && floaters.back().age == 0 &&
                        sim::length(floaters.back().position - hit.position) < 1.2f) {
                        floaters.back().damage += hit.damage;
                        floaters.back().headshot = floaters.back().headshot || hit.headshot;
                    } else {
                        floaters.push_back({hit.position, hit.damage, 0, hit.headshot});
                    }
                }
                if (practice && hit.killed) respawnIn[static_cast<std::size_t>(hit.victim)] = 2.5f;
            }
            const sim::Body& mine = w.fighters[static_cast<std::size_t>(me)].body;
            if (mine.techCount != lastTechCount) {
                lastTechCount = mine.techCount;
                if (mine.lastTech != sim::Tech::None) {
                    hud.tech = techName(mine.lastTech);
                    hud.techAge = 0;
                    scene.sound.play(Sfx::Tech, 0.6f);
                }
            }

            // Sounds: shots from everyone, placed in the world; your own body; doors; the round.
            const sim::Fighter& ear = w.fighters[static_cast<std::size_t>(me)];
            for (std::size_t i = 0; i < w.fighters.size(); ++i) {
                const sim::Fighter& f = w.fighters[i];
                if (f.stats.shotsFired > shotsBefore[i]) {
                    const Sfx gun = shotSound(f.activeGun);
                    if (static_cast<int>(i) == me) scene.sound.play(gun, 0.55f);
                    else scene.sound.playAt(gun, f.body.eye(), ear.body.eye(), ear.yaw, 0.9f);
                }
                shotsBefore[i] = f.stats.shotsFired;
                // Drawing and swinging, yours and everyone else's.
                const auto hear = [&](Sfx s, float volume) {
                    if (static_cast<int>(i) == me) scene.sound.play(s, volume);
                    else scene.sound.playAt(s, f.body.eye(), ear.body.eye(), ear.yaw, volume * 0.7f);
                };
                if (f.equips != equipsBefore[i] && f.health.alive())
                    hear(f.activeGun == sim::kBanana ? Sfx::Spin : f.activeGun == 2 ? Sfx::Rack : Sfx::Equip, 0.6f);
                if (f.swings != swingsBefore[i]) hear(Sfx::Swing, 0.6f);
                equipsBefore[i] = f.equips;
                swingsBefore[i] = f.swings;
            }
            {
                // One hit sound a step, however many pellets landed.
                int best = -1;
                for (const sim::HitEvent& hit : w.hits)
                    if (hit.attacker == me) best = std::max(best, hit.killed ? 2 : hit.headshot ? 1 : 0);
                // The kill chime climbs with each kill in the round.
                const float climb = std::pow(1.122f, static_cast<float>(std::clamp(hud.bannerKills - 1, 0, 2)));
                if (best == 2) scene.sound.play(Sfx::Kill, 0.75f, climb);
                else if (best >= 0) scene.sound.play(best == 1 ? Sfx::Headshot : Sfx::Hit, 0.7f);
            }
            for (const sim::HitEvent& hit : w.hits)
                if (hit.weapon == sim::kBanana) scene.sound.playAt(Sfx::Splat, hit.position, ear.body.eye(), ear.yaw, 0.9f);
            doorsBefore.resize(w.doors.size(), 0);
            for (std::size_t i = 0; i < w.doors.size(); ++i) {
                if (w.doors[i].open != doorsBefore[i])
                    scene.sound.playAt(Sfx::Door, w.doors[i].centre(), ear.body.eye(), ear.yaw);
                doorsBefore[i] = w.doors[i].open;
            }
            if (mine.rope >= 0 && ropeBefore < 0) scene.sound.play(Sfx::Rope, 0.6f);
            ropeBefore = mine.rope;
            if (mine.grounded && !groundBefore) scene.sound.play(Sfx::Land, 0.5f);
            if (!mine.grounded && groundBefore && mine.velocity.y > 1) scene.sound.play(Sfx::Jump, 0.4f);
            groundBefore = mine.grounded;
            const float phase = looks[static_cast<std::size_t>(me)].walkPhase;
            if (mine.grounded && !mine.sliding && std::floor(phase / sim::kPi) != std::floor(stepPhase / sim::kPi))
                scene.sound.play(Sfx::Step, 0.35f, 0.9f + 0.2f * std::fmod(phase, 1.0f));
            stepPhase = phase;
            if (match) {
                if (phaseBefore == sim::Phase::Countdown && match->phase == sim::Phase::Live) scene.sound.play(Sfx::RoundStart, 0.6f);
                if (phaseBefore == sim::Phase::Live && match->phase == sim::Phase::RoundOver)
                    scene.sound.play(match->lastWinner == ear.team ? Sfx::RoundWon : Sfx::RoundLost, 0.7f);
                phaseBefore = match->phase;
            }
            if (practice) {
                for (std::size_t i = 0; i < w.fighters.size(); ++i) {
                    if (w.fighters[i].health.alive()) continue;
                    respawnIn[i] -= sim::kStep;
                    if (respawnIn[i] > 0) continue;
                    const Vec3 spawn = sim::arenaSpawns()[(i * 2 + static_cast<std::size_t>(frame)) % 5];
                    const float yaw = sim::yawOf(Vec3{} - spawn);
                    w.respawn(static_cast<int>(i), spawn, yaw);
                    practiceBots[i].reset();
                    if (static_cast<int>(i) == kPlayer) input.face(yaw);
                }
            }
        }

        // Whose eyes we see through: yours, or a living teammate's while you are out.
        sim::World& w = world();
        const sim::Fighter& self = w.fighters[static_cast<std::size_t>(me)];
        int viewer = me;
        if (!self.health.alive() && match) {
            const bool lost = spectate < 0 || !w.fighters[static_cast<std::size_t>(spectate)].health.alive();
            if (lost || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                for (int k = 1; k <= fighters; ++k) {
                    const int c = (std::max(spectate, me) + k) % fighters;
                    const sim::Fighter& f = w.fighters[static_cast<std::size_t>(c)];
                    if (f.team == self.team && f.health.alive()) {
                        spectate = c;
                        break;
                    }
                }
            }
            if (spectate >= 0 && w.fighters[static_cast<std::size_t>(spectate)].health.alive()) viewer = spectate;
        } else {
            spectate = -1;
        }
        const sim::Fighter& view = w.fighters[static_cast<std::size_t>(viewer)];
        const float blend = accumulator / sim::kStep;
        const bool live = viewer == me && !watching && self.health.alive();
        hud.ads = ((live && !paused && input.aiming(self)) ||
                   (!live && match && match->isBot(viewer) && match->commands[static_cast<std::size_t>(viewer)].ads)) &&
                  view.activeGun != sim::kBanana;
        ads += ((hud.ads ? 1.0f : 0.0f) - ads) * std::min(1.0f, 16.0f * frameTime);

        // What E would do here.
        hud.prompt.clear();
        if (live) {
            if (self.body.rope >= 0) {
                hud.prompt = "SPACE jump off    CTRL let go";
            } else if (const int d = w.doorInReach(me); d >= 0) {
                hud.prompt = w.doors[static_cast<std::size_t>(d)].open ? "[E] Close door" : "[E] Open door";
            } else {
                for (const sim::Rope& r : w.ropes) {
                    const Vec3 chest = self.body.position + Vec3{0, w.tuning.ropeHang, 0};
                    if (sim::length(r.at(r.nearest(chest)) - chest) < w.tuning.ropeReach) hud.prompt = "[E] Grab rope";
                }
            }
        }

        // Position is blended between steps, but your own look direction uses the newest
        // mouse reading: any delay there is felt immediately.
        const float yaw = live ? input.yaw() : view.yaw;
        const float pitch = live ? input.pitch() : view.pitch;
        const Vec3 eye = view.body.eye() + sim::lerp(view.previousPosition, view.body.position, blend) - view.body.position -
                         Vec3{0, dip, 0};
        // Camera feel. The view widens a little with speed, leans into strafes, and dips on a
        // hard landing. All of it is drawing only: aim and hit boxes never move.
        const float speed = sim::length(sim::horizontal(view.body.velocity));
        // The Longshot is always aimed through its scope: once the gun reaches the eye, the
        // scope's view replaces it, dark for an instant as the eye lines up.
        const viewmodel::Sight& sight = viewmodel::sightOf(view.activeGun);
        const bool drawn = view.swapTimer <= 0;
        hud.scoped = hud.ads && sight.scope && drawn && ads > 0.8f && !options.chase;
        hud.sighted = hud.ads && !sight.scope && ads > 0.6f;
        scopeAge = hud.scoped ? scopeAge + frameTime : 0;
        hud.clear = std::clamp(scopeAge / 0.12f, 0.0f, 1.0f);
        const float wantFov = hud.ads && drawn ? viewmodel::zoomedFov(settings.fov, sight.zoom) : settings.fov + std::clamp((speed - 7.2f) * 1.3f, 0.0f, 9.0f);
        fov += (wantFov - fov) * std::min(1.0f, (hud.ads ? 16.0f : 10.0f) * frameTime);
        const float lateral = sim::dot(view.body.velocity, sim::rightFrom(view.yaw));
        const float wantRoll = std::clamp(-lateral * 0.004f, -0.045f, 0.045f) * (view.body.grounded ? 0.6f : 1.0f);
        roll += (wantRoll - roll) * std::min(1.0f, 10.0f * frameTime);
        if (view.body.grounded && !wasGrounded) dip = std::min(0.14f, std::max(0.0f, -wasFalling - 4) * 0.02f);
        wasGrounded = view.body.grounded;
        wasFalling = view.body.velocity.y;
        dip *= std::exp(-9.0f * frameTime);
        Camera3D camera{};
        camera.up = {0, 1, 0};
        Vec3 cameraAt = eye;
        if (overview) {
            cameraAt = {-26, 26, 30};
            camera.target = {1, 1.5f, 0};
            camera.fovy = 40;
        } else if (options.chase) {
            // Over the shoulder, pulled in if a wall is in the way.
            const Vec3 look = sim::forwardFrom(view.yaw, 0);
            Vec3 back = eye - look * 3.0f + Vec3{0, 0.9f, 0} + sim::rightFrom(view.yaw) * 0.7f;
            for (float t = 1; t > 0.2f && !w.canSee(eye, back); t -= 0.1f) back = sim::lerp(eye, back, t);
            cameraAt = back;
            camera.target = gfx::rl(eye + sim::forwardFrom(view.yaw, view.pitch * 0.5f) * 6.0f);
            camera.fovy = 55;
        } else {
            const Vec3 forward = sim::forwardFrom(yaw + view.recoilYaw, pitch + view.recoilPitch);
            camera.target = gfx::rl(eye + forward);
            const Vec3 up = sim::forwardFrom(yaw + view.recoilYaw, pitch + view.recoilPitch + sim::kPi / 2);
            camera.up = gfx::rl(up * std::cos(roll) + sim::rightFrom(yaw + view.recoilYaw) * std::sin(roll));
            const float aspect = static_cast<float>(GetScreenWidth()) / static_cast<float>(std::max(1, GetScreenHeight()));
            camera.fovy = 2 * std::atan(std::tan(sim::radians(fov) / 2) / aspect) * RAD2DEG;
        }
        camera.position = gfx::rl(cameraAt);
        hud.fovy = camera.fovy;

        BeginDrawing();
        ClearBackground(kSky);
        BeginMode3D(camera);
        scene.kit.begin(cameraAt, kSky, overview ? 0.002f : 0.0045f);
        scene.level.draw(scene.kit, w, time);
        if (match && match->phase == sim::Phase::Countdown && !gFreeRoam) {
            // The buy phase: a faint wall where each spawn room opens onto the yard.
            for (int team = 0; team < 2; ++team) {
                const sim::Box& room = map.spawnRooms[static_cast<std::size_t>(team)];
                const float x = team == 0 ? room.max.x : room.min.x;
                const auto a = static_cast<unsigned char>(20 + 8 * std::sin(time * 3));
                scene.kit.box({x - 0.02f, 0, room.min.z}, {x + 0.02f, 3.2f, room.max.z},
                              Color{255, 214, 90, a}, {0, 0, 0.3f, 0});
            }
        }
        if (match && match->zoneOpen())
            scene.level.drawZone(scene.kit, map.zoneCentre, map.zoneRadius, match->zoneHolder(), time);
        if (match && match->longshot == sim::Match::Longshot::Ready) {
            // The Longshot floats and turns over a gold ring until someone takes it.
            const Vec3 at = map.longshotSpot + Vec3{0, 1.0f + 0.08f * std::sin(time * 2.5f), 0};
            const Vec3 f = sim::forwardFrom(time * 1.2f, 0);
            models::drawGun(scene.kit, sim::kLongshot, at - f * 0.3f, f, {0, 1, 0});
            scene.kit.ring(map.longshotSpot + Vec3{0, 0.04f, 0}, {0, 1, 0}, 0.9f, 0.05f, Color{255, 214, 90, 255},
                           {0, 0, 0.9f, 0});
            scene.kit.rod(map.longshotSpot, map.longshotSpot + Vec3{0, 6, 0}, 0.04f, Color{255, 214, 90, 255},
                          {0, 0, 1.0f, 0});  // a beam you can see from the yard
        }
        for (std::size_t i = 0; i < w.fighters.size(); ++i) {
            const sim::Fighter& f = w.fighters[i];
            if ((static_cast<int>(i) == viewer && !overview && !options.chase) || !f.health.alive()) continue;
            const models::Pose p = poseOf(f, sim::lerp(f.previousPosition, f.body.position, blend), looks[i]);
            scene.level.drawShadow(scene.kit, w, p.feet);
            const int slot = match ? static_cast<int>(i) % match->config.teamSize : static_cast<int>(i);
            models::drawMonkey(scene.kit, models::lookFor(slot, f.team), p, f.gun().sinceShot < 0.035f ? 1.0f : 0.0f);
        }
        drawShots(scene, w, blend, viewer, marks);
        for (const Mark& m : sparks) {
            const float r = 0.05f + 0.25f * m.age;
            scene.kit.sphere({{r, 0, 0}, {0, r, 0}, {0, 0, r}, m.position},
                             Color{255, 226, 150, static_cast<unsigned char>(255 * (1 - m.age / 0.15f))}, {0, 0, 1, 0});
        }
        if (!overview && !options.chase && view.health.alive() && !hud.scoped) {
            rlDrawRenderBatchActive();
            glClear(kDepthBufferBit);
            const Look& l = looks[static_cast<std::size_t>(viewer)];
            const float kick = std::clamp(1 - view.gun().sinceShot / 0.08f, 0.0f, 1.0f);
            const int slot = match ? viewer % match->config.teamSize : viewer;
            models::ViewModel v;
            // For the first moment after a switch, the old weapon is still dropping away.
            const bool stowing = view.equippedFrom >= 0 && view.sinceEquip < viewmodel::kStowSeconds;
            v.gun = stowing ? view.equippedFrom : view.activeGun;
            v.hold = stowing ? viewmodel::stowHold(view.sinceEquip) : holdOf(view, view.equippedFrom >= 0 ? viewmodel::kStowSeconds : 0);
            v.kick = stowing ? 0 : kick;
            v.lower = l.lower;
            v.bob = l.walkPhase;
            v.flash = !stowing && view.gun().sinceShot < 0.035f ? 1.0f : 0.0f;
            v.ads = stowing ? 0 : ads;
            models::drawViewModel(scene.kit, models::lookFor(slot, view.team), eye, yaw + view.recoilYaw,
                                  pitch + view.recoilPitch, v);
        }
        EndMode3D();

        if (!overview) {
            for (const Floater& f : floaters) {
                if (sim::dot(f.position - cameraAt, sim::forwardFrom(yaw, pitch)) < 0.2f) continue;  // behind you
                const Vector2 at = GetWorldToScreen(gfx::rl(f.position + Vec3{0, 0.4f + f.age * 0.8f, 0}), camera);
                const auto a = static_cast<unsigned char>(255 * std::clamp(1.2f - f.age / 0.9f, 0.0f, 1.0f));
                text(TextFormat("%d", static_cast<int>(std::round(f.damage))), static_cast<int>(at.x),
                     static_cast<int>(at.y), f.headshot ? 26 : 20,
                     f.headshot ? Color{255, 210, 80, a} : Color{255, 255, 255, a}, true);
            }
            drawSelf(view, hud, scene, settings);
            if (match) {
                drawScoreboard(*match, self.team);
                drawFeed(*match, watching ? -1 : kPlayer);
                drawLongshotStatus(*match, watching ? -1 : kPlayer);
                drawBanner(*match, self.team, hud.buyOpen && !paused);
                if (hud.buyOpen && !paused) {
                    const int gun = drawBuyMenu(scene, *match, kPlayer, settings);
                    if (gun >= 0) input.buy(gun);
                }
                if (viewer != me)
                    text(TextFormat("You're out. Watching %s (click to switch)", nameOf(viewer, false)),
                         GetScreenWidth() / 2, GetScreenHeight() - 150, 22, RAYWHITE, true);
            } else if (!self.health.alive()) {
                text("Respawning...", GetScreenWidth() / 2, GetScreenHeight() / 2 - 60, 36, RAYWHITE, true);
            }
            if (hud.help && !hud.buyOpen && !hud.scoped) drawHelp(settings);
            if (!hud.buyOpen) drawKillBanner(hud);
            if (sensitivityToast < 1.5f)
                text(TextFormat("Mouse sensitivity x%.2f", static_cast<double>(input.scale)), GetScreenWidth() / 2,
                     GetScreenHeight() / 2 + 110, 22, RAYWHITE, true);
            if (paused) {
                const int pw = GetScreenWidth(), ph = GetScreenHeight();
                DrawRectangle(0, 0, pw, ph, Color{8, 12, 18, 170});
                text(inControls ? "CONTROLS" : inSettings ? "SETTINGS" : "PAUSED", pw / 2, ph / 2 - 290, 54, RAYWHITE, true);
                if (!pausedBefore) {
                    // Wait a frame before reading keys.
                } else if (inControls) {
                    if (controls.run(settings, pw / 2, ph / 2 - 220)) inControls = false;
                } else if (inSettings) {
                    const SettingsChoice c = settingsPage(pauseList, settings, pw / 2, ph / 2 - 230);
                    if (c == SettingsChoice::Back) {
                        inSettings = false;
                        pauseList.reset();
                    } else if (c == SettingsChoice::Controls) {
                        inControls = true;
                        controls.reset();
                    }
                    input.scale = settings.sensitivity;
                    hud.help = settings.help;
                } else {
                    const MenuResult r = pauseList.run({{"Resume", ""}, {"Settings", ""}, {"Main menu", ""}}, pw / 2, ph / 2 - 100);
                    if (r.back || r.pressed == 0) setPaused(false);
                    if (r.pressed == 1) {
                        inSettings = true;
                        pauseList.reset();
                    }
                    if (r.pressed == 2) toMenu = true;
                }
            }
            text(TextFormat("%d FPS  %.0f us/step", GetFPS(), hud.stepMicroseconds), 20, 18, 14, Color{230, 236, 242, 200});
        }
        EndDrawing();

        ++frame;
        if (overview && frame >= 3) {
            savePicture(options.overview);
            break;
        }
        if (options.shotFrame > 0 && frame >= options.shotFrame) {
            savePicture(options.shotFile);
            break;
        }
    }
    scene.level.unload();
    EnableCursor();
    return toMenu;
}

// The main menu, with a bot match playing behind it. Fills in `options` and returns true to
// start a game, or false to quit.
bool mainMenu(Scene& scene, Options& options, Settings& settings) {
    const sim::ArenaMap map = sim::makeBananaworks();
    const auto nav = std::make_shared<const sim::NavGraph>(sim::NavGraph::build(map));
    std::uint64_t seed = 11;
    auto match = std::make_unique<sim::Match>(map, nav, sim::MatchConfig{}, seed, std::vector<bool>(6, true));
    scene.level.build(scene.kit, map.solids, map.surfaces, map.tints, map.ramps, true);
    std::vector<Look> looks(match->world.fighters.size());
    MenuList list;
    ControlsPage controls;
    bool inSettings = false, inControls = false, start = false, quit = false;
    float accumulator = 0, time = 0;
    int frame = 0;
    EnableCursor();
    while (!WindowShouldClose() && !start && !quit) {
        const float frameTime = std::min(GetFrameTime(), 0.1f);
        time += frameTime;
        accumulator += options.shotFrame > 0 ? sim::kStep : frameTime;
        while (accumulator >= sim::kStep) {
            accumulator -= sim::kStep;
            match->step({});
            for (std::size_t i = 0; i < looks.size(); ++i) {
                const sim::Body& b = match->world.fighters[i].body;
                if (b.grounded) looks[i].walkPhase += sim::length(sim::horizontal(b.velocity)) * sim::kStep * 2.6f;
            }
            if (match->phase == sim::Phase::MatchOver)
                match = std::make_unique<sim::Match>(map, nav, sim::MatchConfig{}, ++seed, std::vector<bool>(6, true));
        }
        const float blend = accumulator / sim::kStep;

        Camera3D camera{};
        const Vec3 eye{std::sin(time * 0.06f + 0.6f) * 30, 15, std::cos(time * 0.06f + 0.6f) * 24};
        camera.position = gfx::rl(eye);
        camera.target = {0, 3, 0};
        camera.up = {0, 1, 0};
        camera.fovy = 50;
        BeginDrawing();
        ClearBackground(kSky);
        BeginMode3D(camera);
        scene.kit.begin(eye, kSky, 0.002f);
        scene.level.draw(scene.kit, match->world, time);
        for (std::size_t i = 0; i < looks.size(); ++i) {
            const sim::Fighter& f = match->world.fighters[i];
            if (!f.health.alive()) continue;
            const models::Pose p = poseOf(f, sim::lerp(f.previousPosition, f.body.position, blend), looks[i]);
            scene.level.drawShadow(scene.kit, match->world, p.feet);
            models::drawMonkey(scene.kit, models::lookFor(static_cast<int>(i) % 3, f.team), p, 0.0f);
        }
        drawShots(scene, match->world, blend, -1, {});
        EndMode3D();

        const int w = GetScreenWidth(), h = GetScreenHeight();
        DrawRectangle(0, 0, w, h, Color{8, 12, 18, 110});
        text(inControls ? "CONTROLS" : inSettings ? "SETTINGS" : "APESEX LEGENDS", w / 2, inSettings || inControls ? h / 2 - 300 : h / 2 - 250,
             inSettings || inControls ? 54 : 72, Color{255, 214, 90, 255}, true);
        if (inControls) {
            if (controls.run(settings, w / 2, h / 2 - 220)) inControls = false;
        } else if (inSettings) {
            const SettingsChoice c = settingsPage(list, settings, w / 2, h / 2 - 230);
            if (c == SettingsChoice::Back) {
                inSettings = false;
                list.reset();
            } else if (c == SettingsChoice::Controls) {
                inControls = true;
                controls.reset();
            }
        } else {
            const MenuResult r = list.run({{"Play 3v3", ""}, {"Free roam", ""}, {"Practice yard", ""}, {"Watch the bots", ""}, {"Settings", ""}, {"Quit", ""}},
                                          w / 2, h / 2 - 130);
            start = r.pressed >= 0 && r.pressed <= 3;
            if (r.pressed == 1) setFreeRoam(options);
            if (r.pressed == 2) options.practice = true;
            if (r.pressed == 3) options.demo = true;
            if (r.pressed == 4) {
                inSettings = true;
                list.reset();
            }
            quit = r.pressed == 5;
        }
        text("Arrow keys or mouse to choose, Enter to select, Esc to go back", w / 2, h - 44, 18, Color{214, 220, 228, 230}, true);
        EndDrawing();
        if (options.shotFrame > 0 && ++frame >= options.shotFrame) {
            savePicture(options.shotFile);
            quit = true;
        }
    }
    scene.level.unload();
    return start;
}

}  // namespace

int main(int argc, char** argv) {
    const Options options = parse(argc, argv);
    for (int i = 1; i + 1 < argc; ++i)
        if (!std::strcmp(argv[i], "--sounds")) {
            Sounds::exportAll(argv[i + 1]);
            return 0;
        }

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(1280, 720, "Apesex Legends");
    SetExitKey(KEY_NULL);  // Esc opens and closes menus; it must not quit the game
    rlDisableBackfaceCulling();
    Scene scene;
    scene.kit.load();
    makeIcons(scene);
    if (!options.showcase.empty() || !options.guns.empty()) {
        if (!options.showcase.empty()) saveShowcase(scene, options.showcase);
        if (!options.guns.empty()) saveGuns(scene, options.guns);
        scene.kit.unload();
        CloseWindow();
        return 0;
    }

    // Pictures use the default settings and no sound, so they come out the same every run.
    const bool picture = options.shotFrame > 0 || !options.overview.empty();
    const std::string settingsFile = std::string(GetApplicationDirectory()) + "settings.cfg";
    Settings settings = picture ? Settings{} : loadSettings(settingsFile);
    if (!picture) {
        scene.sound.load();
        applyToDevice(settings);
    }

    // With arguments, go straight to what was asked for. Otherwise start at the menu. Either
    // way, "Main menu" on the pause screen leads there.
    bool menu = options.menu;
    std::uint64_t seed = options.seed;
    while (!WindowShouldClose()) {
        Options game = options;
        if (menu) {
            game = Options{};
            game.shotFile = options.shotFile;
            game.shotFrame = options.shotFrame;
            game.seed = seed++;
            const bool start = mainMenu(scene, game, settings);
            if (!picture) saveSettings(settings, settingsFile);
            if (!start) break;
        }
        if (!game.difficultySet) setDifficulty(game.config, settings.difficulty);
        const bool toMenu = play(scene, game, settings);
        if (!picture) saveSettings(settings, settingsFile);
        if (!toMenu) break;
        menu = true;
    }
    scene.sound.unload();
    unloadIcons(scene);
    scene.kit.unload();
    CloseWindow();
}
