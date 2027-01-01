#pragma once
// What the last few moments look like: numbers floating off a hit, sparks, the red arc that
// says where you are being shot from, the kill banner. The rules only report events
// (World::hits and World::impacts); this turns them into things that appear and fade.
#include <raylib.h>

#include <string>
#include <vector>

#include "session.hpp"

struct Feedback {
    struct Mark { sim::Vec3 position; float age = 0; };                        // a bullet hole or spark
    struct Number { sim::Vec3 position; float damage = 0, age = 0; bool headshot = false; };
    struct Hurt { sim::Vec3 from; float damage = 0, age = 0; };                 // you were hit from here
    struct Look { float walkPhase = 0, flash = 0, lower = 0; };                 // per fighter, for the models

    struct Splinter { sim::Vec3 position, velocity, size; Color colour; float age = 0; };  // a piece of something broken

    std::vector<Mark> holes, sparks;
    std::vector<Splinter> splinters;
    std::vector<sim::Vec3> doorsBroken;  // the middle of each door that broke this step
    std::vector<sim::Vec3> popped;       // where someone turned into a banana this step
    std::vector<int> revived;            // who came back this step
    std::vector<Number> numbers;
    std::vector<Hurt> hurts;
    std::vector<Look> looks;

    float hitMarker = 0;           // seconds left
    bool headshot = false;
    float shownHealth = sim::kMaxHealth;  // trails the real one, so a hit shows what it took
    float redness = 0;             // 0 to 1: the edges of the screen after a hit
    std::string tech;              // the last movement trick, and how long ago
    float techAge = 99;
    int bannerKills = 0;           // your kills this round
    float bannerAge = 99;
    std::string bannerVictim;
    std::string deathNote;         // who got you, with what, and what they had left

    // Once per simulation step, after the session's.
    void update(const Session& session);

private:
    void breakDoor(const sim::Door& door);
    int techSeen_ = 0;
    void pop(sim::Vec3 where, Color team);
    std::vector<char> doorWasBroken_;
    std::size_t feedSeen_ = 0;
};
