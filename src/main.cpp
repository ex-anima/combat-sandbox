#include "arena.h"
#include "episode.h"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace exanima::sandbox {

#ifdef _WIN32
int playWindow(std::uint32_t seed, const std::filesystem::path& recording,
               const std::filesystem::path& watch);
#endif

namespace {

using Arguments = std::basic_string_view<std::filesystem::path::value_type>;

#ifdef _WIN32
#define ARG(text) L##text
#else
#define ARG(text) text
#endif

struct Options {
    std::uint32_t seed = 42;
    std::optional<std::uint32_t> ticks;
    std::optional<Policy> policy;
    std::filesystem::path recording;
    std::filesystem::path replay;
    std::filesystem::path watch;
    bool headless = false;
    bool stdio = false;
    bool movementObservation = false;
    bool movementProbe = false;
    Layout layout = Layout::Standard;
};

std::uint32_t number(Arguments value) {
    if (value.empty() || value.find_first_not_of(ARG("0123456789")) != Arguments::npos) {
        throw std::runtime_error("Expected a non-negative 32-bit integer");
    }
    std::uint32_t result{};
    for (const auto digit : value) {
        const auto number = static_cast<std::uint32_t>(digit - ARG('0'));
        if (result > (std::numeric_limits<std::uint32_t>::max() - number) / 10) {
            throw std::runtime_error("Expected a non-negative 32-bit integer");
        }
        result = result * 10 + number;
    }
    return result;
}

Options parse(int argc, const Arguments::value_type* const* argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const Arguments arg = argv[i];
        const auto value = [&] {
            if (++i == argc || Arguments(argv[i]).empty() || Arguments(argv[i]).substr(0, 2) == ARG("--")) {
                throw std::runtime_error("Missing option value");
            }
            return Arguments(argv[i]);
        };
        if (arg == ARG("--headless")) {
            options.headless = true;
        } else if (arg == ARG("--policy-stdio")) {
            options.stdio = true;
        } else if (arg == ARG("--movement-observation")) {
            options.movementObservation = true;
        } else if (arg == ARG("--movement-probe-stdio")) {
            options.movementProbe = true;
        } else if (arg == ARG("--layout")) {
            const auto layout = value();
            if (layout == ARG("inset")) {
                options.layout = Layout::Inset;
            } else if (layout == ARG("standard")) {
                options.layout = Layout::Standard;
            } else {
                throw std::runtime_error("--layout must be standard or inset");
            }
        } else if (arg == ARG("--seed")) {
            options.seed = number(value());
        } else if (arg == ARG("--ticks")) {
            options.ticks = number(value());
            if (*options.ticks == 0) {
                throw std::runtime_error("--ticks must be greater than zero");
            }
        } else if (arg == ARG("--policy")) {
            const auto policy = value();
            if (policy == ARG("cautious")) {
                options.policy = Policy::Cautious;
            } else if (policy == ARG("aggressive")) {
                options.policy = Policy::Aggressive;
            } else {
                throw std::runtime_error("--policy must be cautious or aggressive");
            }
        } else if (arg == ARG("--record")) {
            options.recording = value();
        } else if (arg == ARG("--replay")) {
            options.replay = value();
        } else if (arg == ARG("--watch")) {
            options.watch = value();
        } else {
            throw std::runtime_error("Unknown option. Run with --help.");
        }
    }
    if (!options.replay.empty() && argc != 3) {
        throw std::runtime_error("--replay must be used by itself");
    }
    if (!options.watch.empty() && argc != 3) {
        throw std::runtime_error("--watch must be used by itself");
    }
    if (options.stdio && (options.headless || options.policy)) {
        throw std::runtime_error("--policy-stdio is a separate controller mode");
    }
    if (options.movementProbe && (options.stdio || options.headless || options.ticks || options.policy
                                  || !options.recording.empty())) {
        throw std::runtime_error("--movement-probe-stdio is a separate query mode");
    }
    if (options.movementObservation && !options.stdio) {
        throw std::runtime_error("--movement-observation needs --policy-stdio");
    }
    if (options.layout != Layout::Standard && !(options.stdio || options.movementProbe)) {
        throw std::runtime_error("--layout inset needs a standard-input mode");
    }
    if (!(options.headless || options.stdio) && (options.policy || options.ticks)) {
        throw std::runtime_error("--policy requires --headless; --ticks requires a headless controller");
    }
    return options;
}

void printHelp() {
    std::cout << "exanima-sandbox [--seed N] [--record NEW_DIRECTORY]\n"
              << "exanima-sandbox --headless [--policy cautious|aggressive] [--seed N]\n"
              << "               [--ticks N] [--record NEW_DIRECTORY]\n"
              << "exanima-sandbox --policy-stdio [--seed N] [--ticks N] [--record NEW_DIRECTORY]\n"
              << "               [--movement-observation] [--layout standard|inset]\n"
              << "exanima-sandbox --movement-probe-stdio [--layout standard|inset]\n"
              << "exanima-sandbox --replay EPISODE.tsv\n"
              << "exanima-sandbox --watch EPISODE.tsv (Windows)\n";
}

void writeMovementAvailability(const std::array<float, 8>& values) {
    for (const float value : values) {
        std::cout << '\t' << value;
    }
}

void useMachineOutput() {
    std::cout.imbue(std::locale::classic());
    std::cout << std::setprecision(std::numeric_limits<float>::max_digits10);
}

void runMovementProbe(Layout layout) {
    const auto bounds = movementBounds(layout);
    useMachineOutput();
    std::cout << "bounds\t" << bounds.left << '\t' << bounds.right << '\t' << bounds.top << '\t' << bounds.bottom << '\n';
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream fields(line);
        fields.imbue(std::locale::classic());
        Vec2 position;
        std::string extra;
        if (!(fields >> position.x >> position.y) || fields >> extra || !std::isfinite(position.x) || !std::isfinite(position.y)
            || position.x < bounds.left || position.x > bounds.right || position.y < bounds.top || position.y > bounds.bottom) {
            throw std::runtime_error("Expected one in-bounds x y position per probe request");
        }
        std::cout << "probe";
        writeMovementAvailability(movementAvailability(position, bounds));
        std::cout << '\n';
    }
}

Input readController(const Arena& arena, bool movementObservation) {
    const State& s = arena.state();
    std::cout << "state\t" << s.tick << '\t' << s.player.position.x << '\t' << s.player.position.y
              << '\t' << s.enemy.position.x << '\t' << s.enemy.position.y
              << '\t' << s.player.health << '\t' << s.enemy.health
              << '\t' << s.meleeCooldown << '\t' << s.rangedCooldown << '\t' << s.parryCooldown
              << '\t' << s.dodgeCooldown << '\t' << s.enemyWindup << '\t' << s.enemyRecovery
              << '\t' << s.projectile.ticks << '\t' << s.parryTicks << '\t' << s.dodgeTicks
              << '\t' << canReachWithMelee(s);
    if (movementObservation) {
        writeMovementAvailability(arena.movementAvailability());
    }
    std::cout << std::endl;
    std::string line;
    if (!std::getline(std::cin, line)) {
        throw std::runtime_error("External controller ended before the episode");
    }
    std::istringstream fields(line);
    Input input;
    std::string action, extra;
    if (!(fields >> input.x >> input.y >> action) || fields >> extra
        || input.x < -1 || input.x > 1 || input.y < -1 || input.y > 1) {
        throw std::runtime_error("Expected controller input: move_x move_y action");
    }
    for (auto choice : {Action::None, Action::Melee, Action::Ranged, Action::Parry, Action::Dodge}) {
        if (action == actionName(choice)) {
            input.action = choice;
            return input;
        }
    }
    throw std::runtime_error("Unknown external controller action");
}

void runHeadless(const Options& options) {
    const auto policy = options.policy.value_or(Policy::Cautious);
    const auto controller = options.stdio ? "external"
        : (policy == Policy::Cautious ? "cautious" : "aggressive");
    if (options.stdio) {
        useMachineOutput();
    }
    Arena arena(options.seed, Ruleset::Spacing, options.layout);
    std::optional<EpisodeLog> log;
    if (!options.recording.empty()) {
        createRecordingDirectory(options.recording);
        log.emplace(options.recording, 1, options.seed, controller, options.layout);
    }
    const auto tickLimit = options.ticks.value_or(3600);
    while (arena.state().tick < tickLimit && arena.state().outcome == Outcome::Active) {
        const State before = arena.state();
        const auto input = options.stdio ? readController(arena, options.movementObservation) : baseline(before, policy);
        const auto step = arena.advance(input);
        if (log) {
            log->frame(before, input, step, arena.state());
        }
    }
    const auto& state = arena.state();
    if (log) {
        log->finish(state, "limit");
    }
    if (options.stdio) {
        std::cout << "end\t" << state.tick << '\t' << state.player.health << '\t' << state.enemy.health
                  << '\t' << (state.outcome == Outcome::Active ? "limit" : outcomeName(state.outcome))
                  << std::endl;
        return;
    }
    std::cout << "policy=" << controller << " seed=" << options.seed << " ticks=" << state.tick
              << " player_hp=" << state.player.health << " enemy_hp=" << state.enemy.health
              << " outcome=" << (state.outcome == Outcome::Active ? "limit" : outcomeName(state.outcome))
              << '\n';
}

}  // namespace

int run(int argc, const Arguments::value_type* const* argv) {
    try {
        if (argc == 2 && Arguments(argv[1]) == ARG("--help")) {
            printHelp();
            return 0;
        }
        const auto options = parse(argc, argv);
        if (!options.replay.empty()) {
            verifyReplay(options.replay);
        } else if (options.movementProbe) {
            runMovementProbe(options.layout);
        } else if (options.headless || options.stdio) {
            runHeadless(options);
        } else {
#ifdef _WIN32
            return playWindow(options.seed, options.recording, options.watch);
#else
            throw std::runtime_error("The player window requires Windows. Use --headless or --replay.");
#endif
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Sandbox: " << error.what() << '\n';
        return 1;
    }
}

}  // namespace exanima::sandbox

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    return exanima::sandbox::run(argc, argv);
}
