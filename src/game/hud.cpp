#include "hud.hpp"

#include <algorithm>
#include <cmath>

#include "menu.hpp"
#include "ui.hpp"

using ui::Align;

namespace {

constexpr float kMargin = 24;  // from the edges of the screen

std::string number(float v) { return std::to_string(static_cast<int>(std::ceil(v))); }

// ---- The middle of the screen ----------------------------------------------------------

void drawScope(float clear) {
    // A round window, darker towards its rim, black outside it.
    const float cx = ui::width() / 2, cy = ui::height() / 2, r = ui::height() * 0.46f, inner = r * 0.45f;
    const Vector2 c{cx, cy};
    DrawRing(c, r - 1, ui::width(), 0, 360, 96, BLACK);
    for (int i = 1; i <= 12; ++i) DrawRing(c, r - 6.0f * static_cast<float>(i), r, 0, 360, 96, Color{0, 0, 0, 16});
    DrawRing(c, r - 3, r, 0, 360, 96, Color{60, 50, 26, 255});
    // Thick posts from the edge, fine lines to the middle, marks along them, a red point.
    for (const float s : {-1.0f, 1.0f}) {
        DrawLineEx({cx + s * inner, cy}, {cx + s * r, cy}, 4, BLACK);
        DrawLineEx({cx + s * 5, cy}, {cx + s * inner, cy}, 1, BLACK);
        DrawLineEx({cx, cy + s * 5}, {cx, cy + s * inner}, 1, BLACK);
        for (int i = 1; i <= 4; ++i) {
            const float at = inner * static_cast<float>(i) / 5;
            DrawLineEx({cx + s * at, cy - 4}, {cx + s * at, cy + 4}, 1, BLACK);
        }
    }
    DrawLineEx({cx, cy + inner}, {cx, cy + r}, 4, BLACK);
    DrawCircleV(c, 2.5f, Color{235, 40, 30, 255});
    if (clear < 1) DrawCircleV(c, r, ui::fade(BLACK, 1 - clear));
}

void drawCrosshair(const sim::Fighter& f) {
    const float cx = ui::width() / 2, cy = ui::height() / 2;
    const float gap = 7 + std::min(8.0f, sim::length(sim::horizontal(f.body.velocity)));
    const auto mark = [](float x, float y, float w, float h) {
        DrawRectangleRec({x - 1, y - 1, w + 2, h + 2}, Color{0, 0, 0, 110});  // an outline, to read on pale walls
        DrawRectangleRec({x, y, w, h}, ui::kInk);
    };
    mark(cx - gap - 8, cy - 1, 8, 2);
    mark(cx + gap, cy - 1, 8, 2);
    mark(cx - 1, cy - gap - 8, 2, 8);
    mark(cx - 1, cy + gap, 2, 8);
    mark(cx - 1, cy - 1, 2, 2);
}

void drawPattern(const sim::Fighter& f, float fovy) {
    const float perRadian = ui::height() / 2 / std::tan(sim::radians(fovy) / 2);
    const auto at = [&](int shot) {
        const sim::RecoilKick p = sim::patternPoint(f.weapon(), shot);
        return Vector2{ui::width() / 2 + sim::radians(p.yaw) * perRadian, ui::height() / 2 - sim::radians(p.pitch) * perRadian};
    };
    for (int i = 0; i < f.weapon().magazine; ++i) {
        if (i > 0) DrawLineEx(at(i - 1), at(i), 1.5f, Color{255, 255, 255, 90});
        const bool next = i == f.gun().burstIndex;
        DrawCircleV(at(i), next ? 5.0f : 2.5f, next ? ui::kGold : Color{255, 255, 255, 170});
    }
}

void drawHitFeedback(const Feedback& fb, const HudFrame& frame) {
    const float cx = ui::width() / 2, cy = ui::height() / 2;
    if (fb.hitMarker > 0)
        for (const float sx : {-1.0f, 1.0f})
            for (const float sy : {-1.0f, 1.0f})
                DrawLineEx({cx + sx * 11, cy + sy * 11}, {cx + sx * 19, cy + sy * 19}, 2.5f, fb.headshot ? ui::kGold : ui::kInk);

    // Being hit: an arc on the side it came from, and red at the edges of the screen.
    const sim::View& view = frame.rig->view();
    for (const Feedback::Hurt& h : fb.hurts) {
        const float side = sim::wrapAngle(sim::yawOf(h.from - view.eye) - view.yaw) * RAD2DEG - 90;  // 0 is right on screen
        const float strength = 1 - h.age / 1.4f, half = 12 + std::min(16.0f, h.damage * 0.25f);
        DrawRing({cx, cy}, 118, 128, side - half, side + half, 24, ui::fade(ui::kBad, strength));
    }
    if (fb.redness > 0.01f) {
        const Color edge = ui::fade(Color{190, 24, 18, 190}, fb.redness);
        const int w = static_cast<int>(ui::width()) + 1, h = static_cast<int>(ui::height()), reach = 120;
        DrawRectangleGradientV(0, 0, w, reach, edge, BLANK);
        DrawRectangleGradientV(0, h - reach, w, reach, BLANK, edge);
        DrawRectangleGradientH(0, 0, reach, h, edge, BLANK);
        DrawRectangleGradientH(w - reach, 0, reach, h, BLANK, edge);
    }

    for (const Feedback::Number& n : fb.numbers) {
        if (sim::dot(n.position - view.eye, sim::forwardFrom(view.yaw, view.pitch)) < 0.2f) continue;  // behind you
        const sim::Vec3 above = n.position + sim::Vec3{0, 0.4f + n.age * 0.8f, 0};
        const Vector2 p = ui::fromScreen(GetWorldToScreen(gfx::rl(above), frame.camera));
        ui::text(std::to_string(static_cast<int>(std::round(n.damage))), p.x, p.y, n.headshot ? 34.0f : 26.0f,
                 ui::fade(n.headshot ? ui::kGold : ui::kInk, 1.2f - n.age / 0.9f), Align::Centre);
    }
}

// A ring that fills as you hold something, with what it is for underneath.
void drawProgress(float fraction, const std::string& what, Color c) {
    const Vector2 at{ui::width() / 2, ui::height() / 2 + 92};
    DrawRing(at, 20, 27, 0, 360, 48, Color{0, 0, 0, 150});
    DrawRing(at, 20, 27, -90, -90 + 360 * std::clamp(fraction, 0.0f, 1.0f), 48, c);
    if (!what.empty()) ui::label(what, at.x, at.y + 36, 20);
}

// Everything about bringing people back: where your team's bananas are, how a pick-up or a
// revive is going, and, while you are out, what is happening to you.
void drawRevives(const Session& session, const Icons& icons, const HudFrame& frame) {
    const sim::World& w = session.world();
    const sim::Fighter& f = session.fighter(frame.viewer);
    const Camera3D& cam = frame.camera;
    const sim::Vec3 eye{cam.position.x, cam.position.y, cam.position.z};
    const sim::Vec3 ahead = sim::normalize(sim::Vec3{cam.target.x, cam.target.y, cam.target.z} - eye);
    const auto seconds = [](float left) { return TextFormat("%.1f", static_cast<double>(std::max(0.0f, left))); };
    for (const sim::Fallen& b : w.fallen) {
        // Watching your own rescue, the line at the bottom already says what is going on.
        const bool mine = b.owner == session.me() && frame.viewer != session.me();
        const std::string name = mine ? "You" : fighterName(b.owner);
        if (session.fighter(b.owner).team != f.team) continue;
        if (b.carrier == frame.viewer) {
            if (b.held > 0) drawProgress(b.held / sim::kRevive.holdSeconds, mine ? "" : "Stay here: " + name + " is back in " + seconds(sim::kRevive.holdSeconds - b.held), ui::kGood);
            else if (!mine) ui::label("Take " + name + " to your spawn and hold them there.   Drawing a gun drops them.", ui::width() / 2, 128, 20, ui::kGold);
            continue;
        }
        if (b.picker == frame.viewer) drawProgress(b.pickup / sim::kRevive.pickupSeconds, mine ? "" : "Picking up " + name, ui::kGold);
        if (b.owner == frame.viewer) continue;  // the camera is already on it

        // A marker you can see through walls, for your own team only.
        const sim::Vec3 top = b.position + sim::Vec3{0, b.carrier >= 0 ? 1.5f : 0.75f, 0};
        if (sim::dot(top - eye, ahead) < 0.5f) continue;
        const Vector2 p = ui::fromScreen(GetWorldToScreen(gfx::rl(top), cam));
        const Color c = b.carrier >= 0 ? ui::kGood : ui::kGold;
        icons.weapon(sim::kBanana, {p.x - 16, p.y - 52, 32, 28}, c);
        ui::text(name + TextFormat("  %.0f m", static_cast<double>(sim::length(top - eye))), p.x, p.y - 22, 21, c, Align::Centre);
    }
}

// What is happening to your banana, in a line, or nothing.
std::string rescueNews(const Session& session) {
    const sim::Fallen* b = session.world().fallenOf(session.me());
    if (!b || b->carrier < 0) return "";
    const std::string who = fighterName(b->carrier);
    if (b->held > 0) return who + TextFormat(" is bringing you back: %.1f", static_cast<double>(std::max(0.0f, sim::kRevive.holdSeconds - b->held)));
    return who + " is carrying you home";
}

// ---- The corners -------------------------------------------------------------------------

// Bottom left: health as a number and a bar, and your speed.
void drawHealth(const sim::Fighter& f, const Feedback& fb) {
    constexpr float kW = 300, kH = 74, kBar = 14;
    const float x = kMargin, y = ui::height() - kMargin - kH;
    const float hp = std::max(0.0f, f.health.health), fraction = f.health.fraction();
    const Color tone = fraction < 0.3f ? ui::kBad : fraction < 0.6f ? ui::kWarn : ui::kInk;
    ui::panel(x, y, kW, kH);
    ui::text(number(hp), x + 14, y + 4, 46, tone);
    ui::caps("HP", x + 20 + ui::textWidth(number(hp), 46), y + 26, 16, ui::kDim);

    const float speed = sim::length(sim::horizontal(f.body.velocity));
    ui::text(TextFormat("%.1f m/s", static_cast<double>(speed)), x + kW - 14, y + 22, 20, speed > 9 ? ui::kGood : ui::kDim, Align::Right);

    const float bx = x + 14, by = y + kH - kBar - 10, bw = kW - 28;
    ui::bar(bx, by, bw, kBar, 1, Color{0, 0, 0, 150});
    ui::bar(bx, by, bw, kBar, fb.shownHealth / f.health.maxHealth, ui::kBad);  // what the last hit took
    ui::bar(bx, by, bw, kBar, fraction, tone);
    for (int k = 1; k < 3; ++k) DrawRectangleRec({bx + bw * static_cast<float>(k) / 3 - 1, by, 2, kBar}, Color{0, 0, 0, 130});  // every 50
    if (f.health.alive() && fraction < 1 && f.health.sinceDamage >= sim::kRegenDelay) {
        const float pulse = 0.6f + 0.4f * std::sin(static_cast<float>(GetTime()) * 6);
        DrawRectangleRec({bx + bw * fraction - 3, by - 2, 6, kBar + 4}, ui::fade(ui::kGood, pulse));
    }
}

// Bottom right: what you carry, the one in hand lit up, with its ammo above.
void drawInventory(const Scene& scene, const sim::Fighter& f, const Settings& settings) {
    struct Row { int gun; Action key; };
    const Row rows[] = {{f.primary, Action::Primary}, {f.secondary, Action::Secondary}, {sim::kBanana, Action::Melee}};

    constexpr float kW = 156, kRow = 44, kGap = 5;
    const float x = ui::width() - kMargin - kW;
    float y = ui::height() - kMargin - (kRow + kGap) * static_cast<float>(std::size(rows)) + kGap;

    if (!f.weapon().melee) {
        const bool reloading = f.gun().reloadTimer > 0;
        if (reloading) {
            ui::text("RELOADING", x + kW, y - 46, 26, ui::kDim, Align::Right);
            ui::bar(x + kW - 120, y - 14, 120, 4, 1, Color{0, 0, 0, 150});
            ui::bar(x + kW - 120, y - 14, 120, 4, 1 - f.gun().reloadTimer / f.weapon().reloadSeconds, ui::kGold);
        } else {
            const std::string magazine = "/ " + std::to_string(f.weapon().magazine);
            const bool low = f.gun().ammo <= f.weapon().magazine / 4;
            ui::text(magazine, x + kW, y - 38, 26, ui::kDim, Align::Right);
            ui::text(std::to_string(f.gun().ammo), x + kW - ui::textWidth(magazine, 26) - 8, y - 60, 54, low ? ui::kWarn : ui::kInk,
                     Align::Right);
        }
    }
    for (const Row& r : rows) {
        const bool held = r.gun == f.activeGun;
        const float strength = held ? 1.0f : 0.6f;
        ui::panel(x, y, kW, kRow, held ? ui::kPanelSolid : ui::kPanel);
        if (held) DrawRectangleRec({x, y + 8, 3, kRow - 16}, ui::kGold);
        ui::text(keyName(settings.key(r.key)), x + 12, y + 12, 20, ui::fade(ui::kDim, strength));
        scene.icons.weapon(r.gun, {x + 36, y + 6, kW - 48, kRow - 12}, ui::fade(r.gun == sim::kLongshot ? ui::kGold : WHITE, strength));
        y += kRow + kGap;
    }
}

// Top middle: the clock in a box, each team's score either side of it, and a square for each
// fighter, filled while they are up. Yours is always on the left.
void drawScore(const Session& session) {
    const sim::Match& m = *session.match();
    const float cx = ui::width() / 2, y = 12;
    constexpr float kClockW = 128, kScoreW = 76, kH = 58;
    const int mine = session.fighter(session.me()).team;
    const bool tdm = m.deathmatch(), snd = m.demolition();
    const bool planted = snd && m.charge.state == sim::Charge::State::Planted;

    ui::panel(cx - kClockW / 2, y, kClockW, kH, ui::kPanelSolid);
    ui::rule(cx - kClockW / 2, y + kH - 2, kClockW, planted ? ui::kBad : ui::kLine);
    for (int side = 0; side < 2; ++side) {
        const int team = side == 0 ? mine : 1 - mine;
        const float bx = side == 0 ? cx - kClockW / 2 - 4 - kScoreW : cx + kClockW / 2 + 4;
        const Color c = models::teamColour(team, session.myTeam());
        ui::panel(bx, y, kScoreW, kH, ui::fade(c, 0.22f));
        DrawRectangleRec({bx, y + kH - 3, kScoreW, 3}, c);
        ui::text(std::to_string(m.score[static_cast<std::size_t>(team)]), bx + kScoreW / 2, y + 4, 46, ui::kInk, Align::Centre);
        if (tdm) {  // how close each team is to the limit
            const float share = static_cast<float>(m.score[static_cast<std::size_t>(team)]) /
                                static_cast<float>(m.config.deathmatch.knockoutsToWin);
            ui::bar(bx, y + kH + 3, kScoreW, 3, 1, ui::fade(BLACK, 0.5f));
            const float filled = kScoreW * std::min(1.0f, share);
            DrawRectangleRec({side == 0 ? bx + kScoreW - filled : bx, y + kH + 3, filled, 3}, c);
        }
        // One square per fighter, outwards from the score.
        for (int k = 0; k < m.config.teamSize; ++k) {
            const float px = side == 0 ? bx - 14 - 18 * static_cast<float>(k) : bx + kScoreW + 4 + 18 * static_cast<float>(k);
            const bool up = session.fighter(team * m.config.teamSize + k).health.alive();
            if (up) DrawRectangleRec({px, y + 20, 10, 18}, c);
            else ui::frame(px, y + 20, 10, 18, ui::fade(c, 0.6f));
        }
    }
    if (session.freeRoam()) {
        ui::caps("Free roam", cx, y + 20, 18, ui::kInk, Align::Centre);
        return;
    }
    const bool picking = m.phase == sim::Phase::Countdown;
    float left = picking ? m.config.countdownSeconds - m.phaseTime
               : tdm     ? m.config.deathmatch.timeLimit - m.roundClock
                         : m.config.roundSeconds - m.roundClock;
    if (planted) left = m.charge.fuse;
    const int seconds = static_cast<int>(std::ceil(std::max(0.0f, left)));
    const Color tone = planted ? ui::kBad : picking ? ui::kGold : left < 10 ? ui::kBad : ui::kInk;
    ui::text(TextFormat("%d:%02d", seconds / 60, seconds % 60), cx, y + 2, 36, tone, Align::Centre);
    std::string below;
    if (picking) below = tdm ? "Loadout" : TextFormat("Loadout  round %d", m.round);
    else if (tdm) below = TextFormat("First to %d", m.config.deathmatch.knockoutsToWin);
    else if (planted) below = "Charge planted";
    else below = TextFormat("Round %d", m.round);
    ui::caps(below, cx, y + 40, 13, ui::kDim, Align::Centre);
    if (snd && !session.watching()) {
        const bool attacking = m.attackers() == mine;
        ui::caps(attacking ? "Attack" : "Defend", cx, y + kH + 8, 15, attacking ? ui::kGold : ui::kGood, Align::Centre);
    }

    // The Longshot: when it comes, and who has it.
    if (m.phase != sim::Phase::Live) return;
    const float note = y + kH + (snd ? 32.0f : 14.0f);
    if (m.longshot == sim::Match::Longshot::Ready) {
        ui::label("Longshot on the roof", cx, note, 20, ui::kGold);
    } else if (m.longshot == sim::Match::Longshot::Taken) {
        const sim::Fighter& f = session.fighter(m.longshotTakenBy);
        if (!f.hasLongshot() || !f.health.alive()) return;
        const bool you = m.longshotTakenBy == session.me() && !session.watching();
        ui::label(std::string(you ? "You have" : std::string(fighterName(m.longshotTakenBy)) + " has") + " the Longshot", cx, note,
                  20, models::teamColour(f.team, session.myTeam()));
    }
}

// A marker pinned to a place in the world, with a short name and how far away it is. Nothing if
// the place is behind you.
void worldMarker(const HudFrame& frame, sim::Vec3 at, const std::string& name, Color c, bool diamond = true) {
    const Camera3D& cam = frame.camera;
    const sim::Vec3 eye{cam.position.x, cam.position.y, cam.position.z};
    const sim::Vec3 ahead = sim::normalize(sim::Vec3{cam.target.x, cam.target.y, cam.target.z} - eye);
    if (sim::dot(at - eye, ahead) < 0.5f) return;
    const Vector2 p = ui::fromScreen(GetWorldToScreen(gfx::rl(at), cam));
    if (diamond) {
        DrawPoly({p.x, p.y - 30}, 4, 15, 45, ui::fade(ui::kPanelSolid, 0.85f));
        DrawPolyLinesEx({p.x, p.y - 30}, 4, 15, 45, 2, c);
    }
    ui::caps(name, p.x, p.y - 38, 16, c, Align::Centre);
    ui::text(TextFormat("%.0f m", static_cast<double>(sim::length(at - eye))), p.x, p.y - 8, 16, ui::fade(c, 0.85f), Align::Centre);
}

// Search and destroy: the sites, the charge, and how a plant or a defuse is going.
void drawObjective(const Session& session, const HudFrame& frame) {
    const sim::Match& m = *session.match();
    const sim::Charge& c = m.charge;
    const int team = session.fighter(frame.viewer).team;
    const bool attacking = team == m.attackers();
    const char* siteNames[] = {"A", "B"};
    if (c.state != sim::Charge::State::Planted)
        for (int k = 0; k < 2; ++k)
            worldMarker(frame, m.map.siteSpot(k) + sim::Vec3{0, 2.2f, 0}, siteNames[k], attacking ? ui::kGold : ui::kGood);
    if (c.state == sim::Charge::State::Planted) {
        worldMarker(frame, c.position + sim::Vec3{0, 1.0f, 0}, TextFormat("Charge  %.0f", static_cast<double>(std::ceil(c.fuse))), ui::kBad);
    } else if (c.state == sim::Charge::State::Dropped && attacking) {
        worldMarker(frame, c.position + sim::Vec3{0, 0.8f, 0}, "Charge", ui::kGold);
    } else if (c.state == sim::Charge::State::Carried && attacking && c.carrier != frame.viewer) {
        const sim::Fighter& carrier = session.fighter(c.carrier);
        worldMarker(frame, carrier.body.eye() + sim::Vec3{0, 0.5f, 0}, fighterName(c.carrier), ui::kGold, false);
    }
    // Your own hands on it: a ring that fills.
    if (c.worker == frame.viewer) {
        const bool planting = c.state == sim::Charge::State::Carried;
        const float need = planting ? m.config.demolition.plantSeconds : m.config.demolition.defuseSeconds;
        drawProgress(c.progress / need, planting ? "Planting" : "Defusing", planting ? ui::kGold : ui::kGood);
    }
    if (c.state == sim::Charge::State::Carried && c.carrier == frame.viewer && c.worker < 0)
        ui::label("You have the charge: plant it on A or B", ui::width() / 2, ui::height() - 118, 20, ui::kGold);
}

// Top right: who got whom, and with what. A skull marks a headshot.
void drawFeed(const Session& session, const Icons& icons) {
    const sim::Match& m = *session.match();
    constexpr float kRow = 32, kSize = 21, kSpace = 10;
    const auto name = [&](int i) { return i == session.me() && !session.watching() ? std::string("You") : fighterName(i); };
    float y = 16;
    int shown = 0;
    for (auto it = m.feed.rbegin(); it != m.feed.rend() && shown < 5 && m.matchTime - it->time < 6; ++it, ++shown) {
        const float strength = std::min(1.0f, (6 - (m.matchTime - it->time)) * 2);
        const bool pickup = it->victim < 0;
        const Vector2 gun = icons.weaponSize(it->gun, 72, 22);
        const Vector2 skull = icons.headshotSize(44, 28);
        const Color tone = it->revived ? ui::kGood : it->gun == sim::kLongshot ? ui::kGold : WHITE;
        const std::string who = name(it->attacker) + (it->revived ? std::string(" brought back") : pickup ? std::string(" took") : ""), victim = pickup ? "" : name(it->victim);
        const float width = ui::textWidth(who, kSize) + kSpace + gun.x + (it->headshot ? kSpace + skull.x : 0) +
                            (pickup ? 0 : kSpace + ui::textWidth(victim, kSize));
        float x = ui::width() - kMargin - width;
        ui::panel(x - 12, y, width + 24, kRow, ui::fade(ui::kPanel, strength));
        DrawRectangleRec({x - 12, y, 3, kRow}, ui::fade(models::teamColour(m.teamOf(it->attacker), session.myTeam()), strength));
        ui::text(who, x, y + 5, kSize, ui::fade(models::teamColour(m.teamOf(it->attacker), session.myTeam()), strength));
        x += ui::textWidth(who, kSize) + kSpace;
        icons.weapon(it->gun, {x, y, gun.x, kRow}, ui::fade(tone, strength));
        x += gun.x + kSpace;
        if (it->headshot) {
            icons.headshot({x, y + (kRow - skull.y) / 2, skull.x, skull.y}, ui::fade(WHITE, strength));
            x += skull.x + kSpace;
        }
        if (!pickup) ui::text(victim, x, y + 5, kSize, ui::fade(models::teamColour(m.teamOf(it->victim), session.myTeam()), strength));
        y += kRow + 4;
    }
}

// Tab: everyone's match so far, in a table with a band across the top.
void drawScoreboard(const Session& session) {
    const sim::Match& m = *session.match();
    constexpr float kW = 660, kRow = 36, kHead = 52;
    const float x = (ui::width() - kW) / 2, y = 130;
    const float h = kHead + 30 + 6 * kRow + 20;
    ui::cutPanel(x, y, kW, h, ui::kPanelSolid, 18);
    DrawRectangleRec({x, y, kW - 18, 4}, ui::kGold);
    ui::caps(sim::modeName(m.config.mode), x + 24, y + 18, 22, ui::kInk);
    const int mine = session.fighter(session.me()).team;
    ui::text(TextFormat("%d : %d", m.score[static_cast<std::size_t>(mine)], m.score[static_cast<std::size_t>(1 - mine)]), x + kW - 24,
             y + 14, 28, ui::kInk, Align::Right);
    const float columns[] = {x + 420, x + 520, x + kW - 24};
    const char* titles[] = {"Kills", "Deaths", "Damage"};
    for (int c = 0; c < 3; ++c) ui::caps(titles[c], columns[c], y + kHead + 6, 13, ui::kDim, Align::Right);
    float at = y + kHead + 30;
    for (const int team : {mine, 1 - mine}) {
        for (int k = 0; k < m.config.teamSize; ++k) {
            const int i = team * m.config.teamSize + k;
            const sim::Fighter& f = session.fighter(i);
            const Color c = models::teamColour(team, session.myTeam());
            const float strength = f.health.alive() ? 1.0f : 0.5f;
            ui::panel(x + 12, at, kW - 24, kRow - 4, ui::fade(c, i == session.me() ? 0.22f : 0.1f));
            DrawRectangleRec({x + 12, at, 3, kRow - 4}, c);
            ui::text(fighterName(i) + std::string(i == session.me() && !session.watching() ? "  (you)" : ""), x + 28, at + 4, 22,
                     ui::fade(ui::kInk, strength));
            if (m.demolition() && m.charge.state == sim::Charge::State::Carried && m.charge.carrier == i && team == mine)
                ui::caps("Charge", x + 260, at + 8, 13, ui::kGold);
            ui::text(std::to_string(f.stats.kills), columns[0], at + 4, 22, ui::kInk, Align::Right);
            ui::text(std::to_string(f.stats.deaths), columns[1], at + 4, 22, ui::kInk, Align::Right);
            ui::text(std::to_string(static_cast<int>(f.stats.damageDealt)), columns[2], at + 4, 22, ui::kInk, Align::Right);
            at += kRow;
        }
        at += 10;
    }
}

// ---- Announcements -----------------------------------------------------------------------

// What the round is about before it starts, and how it ended: a band across the middle of the
// screen with thin rules above and below.
void drawRoundBanner(const Session& session, bool choosing) {
    const sim::Match& m = *session.match();
    const float cx = ui::width() / 2;
    const int mine = session.fighter(session.me()).team;
    if (m.phase == sim::Phase::Countdown && !choosing && !session.freeRoam()) {
        std::string line;
        if (m.deathmatch())
            line = TextFormat("First team to %d knockouts. You come back at your spawn.", m.config.deathmatch.knockoutsToWin);
        else if (m.demolition())
            line = m.attackers() == mine ? "Attack: take the charge to A or B and plant it."
                                         : "Defend: stop the plant, or defuse the charge.";
        else
            line = TextFormat("First team to %d rounds. Out of time, more health wins.", m.config.roundsToWin);
        ui::label(line, cx, 104, 20);
    }
    if (m.phase != sim::Phase::RoundOver && m.phase != sim::Phase::MatchOver) return;

    const auto score = [&](int team) { return m.score[static_cast<std::size_t>(team)]; };
    const bool over = m.phase == sim::Phase::MatchOver, won = over ? score(mine) > score(1 - mine) : m.lastWinner == mine;
    const bool drawn = over ? score(mine) == score(1 - mine) : m.lastWinner < 0;
    const char* head = over ? (drawn ? "Draw" : won ? "Victory" : "Defeat") : drawn ? "Round drawn" : won ? "Round won" : "Round lost";
    const char* why = "";
    switch (m.lastEnd) {
    case sim::RoundEnd::Elimination: why = "Team eliminated"; break;
    case sim::RoundEnd::Time:
        why = m.deathmatch() ? "Out of time: more knockouts wins" : m.demolition() ? "Out of time: the charge was never planted"
                                                                                  : "Out of time: more health left wins";
        break;
    case sim::RoundEnd::Detonated: why = "The charge went off"; break;
    case sim::RoundEnd::Defused: why = "The charge was defused"; break;
    case sim::RoundEnd::KnockoutLimit: why = TextFormat("First to %d knockouts", m.config.deathmatch.knockoutsToWin); break;
    default: why = "Nobody left standing"; break;
    }
    const Color tone = drawn ? ui::kInk : won ? ui::kGold : ui::kBad;
    const float y = 196, h = 118;
    const int w = static_cast<int>(ui::width()) + 1;
    DrawRectangleGradientH(0, static_cast<int>(y), w / 2, static_cast<int>(h), BLANK, ui::kPanelSolid);
    DrawRectangleGradientH(w / 2, static_cast<int>(y), w / 2 + 1, static_cast<int>(h), ui::kPanelSolid, BLANK);
    DrawRectangleGradientH(static_cast<int>(cx) - 260, static_cast<int>(y), 260, 2, BLANK, tone);
    DrawRectangleGradientH(static_cast<int>(cx), static_cast<int>(y), 260, 2, tone, BLANK);
    DrawRectangleGradientH(static_cast<int>(cx) - 260, static_cast<int>(y + h - 2), 260, 2, BLANK, ui::kLine);
    DrawRectangleGradientH(static_cast<int>(cx), static_cast<int>(y + h - 2), 260, 2, ui::kLine, BLANK);
    ui::caps(head, cx, y + 14, 58, tone, Align::Centre);
    ui::text(over ? TextFormat("%d - %d     Press Enter to play again", score(mine), score(1 - mine)) : why, cx, y + 80, 24, ui::kInk,
             Align::Centre);
}

// Team deathmatch: how long until you are back, and while you are still guarded.
void drawDeathmatch(const Session& session, const Settings& settings, const Feedback&) {
    const sim::Match& m = *session.match();
    const sim::Fighter& me = session.fighter(session.me());
    const float cx = ui::width() / 2;
    if (!me.health.alive() && m.phase == sim::Phase::Live)
        ui::caps(TextFormat("Back in %.1f", static_cast<double>(std::max(0.0f, m.respawnIn(session.me())))), cx, ui::height() / 2 - 60, 30,
                 ui::kInk, Align::Centre);
    if (me.health.alive() && me.health.guard > 0)
        ui::label(TextFormat("Protected %.1f s: shooting ends it", static_cast<double>(me.health.guard)), cx, ui::height() - 118, 20,
                  ui::kGood);
    else if (me.health.alive() && m.phase == sim::Phase::Live && m.canChoose(session.me()) && settings.key(Action::Loadout) > 0)
        ui::label(std::string("[") + keyName(settings.key(Action::Loadout)) + "] Change loadout", cx, ui::height() - 118, 20);
    // A whole team down at once.
    if (m.wipedTeam >= 0 && m.matchTime - m.wipedAt < 2.5f) {
        const bool theirs = m.wipedTeam != me.team;
        ui::caps(theirs ? "Squad wiped" : "Your squad is down", cx, 150, 34, theirs ? ui::kGold : ui::kBad, Align::Centre);
    }
}

// A monkey face in a ring, with a banana round it for each of your kills this round.
void drawKillBanner(const Feedback& fb) {
    if (fb.bannerKills <= 0 || fb.bannerAge > 2.6f) return;
    // Small and low, so it never covers what you are aiming at. Overshoots, then settles.
    constexpr float kSize = 0.78f;
    const float t = fb.bannerAge, s = kSize * (t < 0.12f ? 1.35f - 2.9f * t : 1.0f);
    const float strength = std::clamp((2.6f - t) / 0.5f, 0.0f, 1.0f);
    const auto tint = [&](Color c) { return ui::fade(c, strength); };
    const Vector2 c{ui::width() / 2, ui::height() * 0.8f};
    const auto at = [&](float x, float y) { return Vector2{c.x + x * s, c.y + y * s}; };
    const auto disc = [&](float x, float y, float r, Color colour) { DrawCircleV(at(x, y), r * s, tint(colour)); };

    disc(0, 0, 58, {14, 18, 26, 200});
    DrawRing(c, 54 * s, 59 * s, 0, 360, 64, tint(ui::kGold));

    // The monkey: ears, head, a pale face, eyes behind round glasses, a nose and a smile.
    const Color fur{124, 80, 48, 255}, skin{234, 198, 160, 255}, dark{40, 26, 22, 255}, frames{26, 26, 30, 255};
    for (const float side : {-1.0f, 1.0f}) {
        disc(side * 30, -4, 12, fur);
        disc(side * 30, -4, 7, skin);
    }
    disc(0, -2, 28, fur);
    for (const float side : {-1.0f, 1.0f}) disc(side * 10, -7, 11, skin);
    DrawEllipse(static_cast<int>(c.x), static_cast<int>(c.y + 10 * s), 17 * s, 12 * s, tint(skin));
    for (const float side : {-1.0f, 1.0f}) {
        disc(side * 10, -7, 3.2f, dark);
        DrawRing(at(side * 10, -7), 8 * s, 10.5f * s, 0, 360, 32, tint(frames));
        disc(side * 3, 6, 1.8f, dark);
    }
    DrawLineEx(at(-2, -7), at(2, -7), 2.5f * s, tint(frames));
    DrawRing(at(0, 9), 6 * s, 8 * s, 20, 160, 16, tint(dark));

    // Bananas, left, top and right, following the rim. The newest one grows in.
    static const float places[] = {180, 270, 360};
    for (int k = 0; k < std::min(fb.bannerKills, 3); ++k) {
        const float grow = k == fb.bannerKills - 1 ? std::clamp(t / 0.18f, 0.0f, 1.0f) : 1.0f;
        const float r = (75 + 14 * (1 - grow)) * s, middle = places[k], half = 24 * grow;
        DrawRing(c, r - 7 * s, r + 7 * s, middle - half, middle + half, 24, tint({246, 206, 62, 255}));
        DrawRing(c, r - 9 * s, r + 9 * s, middle - half * 0.55f, middle + half * 0.55f, 16, tint({246, 206, 62, 255}));
        DrawRing(c, r - 9 * s, r - 4 * s, middle - half * 0.8f, middle + half * 0.8f, 20, tint({220, 172, 40, 255}));
        for (const float end : {middle - half, middle + half})
            DrawCircleV({c.x + std::cos(end * DEG2RAD) * r, c.y + std::sin(end * DEG2RAD) * r}, 4.5f * s, tint({92, 66, 32, 255}));
    }
    ui::text(fb.bannerKills >= 3 ? "CLEAN SWEEP" : fb.bannerKills == 2 ? "DOUBLE" : "TAKEDOWN", c.x, c.y + 66, 30, tint(ui::kGold),
             Align::Centre);
    ui::text(fb.bannerVictim, c.x, c.y + 96, 20, tint(ui::kInk), Align::Centre);
}

void drawKeyHints(const Settings& s) {
    const auto k = [&](Action a) { return std::string(keyName(s.key(a))); };
    const std::string lines[] = {
        k(Action::Sprint) + " sprint    " + k(Action::Slide) + " slide    " + k(Action::Jump) + " or wheel down jump    " +
            k(Action::Use) + " doors, ropes, pick up    " + k(Action::Reload) + " reload    " + k(Action::Loadout) + " loadout",
        "Air strafe: hold left or right and turn the mouse the same way.   Tap strafe: tap forward (or wheel up) in the air and turn.",
        "Wall bounce: jump just after hitting a wall in the air.   Mantle jump: jump near the top of a climb, with "
        "crouch as well to superglide.",
        "Tab scores    P spray pattern    H hide this    F3 debug    Esc pause"};
    float y = ui::height() - 210, w = 0;
    for (const std::string& l : lines) w = std::max(w, ui::textWidth(l, 18));
    ui::panel(kMargin, y - 8, w + 24, 4 * 22 + 12);
    for (const std::string& l : lines) {
        ui::text(l, kMargin + 12, y, 18);
        y += 22;
    }
}

}  // namespace

void drawHud(const Session& session, const Feedback& fb, const Scene& scene, const Settings& settings, const HudFrame& frame) {
    const sim::Fighter& f = session.fighter(frame.viewer);
    const sim::Match* match = session.match();
    const bool spectating = frame.viewer != session.me();
    const float cx = ui::width() / 2;

    if (frame.rig->scoped()) drawScope(frame.rig->scopeClear());
    else if (!frame.rig->sighted() && f.health.alive() && !frame.choosing) drawCrosshair(f);
    if (frame.showPattern && !f.weapon().melee) drawPattern(f, frame.camera.fovy);
    drawHitFeedback(fb, frame);

    if (f.health.alive() || !match) {  // a banana has neither
        drawHealth(f, fb);
        drawInventory(scene, f, settings);
    }
    if (match) {
        if (match->phase == sim::Phase::Live && !frame.choosing) drawRevives(session, scene.icons, frame);
        if (match->demolition() && match->phase == sim::Phase::Live && !frame.choosing) drawObjective(session, frame);
        if (match->deathmatch() && !session.watching() && !frame.choosing) drawDeathmatch(session, settings, fb);
        drawScore(session);
        drawFeed(session, scene.icons);
        drawRoundBanner(session, frame.choosing);
    }
    if (settings.help && !frame.choosing && !session.watching()) drawKeyHints(settings);
    if (!frame.choosing) drawKillBanner(fb);
    if (fb.techAge < 1.1f && !frame.choosing)
        ui::text(fb.tech, cx, ui::height() / 2 + 66, 32 + 50 * std::max(0.0f, 0.15f - fb.techAge), ui::fade(ui::kGood, 1.3f - fb.techAge),
                 Align::Centre);
    if (!frame.prompt.empty()) ui::label(frame.prompt, cx, ui::height() / 2 + 40, 22);

    if (!session.fighter(session.me()).health.alive() && !session.watching()) {
        const float y = ui::height() - 150;
        const std::string news = rescueNews(session);
        if (!news.empty()) ui::label(news, cx, y, 26, ui::kGood);
        else if (!fb.deathNote.empty()) ui::label(fb.deathNote, cx, y, 26, ui::kBad);
        if (spectating) ui::label(TextFormat("Watching %s    Click to switch", fighterName(frame.viewer)), cx, y + 38, 20);
        else if (!match) ui::label("Respawning...", cx, y + 38, 20);
    }
    if (frame.scoreboard && match) drawScoreboard(session);
}

// ---- Loadout menu ------------------------------------------------------------------------
//
// A grid of weapon tiles on the left, one column for sidearms and one for primaries, with the
// banana in a strip underneath. Hovering a tile fills the panel on the right with how that
// weapon works. Clicking a tile carries it. Weapons are free, so there are no prices.

namespace {

constexpr int kSidearms[] = {sim::kPeashooter, sim::kSawnOff, sim::kHandCannon};
constexpr int kPrimaries[] = {sim::kSmg, sim::kScattergun, sim::kCarbine};

// How a weapon is used, in the player's terms. The numbers under it come from the weapon
// itself, so they stay right when a weapon is tuned; keep this text free of numbers.
const char* howItWorks(int gun) {
    switch (gun) {
    case sim::kCarbine:
        return "Fully automatic, with a spray that is the same every time: it climbs, drifts right, then "
               "swings back left. Learn it and it stays on target across the yard and roof to roof.";
    case sim::kSmg:
        return "Fully automatic and very fast, with a zigzag spray. Strong inside the Packhouse, on the "
               "stairs and round corners, but its damage drops off quickly with distance.";
    case sim::kScattergun:
        return "A pump shotgun. Each blast fires its pellets in the same ring every time, so close up it "
               "is about aim, not luck. One blast never kills from full health: follow it with a second.";
    case sim::kPeashooter:
        return "A light sidearm that fires once per click. Tap it slowly and it barely kicks; click "
               "fast and the shots walk upwards. Headshots make it a real threat.";
    case sim::kSawnOff:
        return "Two barrels with a wide spread, then a long reload. Deadly at arm's length, useless "
               "across a room. Fire both, then get out of sight to reload.";
    case sim::kHandCannon:
        return "A heavy pistol, one shot per click. Standing still it is exact, and a headshot kills "
               "from full health. Every step you take while shooting throws the shot wide, aimed or not.";
    case sim::kBanana:
        return "Always carried and never runs out. Swing at anyone within reach in front of you. Holding "
               "it is also the fastest way to run, so put your gun away to cross open ground.";
    default: return "";
    }
}

const char* kindOf(const sim::WeaponDef& def) {
    if (def.melee) return "MELEE";
    const char* slot = def.slot == sim::Slot::Secondary ? "SIDEARM" : "PRIMARY";
    const char* fire = def.pellets > 1 ? (def.semiAuto ? "SHOTGUN, ONE PER CLICK" : "PUMP SHOTGUN")
                     : def.semiAuto      ? "ONE SHOT PER CLICK"
                                         : "AUTOMATIC";
    return TextFormat("%s  /  %s", slot, fire);
}

// One labelled bar, 0 to 1, for comparing weapons at a glance.
void statBar(const char* name, float fraction, float x, float y, float w) {
    ui::text(name, x, y, 18, ui::kDim);
    const float bx = x + 110, bw = w - 110;
    DrawRectangleRec({bx, y + 6, bw, 8}, Color{255, 255, 255, 30});
    ui::bar(bx, y + 6, bw, 8, fraction, ui::kGold);
}

// The right-hand panel: everything about one weapon.
void drawDetails(const Scene& scene, int gun, float x, float y, float w, float h) {
    ui::panel(x, y, w, h, Color{22, 30, 40, 240});
    ui::rule(x, y, w, ui::kGold);
    const sim::WeaponDef& def = sim::weaponAt(gun);
    const float pad = 20, inner = w - 2 * pad;
    float at = y + pad;
    ui::caps(kindOf(def), x + pad, at, 12, ui::kGold);
    ui::caps(def.name, x + pad, at += 20, 32, ui::kInk);
    scene.icons.weapon(gun, {x + pad, at += 44, inner, 92}, WHITE);
    at += 104;

    // Bars, scaled against the guns you can choose. The banana has no bars but run speed.
    const auto most = [](auto value) {
        float best = 0;
        for (const int g : kSidearms) best = std::max(best, value(sim::weaponAt(g)));
        for (const int g : kPrimaries) best = std::max(best, value(sim::weaponAt(g)));
        return best;
    };
    const auto perPull = [](const sim::WeaponDef& d) { return d.damage * static_cast<float>(d.pellets); };
    const auto rate = [](const sim::WeaponDef& d) { return d.roundsPerMinute; };
    const auto reach = [](const sim::WeaponDef& d) { return d.falloffStart; };
    if (!def.melee) {
        statBar("Damage", perPull(def) / most(perPull), x + pad, at, inner);
        statBar("Fire rate", rate(def) / most(rate), x + pad, at += 24, inner);
        statBar("Range", reach(def) / most(reach), x + pad, at += 24, inner);
        at += 24;
    }
    // Mobility: 0.8x is an empty bar, 1.15x (the banana) a full one.
    statBar("Mobility", (def.runSpeed - 0.8f) / 0.35f, x + pad, at, inner);
    at += 34;

    // The numbers, worked out from the weapon so they match the game.
    const auto row = [&](const char* name, const std::string& value) {
        ui::text(name, x + pad, at, 18, ui::kDim);
        ui::text(value, x + w - pad, at, 18, ui::kInk, Align::Right);
        at += 23;
    };
    if (def.melee) {
        row("Damage", TextFormat("%.0f a hit", static_cast<double>(sim::kMelee.damage)));
        row("To knock out", TextFormat("%d hits", static_cast<int>(std::ceil(sim::kMaxHealth / sim::kMelee.damage))));
        row("Reach", TextFormat("%.1f m", static_cast<double>(sim::kMelee.range)));
        row("Swings", TextFormat("one every %.1f s", static_cast<double>(sim::kMelee.interval)));
    } else {
        const float body = perPull(def), head = body * def.headMultiplier;
        const char* unit = def.pellets > 1 ? "blasts" : "shots";
        if (def.pellets > 1) row("Damage", TextFormat("%d pellets of %.0f", def.pellets, static_cast<double>(def.damage)));
        else row("Damage", TextFormat("%.0f, head %.0f", static_cast<double>(body), static_cast<double>(head)));
        row(def.pellets > 1 ? "To knock out, close" : "To knock out",
            TextFormat("%d %s, %d to the head", static_cast<int>(std::ceil(sim::kMaxHealth / body)), unit,
                       static_cast<int>(std::ceil(sim::kMaxHealth / head))));
        row("Full damage to", TextFormat("%.0f m, then %.0f%%", static_cast<double>(def.falloffStart),
                                         static_cast<double>(def.falloffMinimum * 100)));
        row("Magazine", TextFormat("%d, reload %.1f s", def.magazine, static_cast<double>(def.reloadSeconds)));
    }
    ui::paragraph(howItWorks(gun), x + pad, at + 10, inner, 18, ui::kDim);
}

}  // namespace

int drawLoadoutMenu(const Session& session, const Scene& scene, const Settings& settings, int preview) {
    const sim::Fighter& f = session.fighter(session.me());
    constexpr float kTileW = 236, kTileH = 90, kGap = 12, kPad = 24, kDetailW = 380, kMeleeH = 58;
    constexpr float kGridW = 2 * kTileW + kGap, kGridH = 3 * kTileH + 2 * kGap;
    constexpr float kW = kPad + kGridW + kPad + kDetailW + kPad;
    constexpr float kTop = 74, kH = kTop + 28 + kGridH + 18 + 28 + kMeleeH + 48;
    const float x = (ui::width() - kW) / 2, y = 104;  // below the round clock
    ui::cutPanel(x, y, kW, kH, ui::kPanelSolid, 22);
    DrawRectangleRec({x, y, kW - 22, 4}, ui::kGold);
    ui::caps("Loadout", x + kPad, y + 18, 36, ui::kInk);
    ui::text("Free: pick a sidearm and a primary", x + kPad + kGridW, y + 30, 20, ui::kDim, Align::Right);

    const Vector2 mouse = ui::mouse();
    int hovered = -1, clicked = -1;
    const auto tile = [&](int gun, Rectangle r, bool choosable) {
        const bool carried = !choosable || gun == f.stowedPrimary || gun == f.secondary;
        const bool hover = CheckCollisionPointRec(mouse, r) || gun == preview;
        if (hover) hovered = gun;
        ui::panel(r.x, r.y, r.width, r.height, hover ? ui::kRaised : Color{22, 30, 40, 235});
        if (carried) {
            // Carried: a yellow frame round the tile and a strip down its left edge.
            ui::frame(r.x, r.y, r.width, r.height, ui::kGold, 2);
            DrawRectangleRec({r.x, r.y, 4, r.height}, ui::kGold);
            ui::caps(choosable ? "Equipped" : "Always", r.x + r.width - 12, r.y + r.height - 22, 12, ui::kGold, Align::Right);
        } else if (hover) {
            ui::frame(r.x, r.y, r.width, r.height, ui::kLine, 1);
        }
        // The icon sits above the name, except in the wide banana strip, where it has the middle to itself.
        const float iconH = r.height - (choosable ? 34.0f : 12.0f), iconW = std::min(r.width - 28, 2.5f * kTileH);
        scene.icons.weapon(gun, {r.x + (r.width - iconW) / 2, r.y + 6, iconW, iconH}, hover || carried ? WHITE : Color{210, 214, 222, 235});
        ui::text(sim::weaponAt(gun).name, r.x + 14, r.y + r.height - 28, 20, carried ? ui::kGold : ui::kInk);
        if (choosable && !carried && hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = gun;
    };

    const float gx = x + kPad, gy = y + kTop;
    ui::caps("Sidearms", gx, gy, 14, ui::kDim);
    ui::caps("Primary", gx + kTileW + kGap, gy, 14, ui::kDim);
    for (int row = 0; row < 3; ++row) {
        const float ty = gy + 28 + static_cast<float>(row) * (kTileH + kGap);
        tile(kSidearms[row], {gx, ty, kTileW, kTileH}, true);
        tile(kPrimaries[row], {gx + kTileW + kGap, ty, kTileW, kTileH}, true);
    }
    const float my = gy + 28 + kGridH + 18;
    ui::caps("Melee", gx, my, 14, ui::kDim);
    tile(sim::kBanana, {gx, my + 28, kGridW, kMeleeH}, false);

    // The panel on the right: the weapon under the cursor, or else your primary.
    const int shown = hovered >= 0 ? hovered : f.stowedPrimary;
    const float dx = gx + kGridW + kPad;
    drawDetails(scene, shown, dx, y + 18, kDetailW, kH - 18 - 48);

    ui::text("Point at a weapon to see how it works.   " + std::string(keyName(settings.key(Action::Loadout))) + " or Esc to close.",
             x + kW / 2, y + kH - 36, 20, ui::kDim, Align::Centre);
    return clicked;
}
