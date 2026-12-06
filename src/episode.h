#pragma once

#include "arena.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace exanima::sandbox {

class EpisodeLog {
public:
    EpisodeLog(const std::filesystem::path& directory, unsigned episode,
               std::uint32_t seed, std::string_view controller, Layout layout = Layout::Standard);

    void frame(const State& before, Input input, const Step& step, const State& after);
    void finish(const State& state, std::string_view stopReason);

private:
    std::filesystem::path path_;
    std::filesystem::path partial_;
    std::ofstream stream_;
};

struct Replay {
    std::uint32_t seed = 0;
    // One state before each recorded input, then the final actor state.
    std::vector<State> frames;
    std::string ending;
};

void createRecordingDirectory(const std::filesystem::path& path);
Replay readReplay(const std::filesystem::path& path);
void verifyReplay(const std::filesystem::path& path);

}  // namespace exanima::sandbox
