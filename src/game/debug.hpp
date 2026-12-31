#pragma once
// F3: what the game knows, for finding bugs. docs/CODE_GUIDE.md explains how to use it.
#include "session.hpp"

struct Timing {
    double stepMicroseconds = 0;  // one simulation step, smoothed
    double worstMicroseconds = 0; // the slowest step in the last second
};

void drawDebug(const Session& session, int viewer, const Timing& timing);
