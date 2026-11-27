#pragma once

#include <cstdint>
#include <random>
#include <string_view>

namespace exanima::sandbox {

inline constexpr int tickRate = 60;
inline constexpr int arenaWidth = 800;
inline constexpr int arenaHeight = 520;
inline constexpr int playerMaxHealth = 100;
inline constexpr int enemyMaxHealth = 100;
inline constexpr int windupDuration = 24;

struct Vec2 {
    float x = 0;
    float y = 0;
};

enum class Action { None, Melee, Ranged, Parry, Dodge };
enum class Policy { Cautious, Aggressive };
enum class Outcome { Active, Won, Lost };

struct Input {
    int x = 0;
    int y = 0;
    Action action = Action::None;
};

struct Actor {
    Vec2 position;
    int health = 0;
};

struct Projectile {
    Vec2 position;
    Vec2 velocity;
    int ticks = 0;
};

struct State {
    std::uint32_t tick = 0;
    Actor player;
    Actor enemy;
    Projectile projectile;
    Vec2 dodgeDirection;
    int meleeCooldown = 0;
    int rangedCooldown = 0;
    int parryCooldown = 0;
    int dodgeCooldown = 0;
    int parryTicks = 0;
    int dodgeTicks = 0;
    int enemyWindup = 0;
    int enemyRecovery = 0;
    Outcome outcome = Outcome::Active;
};

struct Step {
    Action applied = Action::None;
    int damageToEnemy = 0;
    int damageToPlayer = 0;
    bool parried = false;
    bool dodged = false;
    Outcome outcome = Outcome::Active;
};

class Arena {
public:
    explicit Arena(std::uint32_t seed);
    const State& state() const { return state_; }
    Step advance(Input input);

private:
    State state_;
    std::mt19937 random_;
};

Input baseline(const State& state, Policy policy);
std::string_view actionName(Action action);
std::string_view outcomeName(Outcome outcome);

}  // namespace exanima::sandbox
