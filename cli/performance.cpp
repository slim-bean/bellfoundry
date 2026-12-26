#include "performance.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace performance {
using bellfoundry::Carillon;
namespace {
// Split only at event boundaries, including events between audio blocks.
struct Player {
    Carillon& synth;
    const Score& score;
    std::size_t next = 0, peakModes = 0;
    std::array<float, 2 * Carillon::block> samples{};

    void render(std::size_t frame, std::size_t n, bool measure) {
        auto out = samples.data();
        const auto end = frame + n;
        while (frame < end) {
            const auto first = next;
            while (next < score.events.size() && score.events[next].frame == frame) {
                const auto& e = score.events[next++];
                if (!synth.strike(e.bell, e.strike)) throw std::runtime_error("Too many simultaneous contacts on one bell");
            }
            if (measure && next != first) peakModes = std::max(peakModes, synth.activeModes());
            const auto stop = next == score.events.size() ? end : std::min(end, score.events[next].frame);
            synth.render(out, stop-frame);
            out += 2 * (stop-frame);
            frame = stop;
        }
    }
};

template<class Output>
void write(Carillon& synth, const Score& score, Output& out) {
    Player player{synth, score};
    std::array<std::int16_t, 2 * Carillon::block> pcm;
    for (std::size_t i = 0; i < score.frames; i += Carillon::block) {
        const auto n = std::min(Carillon::block, score.frames-i);
        player.render(i, n, false);
        for (std::size_t j = 0; j < n; ++j) {
            const double fade = std::min(1., (score.frames - 1 - i - j) / (.05 * output::rate));
            for (auto k : {j * 2, j * 2 + 1})
                pcm[k] = static_cast<std::int16_t>(std::lround(32767 * fade * player.samples[k]));
        }
        out.write(pcm.data(), n);
    }
    out.finish();
}
} // namespace

void perform(Carillon& synth, const Score& score, output::Wave& wav) { write(synth, score, wav); }
void perform(Carillon& synth, const Score& score, output::Playback& device) { write(synth, score, device); }

void benchmark(Carillon& synth, const Score& score) {
    using Clock = std::chrono::steady_clock;
    Player player{synth, score};
    std::vector<double> times;
    times.reserve(score.frames / Carillon::block);
    constexpr double budget = Carillon::block * 1000. / output::rate;
    double total = 0, energy = 0;
    std::size_t over = 0;
    for (std::size_t i = 0; i < score.frames; i += Carillon::block) {
        const auto n = std::min(Carillon::block, score.frames-i);
        const auto begin = Clock::now();
        player.render(i, n, true);
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
        total += ms;
        if (n == Carillon::block) {
            times.push_back(ms);
            if (ms > budget) ++over;
        }
        for (std::size_t j = 0; j < 2*n; ++j) energy += player.samples[j] * player.samples[j];
    }
    std::sort(times.begin(), times.end());
    const double duration = score.frames * 1000. / output::rate;
    std::cout << score.bells.size() << " bells, " << score.events.size() << " strikes, "
              << player.peakModes << " peak active modes, " << synth.threads() << " threads, "
              << (synth.vectorized() ? "AVX2" : "scalar") << '\n'
              << std::fixed << std::setprecision(3) << duration/1000 << " s audio in " << total/1000
              << " s DSP (" << duration/total << "x realtime), RMS " << std::setprecision(6)
              << std::sqrt(energy / (score.frames*2)) << '\n'
              << Carillon::block << " frames: " << std::setprecision(3) << budget << " ms budget; "
              << "p50 " << times[times.size()/2] << ", p95 " << times[times.size()*95/100]
              << ", p99 " << times[times.size()*99/100] << ", max " << times.back() << " ms; "
              << over << '/' << times.size() << " over budget\n";
}
} // namespace performance
