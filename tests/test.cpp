#include "bellfoundry/patch.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
using namespace bellfoundry;
using Samples = std::vector<float>;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #expr); } while (false)

double energy(const Samples& x) {
    double sum = 0;
    for (double v : x) sum += v*v;
    return sum;
}

// A normalized high-frequency measure, insensitive to overall strike gain.
double brightness(const Samples& x) {
    double total = 0;
    for (std::size_t i = 1; i < x.size(); ++i) total += std::pow(x[i] - x[i-1], 2);
    return total / energy(x);
}

Samples take(Bell& bell, std::size_t n, std::size_t block = 48000) {
    Samples samples(n);
    for (std::size_t i = 0; i < n; i += block) bell.render(samples.data()+i, std::min(block, n-i));
    return samples;
}

Samples single(Strike hit, Design design = {}, std::size_t block = 128) {
    Bell bell;
    CHECK(bell.cast(design));
    CHECK(bell.strike(hit));
    return take(bell, 7200, block);
}

void casting() {
    Bell b;
    CHECK(!b.active() && !b.strike({}));
    CHECK(energy(take(b, 5)) == 0);
    CHECK(b.cast({}) && b.modeCount() == 64);
    const auto g = b.geometry();
    CHECK(g.diameter > 1.7 && g.diameter < 1.9);
    CHECK(std::abs((b.mode(2).hz+b.mode(3).hz)/2 - Design{}.pitch) < 1e-8);
    for (std::size_t i = 0; i < b.modeCount(); i+=2) {
        CHECK(b.mode(i).hz < b.mode(i+1).hz);
        CHECK(b.mode(i).order == b.mode(i+1).order);
    }
    Design d;
    Bell reduced;
    for (unsigned n=2; n<=64; n+=2) {
        d.modes = n;
        CHECK(reduced.cast(d) && reduced.modeCount() == n);
        for (unsigned i=0; i<n; ++i) {
            CHECK(reduced.mode(i).hz == b.mode(i).hz);
            CHECK(reduced.mode(i).t60 == b.mode(i).t60);
        }
    }
    CHECK(single({}, d) == single({}));
    d.modes = 2;
    CHECK(single({}, d) != single({}));
    for (unsigned n : {0, 1, 3, 2049, 2050}) {
        d.modes = n;
        CHECK(!reduced.cast(d));
    }
    d = {};
    d.pitch *= 2;
    d.split = 0;
    CHECK(b.cast(d));
    CHECK(std::abs(8*b.geometry().mass - g.mass) < 1e-8);
    for (std::size_t i = 0; i < b.modeCount(); i+=2) {
        CHECK(b.mode(i).hz == b.mode(i+1).hz);
        CHECK(b.mode(i).t60 == b.mode(i+1).t60);
    }
    // Bad input must not discard a ringing bell.
    CHECK(b.strike({}));
    d.decay = std::numeric_limits<double>::quiet_NaN();
    CHECK(!b.cast(d) && !b.cast({}, 0) && !b.cast({}, 384000));
    CHECK(!b.strike({Mallet::Wood, 0}) && !b.strike({Mallet::Felt, 1, 2}));
    CHECK(energy(take(b, 1500)) > 0);
    b.silence();
    CHECK(!b.active() && energy(take(b, 128)) == 0);
}

void impacts() {
    auto iron = single({});
    CHECK(iron == single({}, {}, 7));
    CHECK(iron == single({}, {}, 7200));
    Design other;
    ++other.seed;
    CHECK(iron != single({}, other));
    CHECK(iron != single({Mallet::Iron, 2.2, .41, 0}));
    CHECK(iron != single({Mallet::Iron, 2.2, .91, 37}));
    auto soft = single({Mallet::Iron, .3});
    CHECK(energy(iron) > energy(soft)*20);
    CHECK(brightness(iron) > 1.2 * brightness(soft));
    CHECK(brightness(single({Mallet::Steel})) > 2 * brightness(single({Mallet::Felt})));

    // Compare both a second strike while ringing and an actual overlap
    // during contact to the sum of two independent impact responses.
    Strike second{Mallet::Wood, 1.6, .76, -34};
    auto reference = single(second);
    for (std::size_t offset : {7, 1841}) {
        Bell b;
        CHECK(b.cast({}) && b.strike({}));
        take(b, offset);
        CHECK(b.strike(second));
        auto both = take(b, iron.size()-offset, 137);
        for (std::size_t i = 0; i < both.size(); ++i)
            CHECK(std::abs(both[i] - iron[i+offset] - reference[i]) < 1e-5);
    }
    Bell b;
    CHECK(b.cast({}));
    for (std::size_t i = 0; i < b.maxContacts; ++i) CHECK(b.strike({}));
    CHECK(!b.strike({}));
    take(b, 1000);
    CHECK(b.strike({}));
}

void extensions() {
    Design d;
    d.modes = Bell::maxModes;
    auto b = std::make_unique<Bell>();
    CHECK(b->cast(d) && b->modeCount() == 2048);
    auto smaller = std::make_unique<Bell>();
    for (unsigned limit : {64, 66, 128, 512, 1024, 2046}) {
        d.modes = limit;
        CHECK(smaller->cast(d) && smaller->modeCount() == limit);
        for (unsigned i=0; i<limit; ++i) {
            CHECK(b->mode(i).hz == smaller->mode(i).hz);
            CHECK(b->mode(i).t60 == smaller->mode(i).t60);
            CHECK(b->mode(i).family == smaller->mode(i).family);
        }
    }
    d.modes = 2048;
    d.damping = 4;
    CHECK(smaller->cast(d));
    bool high = false;
    for (std::size_t i=0; i<b->modeCount(); i+=2) {
        const auto& a = b->mode(i);
        CHECK(a.hz > 0 && a.hz < b->mode(i+1).hz);
        CHECK(a.family == b->mode(i+1).family);
        CHECK(a.hz == smaller->mode(i).hz);
        if (a.hz < 690) CHECK(a.t60 == smaller->mode(i).t60);
        if (a.hz > 4000) {
            CHECK(a.t60 == 4*smaller->mode(i).t60);
            high = true;
        }
    }
    CHECK(high);
    d.damping = .24;
    CHECK(!smaller->cast(d));
    d.damping = 1;
    CHECK(single({},d,13) == single({},d,7200));
    // The solos partition the same bank; no solo-only normalization. The
    // first family must reproduce the old dry instrument sample for sample.
    auto all = single({},d);
    Samples sum(all.size());
    for (Family f : {Family::Original, Family::Rim, Family::Axial, Family::Shell, Family::Local}) {
        b->silence();
        b->listen(d.modes, f);
        CHECK(b->strike({}));
        auto solo = take(*b, sum.size());
        CHECK(energy(solo) > 0);
        if (f == Family::Original) CHECK(solo == single({}));
        for (std::size_t i=0; i<sum.size(); ++i) sum[i] += solo[i];
    }
    for (std::size_t i=0; i<sum.size(); ++i) CHECK(std::abs(sum[i]-all[i]) < 1e-5);
}

void monitoring() {
    Design d;
    d.modes = 2048;
    d.pitch = 58.75;
    auto ref = std::make_unique<Bell>();
    auto solo = std::make_unique<Bell>();
    CHECK(ref->cast(d) && solo->cast(d));
    CHECK(solo->activeModes() == 0);
    CHECK(ref->strike({}) && solo->strike({}));
    CHECK(solo->activeModes() == d.modes);
    take(*ref, 8192);
    take(*solo, 512);
    solo->listen(10, Family::All);
    take(*solo, 4096, 113);
    CHECK(solo->activeModes() == 10);
    solo->listen(d.modes, Family::All);
    take(*solo, 3584, 128);
    CHECK(solo->activeModes() == ref->activeModes());
    const auto a = take(*ref, 4096), b = take(*solo, 4096);
    for (std::size_t i=0; i<a.size(); ++i) CHECK(std::abs(a[i]-b[i]) < 1e-6);
    // A second impact also has to advance any hidden states.
    solo->listen(d.modes, Family::Rim);
    take(*solo, 5000);
    take(*ref, 5000);
    CHECK(ref->strike({}) && solo->strike({}));
    solo->listen(d.modes, Family::All);
    const auto c = take(*ref, 4096), e = take(*solo, 4096);
    for (std::size_t i=512; i<c.size(); ++i) CHECK(std::abs(c[i]-e[i]) < 1e-6);
    take(*solo, 48000);
    CHECK(solo->activeModes() > 0 && solo->activeModes() < d.modes);
    solo->silence();
    CHECK(solo->activeModes() == 0);

    // Increase the bank during a collision: only the new impact should
    // excite the newly added modes. Shared modes must keep their phase.
    ref->silence();
    ref->listen(10, Family::All);
    solo->listen(10, Family::All);
    CHECK(ref->strike({}) && solo->strike({}));
    take(*ref, 5);
    take(*solo, 5);
    solo->listen(d.modes, Family::All);
    CHECK(solo->activeModes() == 10);
    CHECK(solo->strike({}) && solo->activeModes() == d.modes);
    const auto base = take(*ref, 4096), combined = take(*solo, 4096);
    const auto added = single({},d);
    for (std::size_t i=0; i<combined.size(); ++i)
        CHECK(std::abs(combined[i]-base[i]-added[i]) < 1e-5);
}

void stability() {
    // Stress tiny, very hard contacts at low sample rates, and large,
    // compliant contacts at the other extreme. Check Nyquist culling too.
    for (int rate : {32000, 44100, 48000, 192000}) {
        for (auto patch : presets) for (double pitch : {45., 1200.}) {
            for (auto alloy : {Alloy::Bronze, Alloy::Brass, Alloy::Steel}) {
                auto d = patch.design;
                d.alloy = alloy;
                d.pitch = pitch;
                d.split = 4;
                d.modes = 2048;
                d.damping = pitch == 45 ? .25 : 4;
                Bell b;
                CHECK(b.cast(d, rate));
                CHECK(b.modeCount() > 0 && b.modeCount()%2 == 0);
                if (pitch == 1200) CHECK(b.modeCount() < d.modes);
                for (std::size_t i=0; i<b.modeCount(); ++i) CHECK(b.mode(i).hz < rate * .455);
                for (auto m : {Mallet::Steel, Mallet::Felt}) {
                    b.silence();
                    CHECK(b.strike({m, 5}));
                    auto samples = take(b, 4096);
                    CHECK(energy(samples) > 0);
                    for (auto v : samples) CHECK(std::abs(v) < 4);
                }
            }
        }
    }
}

void rooms() {
    auto instrument = std::make_unique<Instrument>();
    Samples audio(48000);
    Design d;
    d.pitch = 1200;
    d.decay = .2;
    for (auto space : {Space::Dry, Space::Tower, Space::Cathedral}) {
        CHECK(instrument->cast(d, space));
        for (int j=0;j<4;++j) CHECK(instrument->strike({Mallet::Steel, 5}));
        instrument->render(audio.data(), audio.size()/2);
        CHECK(energy(audio)>0);
        bool stereo = false;
        for (std::size_t i=0;i<audio.size();i+=2) {
            CHECK(std::abs(audio[i]) <= 1 && std::abs(audio[i+1]) <= 1);
            if (audio[i]!=audio[i+1]) stereo = true;
        }
        CHECK(stereo == (space!=Space::Dry));
        instrument->silence();
        instrument->render(audio.data(), audio.size()/2);
        CHECK(energy(audio)==0 && !instrument->active());
        CHECK(instrument->strike({}));
        for (int j=0; j<36 && instrument->active(); ++j) instrument->render(audio.data(), audio.size()/2);
        CHECK(!instrument->active());
        instrument->render(audio.data(), audio.size()/2);
        CHECK(energy(audio)==0);
    }
}
} // namespace

int main() {
    try { casting(); impacts(); extensions(); monitoring(); stability(); rooms(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
