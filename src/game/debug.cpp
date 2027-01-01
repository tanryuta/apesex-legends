#include "debug.hpp"

#include <string>

#include "ui.hpp"

void drawDebug(const Session& session, int viewer, const Timing& timing) {
    const sim::Fighter& f = session.fighter(viewer);
    const sim::Body& b = f.body;
    const sim::Match* m = session.match();
    const auto d = [](float v) { return static_cast<double>(v); };
    std::vector<std::string> lines = {
        TextFormat("%d FPS   step %.0f us, worst %.0f us of 16667", GetFPS(), timing.stepMicroseconds, timing.worstMicroseconds),
        TextFormat("seed %llu   watching fighter %d", static_cast<unsigned long long>(session.seed()), viewer),
        TextFormat("position %.2f %.2f %.2f", d(b.position.x), d(b.position.y), d(b.position.z)),
        TextFormat("velocity %.2f %.2f %.2f   speed %.2f", d(b.velocity.x), d(b.velocity.y), d(b.velocity.z),
                   d(sim::length(sim::horizontal(b.velocity)))),
        TextFormat("yaw %.1f   pitch %.1f", d(f.yaw * RAD2DEG), d(f.pitch * RAD2DEG)),
        std::string("state:") + (b.grounded ? " ground" : " air") + (b.crouched ? " crouched" : "") + (b.sliding ? " sliding" : "") +
            (b.mantling ? " mantling" : "") + (b.rope >= 0 ? " rope" : "") + (b.rampUnder >= 0 ? " ramp" : ""),
        TextFormat("gun %s   cooldown %.2f   swap %.2f   shot %d of pattern", f.weapon().name.c_str(), d(f.gun().cooldown), d(f.swapTimer),
                   f.gun().burstIndex),
        TextFormat("projectiles %d", static_cast<int>(session.world().projectiles.size()))};
    if (m) {
        lines.push_back(TextFormat("round %d   clock %.1f", m->round, d(m->roundClock)));
        for (int i = 0; i < session.fighters(); ++i) {
            const sim::ArenaBot* bot = m->bot(i);
            if (!bot || !session.fighter(i).health.alive()) continue;
            lines.push_back(TextFormat("%s: %s, %.0f HP, stuck %d times", fighterName(i), sim::planName(bot->plan()),
                                       d(session.fighter(i).health.health), bot->timesStuck()));
        }
    }
    ui::panel(16, 96, 420, 16 + 21 * static_cast<float>(lines.size()), ui::kPanelSolid);
    float y = 104;
    for (const std::string& l : lines) {
        ui::text(l, 28, y, 18, ui::kGood);
        y += 21;
    }
}
