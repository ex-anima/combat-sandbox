#include "arena.h"

#include <iostream>

using namespace exanima::sandbox;

int main() {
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
