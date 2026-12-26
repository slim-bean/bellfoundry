#pragma once

#include "bellfoundry/carillon.hpp"
#include "output.hpp"

namespace performance {
struct Event {
    std::size_t frame;
    bellfoundry::Strike strike;
    std::size_t bell = 0;
};

struct Score {
    std::vector<bellfoundry::Patch> bells;
    std::vector<Event> events;
    std::size_t frames;
};

void perform(bellfoundry::Carillon& synth, const Score& score, output::Wave& wav);
void perform(bellfoundry::Carillon& synth, const Score& score, output::Playback& device);
void benchmark(bellfoundry::Carillon& synth, const Score& score);
} // namespace performance
