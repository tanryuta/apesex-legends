#include "options.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

void setDifficulty(sim::MatchConfig& c, int difficulty) {
    const sim::MatchConfig normal;
    c.botAimError = difficulty == 0 ? 2.6f : difficulty == 2 ? 0.9f : normal.botAimError;
    c.botReaction = difficulty == 0 ? 0.5f : difficulty == 2 ? 0.22f : normal.botReaction;
}

void setGameMode(Options& o, sim::GameMode mode) {
    const sim::MatchConfig before = o.config;
    o.config = sim::configFor(mode);
    o.config.botAimError = before.botAimError;
    o.config.botReaction = before.botReaction;
    if (o.mode == Options::Mode::FreeRoam) setMode(o, o.mode);  // free roam's own rules still apply
}

void setMode(Options& o, Options::Mode mode) {
    o.mode = mode;
    if (mode != Options::Mode::FreeRoam) return;
    o.config.roundSeconds = 1e6f;
    o.config.roundsToWin = 99;
    o.config.countdownSeconds = 1;
    o.config.chooseAnytime = true;
}

Options parseOptions(int argc, char** argv) {
    Options o;
    o.menu = argc == 1;
    for (int i = 1; i < argc; ++i) {
        const auto is = [&](const char* name) { return !std::strcmp(argv[i], name); };
        // The value after an option, or "" at the end of the line.
        const auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        const auto weapon = [&] { return std::clamp(std::atoi(next()), 0, sim::kWeaponCount - 1); };

        if (is("--menu")) o.menu = true;
        else if (is("--freeroam")) setMode(o, Options::Mode::FreeRoam);
        else if (is("--practice")) setMode(o, Options::Mode::Practice);
        else if (is("--demo")) setMode(o, Options::Mode::Watch);
        else if (is("--watch") || is("--chase")) {
            o.chase = is("--chase");
            setMode(o, Options::Mode::Watch);
            o.watch = std::atoi(next());
        }
        else if (is("--seed")) o.seed = std::strtoull(next(), nullptr, 10);
        else if (is("--mode")) {
            const std::string m = next();
            setGameMode(o, m == "tdm" ? sim::GameMode::Deathmatch : m == "snd" ? sim::GameMode::SearchAndDestroy : sim::GameMode::Arena);
        }
        else if (is("--bots")) {
            const std::string level = next();
            setDifficulty(o.config, level == "easy" ? 0 : level == "hard" ? 2 : 1);
            o.difficultySet = true;
        }
        else if (is("--gun")) o.gun = weapon();
        else if (is("--pick")) o.picks.push_back(weapon());
        else if (is("--nomenu")) o.loadoutMenu = false;
        else if (is("--hover")) o.hover = weapon();
        else if (is("--ads")) o.ads = true;
        else if (is("--pattern")) o.pattern = true;
        else if (is("--shot")) {
            o.shotFile = next();
            o.shotFrame = std::atoi(next());
        }
        else if (is("--overview")) o.overview = next();
        else if (is("--vines")) o.vines = next();
        else if (is("--onrope")) {
            setMode(o, Options::Mode::FreeRoam);
            o.onRope = true;
        }
        else if (is("--look")) {
            o.look = true;
            o.lookYaw = static_cast<float>(std::atof(next()));
            o.lookPitch = static_cast<float>(std::atof(next()));
        }
        else if (is("--showcase")) o.showcase = next();
        else if (is("--guns")) o.guns = next();
        else if (is("--sounds")) o.sounds = next();
        // Anything else, such as --play, just means "skip the menu".
    }
    return o;
}
