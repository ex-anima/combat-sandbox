#include "episode.h"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace exanima::sandbox;

namespace {

constexpr std::string_view columns =
    "tick\tmove_x\tmove_y\trequested\tapplied"
    "\tplayer_x\tplayer_y\tplayer_hp\tenemy_x\tenemy_y\tenemy_hp"
    "\tmelee_cd\tranged_cd\tparry_cd\tdodge_cd\tparry_ticks\tdodge_ticks"
    "\tenemy_windup\tenemy_recovery\tprojectile_ticks\tprojectile_x\tprojectile_y"
    "\tprojectile_vx\tprojectile_vy\tdodge_x\tdodge_y"
    "\tdamage_to_enemy\tdamage_to_player\tparried\tdodged\toutcome"
    "\tnext_player_x\tnext_player_y\tnext_player_hp\tnext_enemy_x\tnext_enemy_y\tnext_enemy_hp\n";

// These stored actors deliberately differ from Arena's seed-based initial state.
constexpr std::string_view rows =
    "0\t1\t0\tnone\tnone\t100.5\t120.25\t76\t210\t135\t5"
    "\t0\t0\t0\t0\t0\t0\t22\t0\t0\t0\t0\t0\t0\t0\t0"
    "\t0\t0\t0\t0\tactive\t103.9\t120.25\t76\t210\t135\t5\n"
    "1\t0\t0\tranged\tranged\t103.9\t120.25\t76\t210\t135\t5"
    "\t0\t0\t0\t0\t0\t0\t0\t20\t4\t208\t135\t11\t0\t0\t0"
    "\t5\t0\t0\t0\twon\t103.9\t120.25\t76\t210\t135\t0\n";

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void expectError(const std::filesystem::path& path, std::string_view message) {
    try {
        readReplay(path);
    } catch (const std::runtime_error& error) {
        require(std::string_view(error.what()).find(message) != std::string_view::npos, error.what());
        return;
    }
    throw std::runtime_error("Watch accepted an invalid episode");
}

}  // namespace

int main() {
    try {
        const std::filesystem::path path = "test-recorded-replay.tsv";
        for (const std::string_view header : {
                "# sandbox-episode-v1\tseed=42\tcontroller=external\n",
                "# sandbox-episode-v2\tseed=42\tcontroller=external\n",
                "# sandbox-episode-v3\tseed=42\tcontroller=external\tlayout=inset\n"}) {
            std::ofstream(path, std::ios::binary) << header << columns << rows << "# end\twon\n";
            const auto replay = readReplay(path);
            require(replay.seed == 42 && replay.ending == "won" && replay.frames.size() == 3,
                    "Replay should include two stored observations and the final state");
            const auto& first = replay.frames.front();
            const auto& middle = replay.frames[1];
            const auto& last = replay.frames.back();
            require(first.tick == 0 && first.player.position.x == 100.5f && first.player.health == 76
                        && first.enemyWindup == 22,
                    "First observation must come from the file");
            require(middle.tick == 1 && middle.enemyRecovery == 20 && middle.projectile.ticks == 4
                        && middle.projectile.position.x == 208 && middle.outcome == Outcome::Active,
                    "Middle observation must keep the file's transient state");
            require(last.tick == 2 && last.player.position.x == 103.9f && last.enemy.position.y == 135
                        && last.enemy.health == 0 && last.outcome == Outcome::Won
                        && last.projectile.ticks == 0 && last.enemyRecovery == 0,
                    "Final observation must use only recorded post-input values");
        }
        std::ofstream{path, std::ios::binary};
        expectError(path, "empty");
        constexpr std::string_view header = "# sandbox-episode-v2\tseed=42\tcontroller=external\n";
        std::ofstream(path, std::ios::binary) << header << columns << "# end\tstopped\n";
        expectError(path, "no recorded ticks");
        std::ofstream(path, std::ios::binary) << header << columns << rows;
        expectError(path, "missing episode ending");
        std::ofstream(path, std::ios::binary) << header << columns << rows << "# end\tlimit\n";
        expectError(path, "Invalid replay ending");
        std::ofstream(path, std::ios::binary) << "# sandbox-episode-v4\tseed=42\tcontroller=external\n"
                                             << columns << rows << "# end\twon\n";
        expectError(path, "Unsupported or missing replay header");
        std::ofstream(path, std::ios::binary) << "# sandbox-episode-v3\tseed=42\tcontroller=external\tlayout=standard\n"
                                             << columns << rows << "# end\twon\n";
        expectError(path, "Unsupported or missing replay layout");
        std::ofstream(path, std::ios::binary) << header << "tick\tplayer_x\r\n" << rows << "# end\twon\n";
        expectError(path, "Unexpected replay columns");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
