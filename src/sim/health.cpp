#include "health.hpp"

#include <algorithm>

namespace sim {

float applyDamage(Health& h, float amount) {
    if (!h.alive() || amount <= 0 || h.guard > 0) return 0;
    const float dealt = std::min(h.health, amount);
    h.health -= dealt;
    h.sinceDamage = 0;
    return dealt;
}

void updateHealthRegen(Health& h, float dt) {
    h.sinceDamage += dt;
    h.guard = std::max(0.0f, h.guard - dt);
    if (!h.alive() || h.sinceDamage < kRegenDelay) return;
    // `dt` is a fraction of a second, so the rate per second times dt is the gain this step.
    h.health = std::min(h.maxHealth, h.health + kRegenRate * dt);
}

}  // namespace sim
