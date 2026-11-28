#include "episode.h"

#include <array>
#include <charconv>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace exanima::sandbox {
namespace {

constexpr std::string_view originalPrefix = "# sandbox-episode-v1\tseed=";
constexpr std::string_view spacingPrefix = "# sandbox-episode-v2\tseed=";
constexpr std::string_view layoutPrefix = "# sandbox-episode-v3\tseed=";
static_assert(originalPrefix.size() == spacingPrefix.size());
static_assert(layoutPrefix.size() == spacingPrefix.size());
constexpr std::string_view controllerTag = "\tcontroller=";
constexpr std::string_view insetTag = "\tlayout=inset";
constexpr std::string_view footerPrefix = "# end\t";
constexpr std::array actions{Action::None, Action::Melee, Action::Ranged,
                             Action::Parry, Action::Dodge};
constexpr std::string_view columns =
    "tick\tmove_x\tmove_y\trequested\tapplied"
    "\tplayer_x\tplayer_y\tplayer_hp\tenemy_x\tenemy_y\tenemy_hp"
    "\tmelee_cd\tranged_cd\tparry_cd\tdodge_cd\tparry_ticks\tdodge_ticks"
    "\tenemy_windup\tenemy_recovery\tprojectile_ticks\tprojectile_x\tprojectile_y"
    "\tprojectile_vx\tprojectile_vy\tdodge_x\tdodge_y"
    "\tdamage_to_enemy\tdamage_to_player\tparried\tdodged\toutcome"
    "\tnext_player_x\tnext_player_y\tnext_player_hp\tnext_enemy_x\tnext_enemy_y\tnext_enemy_hp";

std::string frameLine(const State& before, Input input, const Step& step, const State& after) {
    std::ostringstream row;
    row.imbue(std::locale::classic());
    row << std::setprecision(std::numeric_limits<float>::max_digits10);
    const auto writeActors = [&row](const State& s) {
        row << '\t' << s.player.position.x << '\t' << s.player.position.y << '\t' << s.player.health
            << '\t' << s.enemy.position.x << '\t' << s.enemy.position.y << '\t' << s.enemy.health;
    };
    const auto projectile = before.projectile.ticks > 0 ? before.projectile : Projectile{};
    const auto dodge = before.dodgeTicks > 0 ? before.dodgeDirection : Vec2{};
    row << before.tick << '\t' << input.x << '\t' << input.y
        << '\t' << actionName(input.action) << '\t' << actionName(step.applied);
    writeActors(before);
    row << '\t' << before.meleeCooldown << '\t' << before.rangedCooldown
        << '\t' << before.parryCooldown << '\t' << before.dodgeCooldown
        << '\t' << before.parryTicks << '\t' << before.dodgeTicks
        << '\t' << before.enemyWindup << '\t' << before.enemyRecovery
        << '\t' << projectile.ticks << '\t' << projectile.position.x << '\t' << projectile.position.y
        << '\t' << projectile.velocity.x << '\t' << projectile.velocity.y
        << '\t' << dodge.x << '\t' << dodge.y
        << '\t' << step.damageToEnemy << '\t' << step.damageToPlayer
        << '\t' << step.parried << '\t' << step.dodged << '\t' << outcomeName(step.outcome);
    writeActors(after);
    return row.str();
}

template <class Integer>
Integer parseInteger(std::string_view value) {
    Integer result{};
    if (value.empty()) {
        throw std::runtime_error("Missing replay integer");
    }
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::runtime_error("Invalid replay integer");
    }
    return result;
}

std::string_view nextField(std::string_view& fields) {
    const auto separator = fields.find('\t');
    if (separator == std::string_view::npos) {
        throw std::runtime_error("Incomplete replay frame");
    }
    const auto field = fields.substr(0, separator);
    fields.remove_prefix(separator + 1);
    return field;
}

Input frameInput(std::string_view fields, std::uint32_t tick) {
    if (parseInteger<std::uint32_t>(nextField(fields)) != tick) {
        throw std::runtime_error("Unordered replay frames");
    }
    const int x = parseInteger<int>(nextField(fields));
    const int y = parseInteger<int>(nextField(fields));
    const auto action = nextField(fields);
    if (x < -1 || x > 1 || y < -1 || y > 1) {
        throw std::runtime_error("Out-of-range replay input");
    }
    for (const auto candidate : actions) {
        if (actionName(candidate) == action) {
            return {x, y, candidate};
        }
    }
    throw std::runtime_error("Unknown replay action");
}

bool activeStop(std::string_view reason) {
    return reason == "limit" || reason == "stopped" || reason == "restart";
}

}  // namespace

void createRecordingDirectory(const std::filesystem::path& path) {
    if (!std::filesystem::create_directory(path)) {
        throw std::runtime_error("Recording directory already exists");
    }
}

EpisodeLog::EpisodeLog(const std::filesystem::path& directory, unsigned episode,
                       std::uint32_t seed, std::string_view controller, Layout layout)
    : path_(directory / ("episode-" + std::to_string(episode) + ".tsv")),
      partial_(path_) {
    partial_ += ".partial";
    stream_.exceptions(std::ios::failbit | std::ios::badbit);
    stream_.open(partial_, std::ios::binary);
    stream_.imbue(std::locale::classic());
    stream_ << (layout == Layout::Inset ? layoutPrefix : spacingPrefix) << seed << controllerTag << controller;
    if (layout == Layout::Inset) {
        stream_ << insetTag;
    }
    stream_ << '\n' << columns << '\n';
}

void EpisodeLog::frame(const State& before, Input input, const Step& step, const State& after) {
    stream_ << frameLine(before, input, step, after) << '\n';
}

void EpisodeLog::finish(const State& state, std::string_view stopReason) {
    const auto reason = state.outcome == Outcome::Active ? stopReason : outcomeName(state.outcome);
    stream_ << footerPrefix << reason << '\n';
    stream_.close();
    std::filesystem::rename(partial_, path_);
}

void verifyReplay(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string line;
    if (!std::getline(file, line)) {
        throw std::runtime_error("Unsupported or missing replay header");
    }
    const auto prefix = std::string_view(line).substr(0, spacingPrefix.size());
    if (prefix != spacingPrefix && prefix != originalPrefix && prefix != layoutPrefix) {
        throw std::runtime_error("Unsupported or missing replay header");
    }
    const auto ruleset = prefix == originalPrefix ? Ruleset::Original : Ruleset::Spacing;
    const auto layout = prefix == layoutPrefix ? Layout::Inset : Layout::Standard;
    const auto endSeed = line.find(controllerTag, prefix.size());
    if (endSeed == std::string::npos || endSeed + controllerTag.size() == line.size()) {
        throw std::runtime_error("Missing replay controller");
    }
    const auto controller = std::string_view(line).substr(endSeed + controllerTag.size());
    if (prefix == layoutPrefix && controller != "external\tlayout=inset") {
        throw std::runtime_error("Unsupported or missing replay layout");
    }
    const auto seed = parseInteger<std::uint32_t>(
        std::string_view(line).substr(prefix.size(), endSeed - prefix.size()));
    if (!std::getline(file, line) || line != columns) {
        throw std::runtime_error("Unexpected replay columns");
    }
    Arena arena(seed, ruleset, layout);
    while (std::getline(file, line)) {
        const State before = arena.state();
        if (line.compare(0, footerPrefix.size(), footerPrefix) == 0) {
            const std::string_view reason = std::string_view(line).substr(footerPrefix.size());
            const bool valid = before.outcome == Outcome::Active ? activeStop(reason)
                : reason == outcomeName(before.outcome);
            if (!valid || file.peek() != std::char_traits<char>::eof() || file.bad()) {
                throw std::runtime_error("Invalid replay ending");
            }
            std::cout << "Replay verified: seed=" << seed << " ticks=" << before.tick
                      << " outcome=" << reason << '\n';
            return;
        }
        if (before.outcome != Outcome::Active) {
            throw std::runtime_error("Replay has frames after the episode ended");
        }
        const auto input = frameInput(line, before.tick);
        const auto step = arena.advance(input);
        if (line != frameLine(before, input, step, arena.state())) {
            throw std::runtime_error("Replay diverged at tick " + std::to_string(before.tick));
        }
    }
    throw std::runtime_error("Incomplete replay, missing episode ending");
}

}  // namespace exanima::sandbox
