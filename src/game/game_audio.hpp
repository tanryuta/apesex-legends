#pragma once
// Decides which sounds to play by comparing each step with the one before. Your own sounds
// play flat; everyone else's come from where they are, so you can hear people coming.
#include <vector>

#include "feedback.hpp"
#include "sound.hpp"

class GameAudio {
public:
    explicit GameAudio(Sounds& sounds) : sounds_(sounds) {}
    // Once per simulation step, after the session's and the feedback's.
    void update(const Session& session, const Feedback& feedback);
    // Forgets everything, for a new match.
    void reset();

private:
    // What each fighter was doing last step.
    struct Before {
        int shots = 0, equips = 1, swings = 0, rope = -1;
        bool grounded = true, alive = true;
        float walkPhase = 0;
    };
    Sounds& sounds_;
    std::vector<Before> before_;
    std::vector<int> doors_;
    int credits_ = -1;
    sim::Phase phase_ = sim::Phase::Countdown;
};
