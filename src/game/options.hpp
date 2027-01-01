#pragma once
// The command line, and what the main menu picks. One Options describes one game to start.
#include <string>
#include <vector>

#include "../sim/match.hpp"

struct Options {
    enum class Mode { Match, FreeRoam, Practice, Watch };
    Mode mode = Mode::Match;
    bool menu = false;           // open on the main menu
    std::uint64_t seed = 7;
    sim::MatchConfig config;
    bool difficultySet = false;  // --bots was given, so ignore the setting

    // For testing and pictures.
    int watch = 0;               // whose eyes to watch through
    bool chase = false;          // follow them from behind instead
    int gun = -1;                // start holding this weapon
    std::vector<int> picks;       // chosen for you at the start
    bool loadoutMenu = true;         // open the loadout menu by itself each round
    int hover = -1;              // show this weapon's details in the loadout menu, as if hovered
    bool ads = false;            // hold aim
    bool pattern = false;        // show the spray pattern
    std::string shotFile;        // save a picture here...
    int shotFrame = 0;           // ...after this many frames, then quit
    bool onRope = false;         // free roam from the foot of the north vine, grabbing it
    bool look = false;           // face lookYaw and lookPitch (degrees) at the start
    float lookYaw = 0, lookPitch = 0;
    std::string overview, showcase, guns, sounds, vines;
};

Options parseOptions(int argc, char** argv);
void setDifficulty(sim::MatchConfig& c, int difficulty);  // 0 easy, 1 normal, 2 hard
// Fills in the rules for the mode: free roam has no clock, and weapons can be changed at any time.
void setMode(Options& o, Options::Mode mode);
// Picks the rules of Arena, team deathmatch or search and destroy, keeping the bots' skill.
void setGameMode(Options& o, sim::GameMode mode);
