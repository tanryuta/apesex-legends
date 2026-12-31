#include "health.hpp"

#include <algorithm>

namespace sim {

float applyDamage(Health& h, float amount) {
    if (!h.alive() || amount <= 0) return 0;
    const float toShield = std::min(h.shield, amount);
    const float toHealth = std::min(h.health, amount - toShield);
    h.shield -= toShield;
    h.health -= toHealth;
    h.sinceDamage = 0;
    return toShield + toHealth;
}

// EXERCISE 1: make shields recharge.
//
// This runs once per simulation step for every living fighter. Right now it only
// tracks time. Add the recharge:
//   - nothing happens until kShieldRechargeDelay seconds have passed since damage
//   - then the shield gains kShieldRechargeRate points per second
//   - it never goes above maxShield
//   - dead fighters do not recharge
// Think about: `dt` is a fraction of a second. How much shield is that per step?
void updateShieldRecharge(Health& h, float dt) {
    h.sinceDamage += dt;
}

}  // namespace sim
