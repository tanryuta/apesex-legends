#pragma once

namespace sim {

// One pool of hit points, no shield. Everyone starts every round on full.
inline constexpr float kMaxHealth = 150.0f;

struct Health {
    float health = kMaxHealth, maxHealth = kMaxHealth;
    float sinceDamage = 1000;  // seconds since last hit
    float guard = 0;           // seconds left in which nothing can hurt you (team deathmatch respawns)

    bool alive() const { return health > 0; }
    float total() const { return health; }
    float fraction() const { return health / maxHealth; }
};

// Out of the fight for a while, you heal slowly back to full.
inline constexpr float kRegenDelay = 5.0f;   // seconds without taking damage before it starts
inline constexpr float kRegenRate = 10.0f;   // health per second after that: 0 to full in 15 s

// Returns the damage actually dealt, which is less than `amount` on an overkill, and 0 while
// guarded.
float applyDamage(Health& h, float amount);

// Runs once per step for everyone. Counts the time since the last hit, and once it passes
// kRegenDelay adds kRegenRate per second, up to maxHealth. The dead stay dead. It also runs
// down the guard.
void updateHealthRegen(Health& h, float dt);

}  // namespace sim
