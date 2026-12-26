#include "bellfoundry/carillon.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace bellfoundry;
using Audio = std::vector<float>;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #expr); } while (false)

Audio take(Carillon& synth, std::size_t frames) {
    Audio x(frames*2);
    synth.render(x.data(), frames);
    return x;
}

double difference(const Audio& a, const Audio& b) {
    CHECK(a.size() == b.size());
    double delta = 0;
    for (std::size_t j = 0; j < a.size(); ++j) {
        CHECK(std::abs(a[j]) <= 1 && std::abs(b[j]) <= 1);
        delta += std::pow(a[j] - b[j], 2);
    }
    return delta;
}

void validation() {
    const auto bad = [](const std::vector<Patch>& patches, Ensemble setup) {
        try { Carillon invalid(patches, setup); }
        catch (const std::invalid_argument&) { return true; }
        return false;
    };
    CHECK(bad({}, {}));
    CHECK(bad(std::vector<Patch>(Carillon::maxBells+1), {}));
    Patch p;
    p.family = Family::Shell;
    CHECK(bad({p}, {}));
    p = {};
    Ensemble s;
    s.threads = 0;
    CHECK(bad({p}, s));
    s.threads = Carillon::maxThreads+1;
    CHECK(bad({p}, s));
    s = {};
    s.sympathy = 1.01;
    CHECK(bad({p}, s));
    s.sympathy = std::numeric_limits<double>::quiet_NaN();
    CHECK(bad({p}, s));
    s = {};
    s.gain = -1;
    CHECK(bad({p}, s));
    s = {};
    s.sampleRate = 192001;
    CHECK(bad({p}, s));
}

void independence() {
    Patch a = presets[1], b = presets[2];
    Ensemble s;
    s.threads = 8;
    s.simd = false;
    Carillon pair({a, b}, s);
    CHECK(pair.threads() == 2 && !pair.vectorized());
    CHECK(!pair.active() && pair.activeModes() == 0);
    CHECK(!pair.strike(2, {}));
    CHECK(pair.strike(0, a.strike));
    CHECK(pair.bell(0).active() && !pair.bell(1).active());
    for (int j = 0; j < 3; ++j) CHECK(pair.strike(0, a.strike));
    CHECK(!pair.strike(0, a.strike));
    CHECK(pair.strike(1, b.strike));
    CHECK(pair.activeModes() == 64 + 48);
    pair.silence();
    CHECK(!pair.active() && take(pair, 512) == Audio(1024));

    auto first = std::make_unique<Instrument>();
    auto second = std::make_unique<Instrument>();
    CHECK(first->cast(a.design) && second->cast(b.design));
    Strike soft{Mallet::Steel, .4};
    CHECK(first->strike(soft) && pair.strike(0, soft));
    Audio lead(714);
    first->render(lead.data(), 357);
    CHECK(lead == take(pair, 357));
    CHECK(first->strike(soft) && second->strike(soft));
    CHECK(pair.strike(0, soft) && pair.strike(1, soft));
    auto combined = take(pair, 4096);
    Audio x(8192), y(8192);
    first->render(x.data(), 4096);
    second->render(y.data(), 4096);
    for (std::size_t j = 0; j < x.size(); ++j) CHECK(std::abs(combined[j]-x[j]-y[j]) < 1e-6);
}

void parallel() {
    std::vector<Patch> p(9);
    for (std::size_t i = 0; i < p.size(); ++i) {
        p[i] = presets[i%3];
        p[i].design.modes = i == 0 ? 2048 : 262;
        p[i].design.pitch = 90 + 103*i;
    }
    p[2].family = Family::Local;
    Ensemble setup;
    setup.space = Space::Cathedral;
    setup.sympathy = .8;
    setup.gain = .25;
    Carillon one(p, setup);
    setup.threads = 4;
    Carillon many(p, setup);
    setup.simd = false;
    Carillon reference(p, setup);
    for (std::size_t i = 0; i < p.size(); ++i) {
        for (auto* c : {&one, &many, &reference}) CHECK(c->strike(i, p[i].strike));
    }
    for (int n : {1, 4, 21, 567, 4000, 11, 1024, 9000}) {
        if (n == 567 || n == 11) {
            for (auto* c : {&one, &many, &reference}) CHECK(c->strike(0, {}));
        }
        const auto a = take(one, n), b = take(many, n), c = take(reference, n);
        CHECK(a == b);
        CHECK(difference(a, c) / n < 1e-11);
        CHECK(one.activeModes() == reference.activeModes());
    }
    CHECK(many.active());
    many.silence();
    CHECK(!many.active() && take(many, 4800) == Audio(9600));
}

void sympathy() {
    Patch source;
    source.design.pitch = 220;
    source.design.split = 0;
    source.design.modes = 10;
    Patch tuned = source, offset = source;
    tuned.design.pitch = 440;
    offset.design.pitch = 473;
    Ensemble setup;
    setup.sympathy = 1;
    Carillon dry({source}), alone({source}, setup), coupled({source, tuned}, setup), other({source, offset}, setup);
    for (auto* c : {&dry, &alone, &coupled, &other}) CHECK(c->strike(0, {}));
    const auto x = take(dry, 24000);
    CHECK(x == take(alone, 24000)); // no self-coupling
    const double resonant = difference(x, take(coupled, 24000));
    CHECK(resonant > 1e-5 && resonant > 10 * difference(x, take(other, 24000)));
    CHECK(!coupled.bell(1).active()); // the receiver never had a mechanical impact
    source.design.pitch = 1200;
    source.design.decay = .2;
    source.design.modes = 2;
    Carillon shortTail({source, source}, setup);
    CHECK(shortTail.strike(0, {}));
    for (int i = 0; i < 12 && shortTail.active(); ++i) take(shortTail, 48000);
    CHECK(!shortTail.active());
}
} // namespace

int main() {
    try { validation(); independence(); parallel(); sympathy(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
