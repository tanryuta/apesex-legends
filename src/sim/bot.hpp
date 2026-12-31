#pragma once
#include <optional>
#include <vector>

#include "world.hpp"

namespace sim {

struct BotConfig {
    float reactionSeconds = 0.25f;
    float turnRate = 7.0f;             // radians per second
    float aimError = 0.9f;             // degrees; how far the aim wanders
    float recoilControl = 0.7f;        // 0 = ignores recoil, 1 = cancels it perfectly
    float preferredRange = 14.0f;      // metres
    bool tactics = true;               // arena bots only: false plays the old, simpler way
    bool holdPosition = false;         // strafe only; used for fixed-distance duels
};

// Bots produce the same Command a person does, so they obey the same movement, recoil and
// ammo rules. Their one cheat: a bot that has lost everyone is told where an enemy is, so
// that it keeps looking for a fight.
class Bot {
public:
    Bot(BotConfig config, std::uint64_t seed) : config_(config), rng_(seed) {}

    Command think(const World& world, int self);
    void reset();
    bool retreating() const { return retreatTimer_ > 0; }

private:
    void aim(const Fighter& me, const Fighter& target, bool visible, Command& cmd);
    Vec3 chooseMove(const World& world, const Fighter& me, const Fighter& target, bool visible);

    BotConfig config_;
    Rng rng_;
    float visibleFor_ = 0;
    std::optional<Vec3> lastSeen_;
    float strafeSign_ = 1, strafeTimer_ = 0;
    float errorYaw_ = 0, errorPitch_ = 0;
    float stuckTimer_ = 0, sidestepTimer_ = 0;
    Vec3 cover_;
    float retreatTimer_ = 0, retreatCooldown_ = 0;
};

// EXERCISE 3. See docs/LEARNING_PATH.md.
std::optional<Vec3> findCover(const std::vector<Box>& solids, Vec3 self, Vec3 threatEye,
                              float maxDistance);

}  // namespace sim
