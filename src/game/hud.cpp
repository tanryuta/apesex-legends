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

// ---- The corners -------------------------------------------------------------------------

// Bottom left: health as a number and a bar, and your speed.
void drawHealth(const sim::Fighter& f, const Feedback& fb) {
    constexpr float kW = 300, kH = 74, kBar = 14;
    const float x = kMargin, y = ui::height() - kMargin - kH;
    const float hp = std::max(0.0f, f.health.health), fraction = f.health.fraction();
    const Color tone = fraction < 0.3f ? ui::kBad : fraction < 0.6f ? ui::kWarn : ui::kInk;
    ui::panel(x, y, kW, kH);
    ui::text(number(hp), x + 14, y + 4, 46, tone);
    ui::text("HP", x + 20 + ui::textWidth(number(hp), 46), y + 24, 20, ui::kDim);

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
    std::vector<Row> rows;
    if (f.carryingLongshot) rows.push_back({sim::kLongshot, Action::Longshot});
    rows.push_back({f.primary, Action::Primary});
    rows.push_back({f.secondary, Action::Secondary});
    rows.push_back({sim::kBanana, Action::Melee});

    constexpr float kW = 270, kRow = 44, kGap = 5;
    const float x = ui::width() - kMargin - kW;
    float y = ui::height() - kMargin - (kRow + kGap) * static_cast<float>(rows.size()) + kGap;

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
        if (r.gun >= 0) {
            scene.drawIcon(r.gun, {x + 34, y + 4, 100, kRow - 8}, ui::fade(WHITE, strength));
            ui::text(sim::weaponAt(r.gun).name, x + kW - 14, y + 11, 22,
                     ui::fade(r.gun == sim::kLongshot ? ui::kGold : ui::kInk, strength), Align::Right);
        } else {
            ui::text("No primary", x + kW - 14, y + 11, 22, ui::fade(ui::kDim, 0.6f), Align::Right);
        }
        y += kRow + kGap;
    }
}

// Top middle: the score, who is left, and the clock.
void drawScore(const Session& session) {
    const sim::Match& m = *session.match();
    const float cx = ui::width() / 2, y = 14;
    const int mine = session.fighter(session.me()).team;
    ui::panel(cx - 190, y, 380, 64);
    for (int side = 0; side < 2; ++side) {
        const int team = side == 0 ? mine : 1 - mine;  // yours is always on the left
        const float s = side == 0 ? -1.0f : 1.0f;
        const Color c = models::teamColour(team);
        ui::text(std::to_string(m.score[static_cast<std::size_t>(team)]), cx + s * 158, y + 5, 52, c, Align::Centre);
        for (int k = 0; k < m.config.teamSize; ++k) {
            const Vector2 pip{cx + s * (78 + 22 * static_cast<float>(k)), y + 32};
            if (session.fighter(team * m.config.teamSize + k).health.alive()) DrawCircleV(pip, 7, c);
            else DrawRing(pip, 5, 7, 0, 360, 24, ui::fade(c, 0.5f));
        }
    }
    if (session.freeRoam()) {
        ui::text("FREE ROAM", cx, y + 20, 26, ui::kInk, Align::Centre);
        return;
    }
    const bool buying = m.phase == sim::Phase::Countdown;
    const float left = std::max(0.0f, buying ? m.config.countdownSeconds - m.phaseTime : m.config.roundSeconds - m.roundClock);
    const int seconds = static_cast<int>(std::ceil(left));
    ui::text(TextFormat("%d:%02d", seconds / 60, seconds % 60), cx, y + 3, 38,
             buying ? ui::kGold : left < 10 ? ui::kBad : ui::kInk, Align::Centre);
    ui::text(TextFormat(buying ? "BUY  ROUND %d" : "ROUND %d", m.round), cx, y + 40, 18, ui::kDim, Align::Centre);

    // The Longshot: when it comes, and who has it.
    if (m.phase != sim::Phase::Live) return;
    if (m.longshot == sim::Match::Longshot::Ready) {
        ui::label("Longshot on the roof", cx, y + 74, 20, ui::kGold);
    } else if (m.longshot == sim::Match::Longshot::Taken) {
        const sim::Fighter& f = session.fighter(m.longshotTakenBy);
        if (!f.carryingLongshot || !f.health.alive()) return;
        const bool you = m.longshotTakenBy == session.me() && !session.watching();
        ui::label(std::string(you ? "You have" : std::string(fighterName(m.longshotTakenBy)) + " has") + " the Longshot", cx, y + 74,
                  20, models::teamColour(f.team));
    }
}

// Top right: who got whom.
void drawFeed(const Session& session) {
    const sim::Match& m = *session.match();
    const auto name = [&](int i) { return i == session.me() && !session.watching() ? std::string("You") : fighterName(i); };
    float y = 16;
    int shown = 0;
    for (auto it = m.feed.rbegin(); it != m.feed.rend() && shown < 5 && m.matchTime - it->time < 6; ++it, ++shown) {
        const float strength = std::min(1.0f, (6 - (m.matchTime - it->time)) * 2);
        const bool pickup = it->victim < 0;
        const std::string who = name(it->attacker), victim = pickup ? "" : name(it->victim);
        const std::string how = pickup ? "took the Longshot" : sim::weaponAt(it->gun).name + (it->headshot ? " headshot" : "");
        constexpr float kSize = 21, kSpace = 10;
        const float a = ui::textWidth(who, kSize), b = ui::textWidth(how, kSize), c = ui::textWidth(victim, kSize);
        float x = ui::width() - kMargin - a - b - c - 2 * kSpace;
        ui::panel(x - 12, y, a + b + c + 2 * kSpace + 24, 28, ui::fade(ui::kPanel, strength));
        ui::text(who, x, y + 3, kSize, ui::fade(models::teamColour(m.teamOf(it->attacker)), strength));
        ui::text(how, x += a + kSpace, y + 3, kSize, ui::fade(it->headshot || pickup ? ui::kGold : ui::kDim, strength));
        if (!pickup) ui::text(victim, x + b + kSpace, y + 3, kSize, ui::fade(models::teamColour(m.teamOf(it->victim)), strength));
        y += 32;
    }
}

// Tab: everyone's match so far.
void drawScoreboard(const Session& session) {
    const sim::Match& m = *session.match();
    constexpr float kW = 640, kRow = 34;
    const float x = (ui::width() - kW) / 2, y = 140;
    ui::panel(x, y, kW, 60 + 7 * kRow, ui::kPanelSolid);
    const float columns[] = {x + 330, x + 410, x + 520, x + kW - 24};
    const char* titles[] = {"KILLS", "DEATHS", "DAMAGE", "CREDITS"};
    for (int c = 0; c < 4; ++c) ui::text(titles[c], columns[c], y + 14, 18, ui::kDim, Align::Right);
    const int mine = session.fighter(session.me()).team;
    float at = y + 42;
    for (const int team : {mine, 1 - mine}) {
        for (int k = 0; k < m.config.teamSize; ++k) {
            const int i = team * m.config.teamSize + k;
            const sim::Fighter& f = session.fighter(i);
            const Color c = ui::fade(models::teamColour(team), f.health.alive() ? 1.0f : 0.5f);
            if (i == session.me()) DrawRectangleRec({x + 8, at - 2, kW - 16, kRow - 2}, Color{255, 255, 255, 18});
            ui::text(fighterName(i) + std::string(i == session.me() && !session.watching() ? " (you)" : ""), x + 24, at + 2, 24, c);
            ui::text(std::to_string(f.stats.kills), columns[0], at + 2, 24, ui::kInk, Align::Right);
            ui::text(std::to_string(f.stats.deaths), columns[1], at + 2, 24, ui::kInk, Align::Right);
            ui::text(std::to_string(static_cast<int>(f.stats.damageDealt)), columns[2], at + 2, 24, ui::kInk, Align::Right);
            // The other team's money is theirs to know.
            const std::string money = team == mine ? "$" + std::to_string(m.credits[static_cast<std::size_t>(i)]) : "-";
            ui::text(money, columns[3], at + 2, 24, team == mine ? ui::kGood : ui::kDim, Align::Right);
            at += kRow;
        }
        at += 14;
    }
}

// ---- Announcements -----------------------------------------------------------------------

void drawRoundBanner(const Session& session, bool shopping) {
    const sim::Match& m = *session.match();
    const float cx = ui::width() / 2;
    if (m.phase == sim::Phase::Countdown && !shopping && !session.freeRoam())
        ui::label(TextFormat("First team to %d rounds. Out of time, more health wins.", m.config.roundsToWin), cx, 88, 20);
    if (m.phase != sim::Phase::RoundOver && m.phase != sim::Phase::MatchOver) return;

    const int mine = session.fighter(session.me()).team;
    const auto score = [&](int team) { return m.score[static_cast<std::size_t>(team)]; };
    const bool over = m.phase == sim::Phase::MatchOver, won = over ? score(mine) > score(1 - mine) : m.lastWinner == mine;
    const char* head = over ? won ? "VICTORY" : "DEFEAT" : m.lastWinner < 0 ? "ROUND DRAWN" : won ? "ROUND WON" : "ROUND LOST";
    const char* why = m.lastEnd == sim::RoundEnd::Elimination ? "Team eliminated"
                    : m.lastEnd == sim::RoundEnd::Time        ? "Out of time: more health left wins"
                                                              : "Nobody left standing";
    const float y = 190;
    DrawRectangleGradientH(0, static_cast<int>(y), static_cast<int>(cx), 120, BLANK, ui::kPanelSolid);
    DrawRectangleGradientH(static_cast<int>(cx), static_cast<int>(y), static_cast<int>(cx) + 1, 120, ui::kPanelSolid, BLANK);
    ui::text(head, cx, y + 8, 72, m.lastWinner < 0 && !over ? ui::kInk : won ? ui::kGold : ui::kBad, Align::Centre);
    ui::text(over ? TextFormat("%d - %d     Press Enter to play again", score(mine), score(1 - mine)) : why, cx, y + 80, 26, ui::kInk,
             Align::Centre);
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
            k(Action::Use) + " doors and ropes    " + k(Action::Reload) + " reload    " + k(Action::BuyMenu) + " buy",
        "Air strafe: hold left or right and turn the mouse the same way.   Tap strafe: tap forward (or wheel up) in the air and turn.",
        "Wall bounce: jump just after hitting a wall in the air.   Mantle jump: jump near the top of a climb.",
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
    else if (!frame.rig->sighted() && f.health.alive() && !frame.shopping) drawCrosshair(f);
    if (frame.showPattern && !f.weapon().melee) drawPattern(f, frame.camera.fovy);
    drawHitFeedback(fb, frame);

    drawHealth(f, fb);
    drawInventory(scene, f, settings);
    if (match) {
        drawScore(session);
        drawFeed(session);
        drawRoundBanner(session, frame.shopping);
    }
    if (settings.help && !frame.shopping && !session.watching()) drawKeyHints(settings);
    if (!frame.shopping) drawKillBanner(fb);
    if (fb.techAge < 1.1f && !frame.shopping)
        ui::text(fb.tech, cx, ui::height() / 2 + 66, 32 + 50 * std::max(0.0f, 0.15f - fb.techAge), ui::fade(ui::kGood, 1.3f - fb.techAge),
                 Align::Centre);
    if (!frame.prompt.empty()) ui::label(frame.prompt, cx, ui::height() / 2 + 40, 22);

    if (!session.fighter(session.me()).health.alive() && !session.watching()) {
        const float y = ui::height() - 150;
        if (!fb.deathNote.empty()) ui::label(fb.deathNote, cx, y, 26, ui::kBad);
        if (spectating) ui::label(TextFormat("Watching %s    Click to switch", fighterName(frame.viewer)), cx, y + 38, 20);
        else if (!match) ui::label("Respawning...", cx, y + 38, 20);
    }
    if (frame.scoreboard && match) drawScoreboard(session);
}

// ---- Buy menu ----------------------------------------------------------------------------

namespace {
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
}  // namespace

int drawBuyMenu(const Session& session, const Scene& scene, const Settings& settings) {
    const sim::Match& m = *session.match();
    const int me = session.me(), money = m.credits[static_cast<std::size_t>(me)];
    const sim::Fighter& f = session.fighter(me);
    constexpr float kCardW = 330, kCardH = 112, kGap = 14, kPad = 24;
    constexpr float kW = 2 * kCardW + kGap + 2 * kPad, kH = 3 * (kCardH + kGap) + 136;
    const float x = (ui::width() - kW) / 2, y = 96;
    ui::panel(x, y, kW, kH, ui::kPanelSolid);
    ui::text("BUY", x + kPad, y + 12, 42, ui::kGold);
    ui::text("$" + std::to_string(money), x + kW - kPad, y + 12, 42, ui::kGood, Align::Right);

    static const int columns[2][3] = {{sim::kSmg, sim::kScattergun, sim::kCarbine}, {sim::kPeashooter, sim::kSawnOff, sim::kHandCannon}};
    const Vector2 mouse = ui::mouse();
    int clicked = -1;
    for (int col = 0; col < 2; ++col) {
        const float cx = x + kPad + static_cast<float>(col) * (kCardW + kGap);
        ui::text(col == 0 ? "PRIMARY" : "SECONDARY", cx, y + 62, 22, ui::kDim);
        for (int row = 0; row < 3; ++row) {
            const int gun = columns[col][row];
            const sim::WeaponDef& def = sim::weaponAt(gun);
            const Rectangle card{cx, y + 92 + static_cast<float>(row) * (kCardH + kGap), kCardW, kCardH};
            const bool owned = f.owns(gun), sellable = owned && m.boughtThisPhase(me, gun);
            const int cost = m.netCost(me, gun);
            const bool affordable = !owned && cost >= 0 && cost <= money;
            const bool live = affordable || sellable, hover = live && CheckCollisionPointRec(mouse, card);
            const float strength = owned || affordable ? 1.0f : 0.4f;
            ui::panel(card.x, card.y, card.width, card.height, hover ? Color{58, 52, 26, 245} : owned ? Color{30, 58, 43, 240} : Color{27, 34, 46, 235});
            if (owned || hover) DrawRectangleRec({card.x, card.y + 14, 4, card.height - 28}, owned ? ui::kGood : ui::kGold);
            scene.drawIcon(gun, {card.x + 12, card.y + 8, 150, 64}, ui::fade(WHITE, strength));
            ui::text(def.name, card.x + 176, card.y + 12, 28, ui::fade(ui::kInk, strength));
            const std::string price = sellable ? "OWNED  click to sell" : owned ? "OWNED" : def.price == 0 ? "FREE" : "$" + std::to_string(def.price);
            ui::text(price, card.x + 176, card.y + 42, 22, owned ? ui::kGood : affordable ? ui::kGold : def.price == 0 ? ui::kDim : ui::kBad);
            ui::text(blurb(gun), card.x + 14, card.y + 80, 20, ui::fade(ui::kDim, strength));
            if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = gun;
        }
    }
    ui::text(std::string(keyName(settings.key(Action::BuyMenu))) + " or Esc to close. The banana is always with you.", x + kW / 2, y + kH - 34,
             20, ui::kDim, Align::Centre);
    return clicked;
}
