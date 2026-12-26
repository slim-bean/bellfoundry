// Offline gong listening study. A bank of split plate modes with transient
// frequency shifts and delayed high-mode bloom, not a measured plate solver.
#include "bellfoundry/instrument.hpp"
#include "output.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <random>
#include <vector>

namespace {
constexpr double tau = 6.283185307179586;
constexpr int rate = output::rate, frames = rate * 18;
struct Gong {
    const char* name;
    double hz, bend, glide, sustain, wash, rise;
    double ratios[8];
};
constexpr Gong gongs[] = {
    {"temple", 57, .046, .46, 4.1, .21, .30, {1, 1.53, 2.04, 2.67, 3.17, 4.21, 5.83, 7.16}},
    {"tam-tam", 44, .115, .31, 3.55, .88, .54, {1, 1.36, 1.82, 2.31, 2.96, 3.78, 4.69, 6.13}},
    {"rising", 151, -.206, .28, 2.1, .34, .12, {1, 1.63, 2.38, 2.91, 3.92, 4.78, 6.29, 8.17}},
};

void render(const Gong& g, const std::filesystem::path& dir) {
    std::mt19937 gen(1922);
    auto unit = [&] { return gen() / double(gen.max()); };
    std::vector<float> dry(frames), stereo(2*frames);
    // Integrate a decaying pitch offset in closed form. The upper partials
    // move less than the membrane-like fundamental and never reset phase.
    std::vector<double> warp(frames);
    for (int i = 0; i < frames; ++i)
        warp[i] = -g.bend * g.glide * std::expm1(-i / (rate*g.glide));
    auto mode = [&](double hz, double level, double life, double rise, double bend) {
        double phase = tau*unit(), amp = level, attack = 1;
        const double loss = std::exp(-1/(rate*life)), onset = std::exp(-1/(rate*rise));
        for (int i = 0; i < frames && amp > level*1e-5; ++i) {
            dry[i] += float(amp * (1-attack) * std::sin(phase + tau*hz*bend*warp[i]));
            phase += tau*hz/rate;
            amp *= loss;
            attack *= onset;
        }
    };
    for (double r : g.ratios) {
        double f = g.hz*r, strength = 1/std::pow(r, .87), life = g.sustain/std::sqrt(r);
        double split = .18 + unit()*.31*r;
        mode(f, strength, life, .007, 1/std::sqrt(r));
        mode(f+split, .48*strength, life*.91, .011, 1/std::sqrt(r));
    }
    // A padded beater, then many weak, inharmonic modes that crest after
    // contact. Their increasing density gives the tam-tam its metallic wash.
    mode(g.hz*1.14, 2.4, .065, .0025, 2.2);
    for (int j = 0; j < 360; ++j) {
        const double f = g.hz*3.4 + 7100*std::pow((j+unit())/360, 1.85);
        const double life = (.7+unit())*g.sustain/(2.5+f/1150);
        mode(f, g.wash*(.06+.18*unit())/(1+f/1700), life, g.rise*(.4+unit()), .035*unit());
    }
    double felt = 0, peak = 0;
    for (int i = 0; i < frames; ++i) {
        felt += .16*(2*unit()-1-felt);
        dry[i] += float(felt*.65*std::exp(-i/(.033*rate))*std::min(1., i/80.));
        peak = std::max(peak, std::abs(double(dry[i])));
    }
    for (auto& x : dry) x *= .65/peak;
    auto room = std::make_unique<bellfoundry::Room>();
    room->configure(bellfoundry::Space::Cathedral, rate);
    room->process(dry.data(), stereo.data(), frames);
    // Match energy over the first three seconds, with independent peak guard.
    double energy = 0;
    peak = 0;
    for (int i = 0; i < 2*frames; ++i) {
        if (i < 6*rate) energy += stereo[i]*stereo[i];
        peak = std::max(peak, std::abs(double(stereo[i])));
    }
    double gain = std::min(23500/peak, 3000/std::sqrt(energy/(6*rate)));
    std::vector<std::int16_t> pcm(2*frames);
    for (int i = 0; i < 2*frames; ++i) {
        double fade = std::min(1., (frames-1-i/2)/(2.*rate));
        pcm[i] = std::int16_t(std::lround(stereo[i]*gain*fade*fade*(3-2*fade)));
    }
    output::Wave wav((dir / (std::string(g.name)+".wav")).string(), frames);
    wav.write(pcm.data(), frames);
    wav.finish();
    std::cout << g.name << ": " << g.hz << " Hz, peak " << peak*gain << '\n';
}
}

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: gong-study OUTPUT_DIR\n"; return 1; }
    std::filesystem::create_directories(argv[1]);
    for (const auto& g : gongs) render(g, argv[1]);
}
