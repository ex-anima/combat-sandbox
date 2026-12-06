#include "episode.h"

#include <array>
#include <charconv>
#include <cmath>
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

template <class Number>
Number parseNumber(std::string_view value) {
    Number result{};
    if (value.empty()) {
        throw std::runtime_error("Missing replay number");
    }
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::runtime_error("Invalid replay number");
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

Action parseAction(std::string_view value) {
    for (const auto candidate : actions) {
        if (actionName(candidate) == value) {
            return candidate;
        }
    }
    throw std::runtime_error("Unknown replay action");
}

Input frameInput(std::string_view& fields, std::uint32_t tick) {
    if (parseNumber<std::uint32_t>(nextField(fields)) != tick) {
        throw std::runtime_error("Unordered replay frames");
    }
    const int x = parseNumber<int>(nextField(fields));
    const int y = parseNumber<int>(nextField(fields));
    if (x < -1 || x > 1 || y < -1 || y > 1) {
        throw std::runtime_error("Out-of-range replay input");
    }
    return {x, y, parseAction(nextField(fields))};
}

struct ReplayHeader {
    std::uint32_t seed;
    Ruleset ruleset;
    Layout layout;
};

ReplayHeader readReplayHeader(std::istream& file) {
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
    const auto seed = parseNumber<std::uint32_t>(
        std::string_view(line).substr(prefix.size(), endSeed - prefix.size()));
    if (!std::getline(file, line) || line != columns) {
        throw std::runtime_error("Unexpected replay columns");
    }
    return {seed, ruleset, layout};
}

void checkReplayEnding(std::istream& file, std::string_view reason, Outcome outcome) {
    const bool valid = outcome == Outcome::Active
        ? reason == "limit" || reason == "stopped" || reason == "restart"
        : reason == outcomeName(outcome);
    if (!valid || file.peek() != std::char_traits<char>::eof() || file.bad()) {
        throw std::runtime_error("Invalid replay ending");
    }
}

int nonNegative(std::string_view value, int max = std::numeric_limits<int>::max()) {
    const auto number = parseNumber<int>(value);
    if (number < 0 || number > max) {
        throw std::runtime_error("Out-of-range replay value");
    }
    return number;
}

Vec2 readVector(std::string_view& fields) {
    const auto x = parseNumber<float>(nextField(fields));
    const auto y = parseNumber<float>(nextField(fields));
    if (!std::isfinite(x) || !std::isfinite(y)) {
        throw std::runtime_error("Non-finite replay vector");
    }
    return {x, y};
}

Actor readActor(std::string_view& fields, int maxHealth, bool last = false) {
    const auto position = readVector(fields);
    if (position.x < 0 || position.x > arenaWidth || position.y < 0 || position.y > arenaHeight) {
        throw std::runtime_error("Replay actor position is outside the arena");
    }
    return {position, nonNegative(last ? fields : nextField(fields), maxHealth)};
}

Outcome parseOutcome(std::string_view value) {
    for (const auto outcome : {Outcome::Active, Outcome::Won, Outcome::Lost}) {
        if (value == outcomeName(outcome)) {
            return outcome;
        }
    }
    throw std::runtime_error("Unknown replay outcome");
}

State readRecordedFrame(std::string_view fields, State& next) {
    State before{};
    before.tick = next.tick;
    if (before.tick == std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("Replay has too many frames");
    }
    frameInput(fields, before.tick);
    parseAction(nextField(fields));
    before.player = readActor(fields, playerMaxHealth);
    before.enemy = readActor(fields, enemyMaxHealth);
    before.meleeCooldown = nonNegative(nextField(fields));
    before.rangedCooldown = nonNegative(nextField(fields));
    before.parryCooldown = nonNegative(nextField(fields));
    before.dodgeCooldown = nonNegative(nextField(fields));
    before.parryTicks = nonNegative(nextField(fields));
    before.dodgeTicks = nonNegative(nextField(fields));
    before.enemyWindup = nonNegative(nextField(fields));
    before.enemyRecovery = nonNegative(nextField(fields));
    before.projectile.ticks = nonNegative(nextField(fields));
    before.projectile.position = readVector(fields);
    before.projectile.velocity = readVector(fields);
    before.dodgeDirection = readVector(fields);
    nonNegative(nextField(fields), enemyMaxHealth);  // Damage to opponent
    nonNegative(nextField(fields), playerMaxHealth); // Damage to player
    nonNegative(nextField(fields), 1);               // Parried
    nonNegative(nextField(fields), 1);               // Dodged
    // Only positions, HP and outcome are recorded after the last input.
    next.outcome = parseOutcome(nextField(fields));
    next.player = readActor(fields, playerMaxHealth);
    next.enemy = readActor(fields, enemyMaxHealth, true);
    next.tick = before.tick + 1;
    return before;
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

Replay readReplay(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open replay file");
    }
    if (file.peek() == std::char_traits<char>::eof() && !file.bad()) {
        throw std::runtime_error("Replay file is empty");
    }
    Replay replay;
    replay.seed = readReplayHeader(file).seed;
    State next{};
    std::string line;
    while (std::getline(file, line)) {
        if (line.compare(0, footerPrefix.size(), footerPrefix) == 0) {
            replay.ending = line.substr(footerPrefix.size());
            checkReplayEnding(file, replay.ending, next.outcome);
            if (replay.frames.empty()) {
                throw std::runtime_error("Replay has no recorded ticks");
            }
            replay.frames.push_back(next);
            return replay;
        }
        if (next.outcome != Outcome::Active) {
            throw std::runtime_error("Replay has frames after the episode ended");
        }
        replay.frames.push_back(readRecordedFrame(line, next));
    }
    if (file.bad()) {
        throw std::runtime_error("Cannot read replay file");
    }
    throw std::runtime_error("Incomplete replay, missing episode ending");
}

void verifyReplay(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const auto header = readReplayHeader(file);
    Arena arena(header.seed, header.ruleset, header.layout);
    std::string line;
    while (std::getline(file, line)) {
        const State before = arena.state();
        if (line.compare(0, footerPrefix.size(), footerPrefix) == 0) {
            const std::string_view reason = std::string_view(line).substr(footerPrefix.size());
            checkReplayEnding(file, reason, before.outcome);
            std::cout << "Replay verified: seed=" << header.seed << " ticks=" << before.tick
                      << " outcome=" << reason << '\n';
            return;
        }
        if (before.outcome != Outcome::Active) {
            throw std::runtime_error("Replay has frames after the episode ended");
        }
        auto fields = std::string_view(line);
        const auto input = frameInput(fields, before.tick);
        const auto step = arena.advance(input);
        if (line != frameLine(before, input, step, arena.state())) {
            throw std::runtime_error("Replay diverged at tick " + std::to_string(before.tick));
        }
    }
    throw std::runtime_error("Incomplete replay, missing episode ending");
}

}  // namespace exanima::sandbox
