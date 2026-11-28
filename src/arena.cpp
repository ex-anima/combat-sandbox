#include "arena.h"

#include <algorithm>
#include <cmath>

namespace exanima::sandbox {
namespace {

constexpr float boundary = 22;
constexpr float walkingSpeed = 3.4f;
constexpr int probeTicks = tickRate / 10;
constexpr float meleeRange = 85;
constexpr float approachRange = enemyAttackRange - 10;

struct Timing {
    int enemyWindup;
    int enemyRecovery;
    int recoveryVariance;
    int parryDuration;
    int parryStagger;
    int parryDamage;
};

constexpr Timing originalTiming{24, 32, 17, 9, 28, 12};
constexpr Timing spacingTiming{
    spacingWindupTicks, spacingRecoveryMinTicks, spacingRecoveryMaxTicks - spacingRecoveryMinTicks + 1,
    18, 16, 0
};

Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
Vec2 operator*(Vec2 v, float scale) { return {v.x * scale, v.y * scale}; }

float length(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }

Vec2 unit(Vec2 v) {
    const float magnitude = length(v);
    return magnitude > 0.001f ? v * (1 / magnitude) : Vec2{};
}

Vec2 insideArena(Vec2 position, Bounds bounds) {
    return {std::clamp(position.x, bounds.left, bounds.right),
            std::clamp(position.y, bounds.top, bounds.bottom)};
}

void decrement(int& ticks) {
    ticks = std::max(0, ticks - 1);
}

int axis(float value) {
    return value > 10 ? 1 : value < -10 ? -1 : 0;
}

void damage(Actor& target, int amount, int& total) {
    const int dealt = std::min(target.health, amount);
    target.health -= dealt;
    total += dealt;
}

Vec2 retreat(Vec2 position, Vec2 toEnemy) {
    const Vec2 away = toEnemy * -1;
    const Vec2 projected = position + unit(away) * 75;
    const Vec2 clamped = insideArena(projected, movementBounds(Layout::Standard));
    if (length(projected - clamped) < 1) {
        return away;
    }
    const Vec2 tangent{toEnemy.y, -toEnemy.x};
    const Vec2 toCenter = Vec2{arenaWidth / 2.0f, arenaHeight / 2.0f} - position;
    const float towardCenter = tangent.x * toCenter.x + tangent.y * toCenter.y;
    return towardCenter >= 0 ? tangent : tangent * -1;
}

}  // namespace

Bounds movementBounds(Layout layout) {
    if (layout == Layout::Inset) {
        return {108, 746, 88, 463};
    }
    return {boundary, arenaWidth - boundary, boundary, arenaHeight - boundary};
}

std::array<float, 8> movementAvailability(Vec2 position, Bounds bounds) {
    constexpr std::array directions{Vec2{0, -1}, Vec2{1, -1}, Vec2{1, 0}, Vec2{1, 1},
                                    Vec2{0, 1}, Vec2{-1, 1}, Vec2{-1, 0}, Vec2{-1, -1}};
    std::array<float, 8> values{};
    for (std::size_t index = 0; index < directions.size(); ++index) {
        const Vec2 direction = unit(directions[index]);
        const Vec2 step = direction * walkingSpeed;
        Vec2 projected = position;
        for (int tick = 0; tick < probeTicks; ++tick) {
            projected = insideArena(projected + step, bounds);
        }
        const Vec2 displacement = projected - position;
        const float ratio = (displacement.x * direction.x + displacement.y * direction.y) / (walkingSpeed * probeTicks);
        values[index] = std::clamp(ratio, 0.0f, 1.0f);
    }
    return values;
}

std::array<float, 8> Arena::movementAvailability() const {
    return sandbox::movementAvailability(state_.player.position, bounds_);
}

bool canReachWithMelee(const State& state) {
    return length(state.enemy.position - state.player.position) <= meleeRange;
}

Arena::Arena(std::uint32_t seed, Ruleset ruleset, Layout layout)
    : random_(seed), ruleset_(ruleset), bounds_(movementBounds(layout)) {
    state_.player = {{190, 260}, playerMaxHealth};
    const int offset = static_cast<int>(random_() % 121) - 60;
    state_.enemy = {{610, 260.0f + static_cast<float>(offset)}, enemyMaxHealth};
}

Step Arena::advance(Input input) {
    Step step;
    step.outcome = state_.outcome;
    if (state_.outcome != Outcome::Active) {
        return step;
    }

    auto& s = state_;
    const bool spacing = ruleset_ == Ruleset::Spacing;
    const auto& timing = spacing ? spacingTiming : originalTiming;
    const Vec2 move = unit({static_cast<float>(std::clamp(input.x, -1, 1)),
                            static_cast<float>(std::clamp(input.y, -1, 1))});
    const Vec2 toEnemy = s.enemy.position - s.player.position;
    if (s.dodgeTicks == 0 && s.parryTicks == 0) {
        switch (input.action) {
        case Action::Melee:
            if (s.meleeCooldown == 0) {
                s.meleeCooldown = 28;
                step.applied = Action::Melee;
                if (canReachWithMelee(s)) {
                    const int amount = spacing && s.enemyRecovery == 0 ? 8 : 22;
                    damage(s.enemy, amount, step.damageToEnemy);
                }
            }
            break;
        case Action::Ranged:
            if (s.rangedCooldown == 0 && s.projectile.ticks == 0) {
                s.rangedCooldown = 42;
                s.projectile = {s.player.position, unit(toEnemy) * 11, 39};
                step.applied = Action::Ranged;
            }
            break;
        case Action::Parry:
            if (s.parryCooldown == 0) {
                s.parryCooldown = 45;
                s.parryTicks = timing.parryDuration;
                step.applied = Action::Parry;
            }
            break;
        case Action::Dodge:
            if (s.dodgeCooldown == 0) {
                s.dodgeCooldown = 48;
                s.dodgeTicks = 12;
                s.dodgeDirection = length(move) > 0 ? move : unit(toEnemy * -1);
                step.applied = Action::Dodge;
            }
            break;
        case Action::None:
            break;
        }
    }

    const Vec2 movement = s.dodgeTicks > 0 ? s.dodgeDirection * 8
        : move * (s.parryTicks > 0 ? 1.3f : walkingSpeed);
    s.player.position = insideArena(s.player.position + movement, bounds_);

    if (s.projectile.ticks > 0) {
        s.projectile.position = s.projectile.position + s.projectile.velocity;
        decrement(s.projectile.ticks);
        if (length(s.projectile.position - s.enemy.position) <= 18) {
            damage(s.enemy, 14, step.damageToEnemy);
            s.projectile.ticks = 0;
        }
    }

    if (s.enemy.health > 0) {
        const Vec2 toPlayer = s.player.position - s.enemy.position;
        const float distance = length(toPlayer);
        if (s.enemyWindup > 0) {
            if (--s.enemyWindup == 0) {
                s.enemyRecovery = timing.enemyRecovery
                    + static_cast<int>(random_() % timing.recoveryVariance);
                step.dodged = s.dodgeTicks > 0 && distance <= enemyAttackRange;
                if (distance <= enemyAttackRange && !step.dodged) {
                    if (s.parryTicks > 0) {
                        step.parried = true;
                        s.enemyRecovery += timing.parryStagger;
                        damage(s.enemy, timing.parryDamage, step.damageToEnemy);
                    } else {
                        damage(s.player, 24, step.damageToPlayer);
                    }
                }
            }
        } else if (s.enemyRecovery > 0) {
            decrement(s.enemyRecovery);
        } else if (distance <= approachRange) {
            s.enemyWindup = timing.enemyWindup;
        } else {
            s.enemy.position = insideArena(s.enemy.position + unit(toPlayer) * 2.8f, bounds_);
        }
    }

    decrement(s.meleeCooldown);
    decrement(s.rangedCooldown);
    decrement(s.parryCooldown);
    decrement(s.dodgeCooldown);
    decrement(s.parryTicks);
    decrement(s.dodgeTicks);
    ++s.tick;
    if (s.enemy.health == 0) {
        s.outcome = Outcome::Won;
    } else if (s.player.health == 0) {
        s.outcome = Outcome::Lost;
    }
    step.outcome = s.outcome;
    return step;
}

Input baseline(const State& s, Policy policy) {
    const Vec2 toEnemy = s.enemy.position - s.player.position;
    const float distance = length(toEnemy);
    Vec2 move{};
    Action action = Action::None;

    if (policy == Policy::Cautious) {
        if (distance < 205) {
            move = retreat(s.player.position, toEnemy);
        } else if (distance > 315) {
            move = toEnemy;
        }
        if (s.rangedCooldown == 0 && s.projectile.ticks == 0 && distance < 385) {
            action = Action::Ranged;
        }
    } else if (s.enemyWindup > 0) {
        if (distance < enemyAttackRange + 18) {
            move = retreat(s.player.position, toEnemy);
        }
    } else if (s.enemyRecovery > 22) {
        if (distance > meleeRange - 5) {
            move = toEnemy;
        }
        if (distance <= meleeRange && s.meleeCooldown == 0) {
            action = Action::Melee;
        }
    } else if (s.enemyRecovery > 0) {
        if (distance < enemyAttackRange + 18) {
            move = retreat(s.player.position, toEnemy);
        }
    } else if (distance > approachRange - 10) {
        move = toEnemy;
    }
    return {axis(move.x), axis(move.y), action};
}

std::string_view actionName(Action action) {
    switch (action) {
    case Action::None: return "none";
    case Action::Melee: return "melee";
    case Action::Ranged: return "ranged";
    case Action::Parry: return "parry";
    case Action::Dodge: return "dodge";
    }
    return "none";
}

std::string_view outcomeName(Outcome outcome) {
    switch (outcome) {
    case Outcome::Active: return "active";
    case Outcome::Won: return "won";
    case Outcome::Lost: return "lost";
    }
    return "active";
}

}  // namespace exanima::sandbox
