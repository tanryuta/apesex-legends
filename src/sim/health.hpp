#pragma once

namespace sim {

struct Health {
    float health = 100, maxHealth = 100;
    float shield = 75, maxShield = 75;
    float sinceDamage = 1000;  // seconds since last hit

    bool alive() const { return health > 0; }
    float total() const { return health + shield; }
};

inline constexpr float kShieldRechargeDelay = 4.0f;   // seconds without damage before it starts
inline constexpr float kShieldRechargeRate = 25.0f;   // shield points per second

// Shield absorbs first; whatever is left over goes to health.
// Returns the damage actually dealt, which is less than `amount` on an overkill.
float applyDamage(Health& h, float amount);

// EXERCISE 1. See docs/LEARNING_PATH.md.
void updateShieldRecharge(Health& h, float dt);

}  // namespace sim
