#include "arena.h"

#include <cmath>
#include <iostream>

using namespace exanima::sandbox;

int main() {
    Arena probe(42, Ruleset::Spacing, Layout::Inset);
    for (int tick = 0; tick < 40; ++tick) {
        probe.advance({-1, 0});
    }
    const Vec2 start = probe.state().player.position;
    const auto available = probe.movementAvailability();
    for (int tick = 0; tick < 6; ++tick) {
        probe.advance({-1, -1});
    }
    const Vec2 end = probe.state().player.position;
    const float diagonal = ((start.x - end.x) + (start.y - end.y)) / (std::sqrt(2.0f) * 6 * 3.4f);
    if (start.x != movementBounds(Layout::Inset).left || available[6] != 0.0f
        || std::abs(available[7] - 0.5f) > 0.0001f || std::abs(available[7] - diagonal) > 0.0001f
        || std::abs(available[2] - 1.0f) > 0.0001f) {
        std::cerr << "Movement probe must match the walking result and account for diagonal sliding\n";
        return 1;
    }

    Arena windup(42);
    while (windup.state().enemyWindup == 0 && windup.state().tick < 360) {
        windup.advance({});
    }
    if (windup.state().enemyWindup != spacingWindupTicks) {
        std::cerr << "Expected the opponent to telegraph an attack\n";
        return 1;
    }

    Arena retreating = windup;
    while (retreating.state().enemyWindup > 1) {
        retreating.advance({-1, 0});
    }
    const auto retreated = retreating.advance({-1, 0});
    if (retreated.damageToPlayer != 0 || retreating.state().enemyRecovery == 0) {
        std::cerr << "Walking outside the ring must avoid the attack and expose recovery\n";
        return 1;
    }

    while (windup.state().enemyWindup > 1) {
        windup.advance({});
    }
    Arena parrying = windup;
    Arena dodging = windup;
    if (windup.advance({}).damageToPlayer == 0) {
        std::cerr << "Remaining in the threatened area must incur damage\n";
        return 1;
    }
    const auto parried = parrying.advance({0, 0, Action::Parry});
    if (!parried.parried || parried.damageToPlayer != 0 ||
        parried.damageToEnemy != 0 || parrying.state().enemyRecovery <= windup.state().enemyRecovery) {
        std::cerr << "Parry must protect the player and extend recovery\n";
        return 1;
    }
    const auto dodged = dodging.advance({0, 0, Action::Dodge});
    if (!dodged.dodged || dodged.damageToPlayer != 0) {
        std::cerr << "Dodge must still avoid an otherwise in-range attack\n";
        return 1;
    }
}
