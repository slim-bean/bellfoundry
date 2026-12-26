#include "bellfoundry/bell.hpp"
#include "profiles.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace bellfoundry {
namespace {
constexpr double pi = 3.14159265358979323846;
constexpr double log1000 = 6.907755278982137;

// Using a specified integer sequence keeps a casting repeatable across hosts.
class FoundryNoise {
    std::uint32_t state;
public:
    explicit FoundryNoise(std::uint32_t seed) : state(seed) {}
    double next() noexcept {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) / 16777216.0;
    }
};

// Density, Young's modulus, Poisson ratio, relative loss and partial stretch.
struct Metal { double density, young, poisson, loss, stretch; };
constexpr Metal metals[] = {
    {8800, 105e9, .34, 1.00,  0.000},
    {8500,  96e9, .35, 1.72, -0.007},
    {7850, 204e9, .29, 0.78,  0.012},
};

// Effective compliance includes the mounting and face. Loss controls
// dissipation during compression/rebound; it isn't a restitution coefficient.
struct Hammer { double modulus, loss; };
constexpr Hammer hammers[] = {{115e9, .42}, {230e9, .20}, {8.4e9, .75}, {0.75e9, 1.45}};

bool in(double x, double lo, double hi) noexcept { return x >= lo && x <= hi; }
} // namespace

bool Bell::cast(const Design& d, int rate) noexcept {
    if (d.profile < Profile::Minster || d.profile > Profile::Temple ||
        d.alloy < Alloy::Bronze || d.alloy > Alloy::Steel ||
        !in(d.pitch, 45, 1200) || !in(d.decay, .2, 2.5) || !in(d.split, 0, 4) ||
        d.modes < 2 || d.modes > maxModes || d.modes % 2 ||
        !in(rate, 32000, 192000)) return false;

    const bool temple = d.profile == Profile::Temple;
    const bool carillon = d.profile == Profile::Carillon;
    const auto& metal = metals[static_cast<unsigned>(d.alloy)];
    modulus_ = metal.young / (1 - metal.poisson * metal.poisson);
    // Similar shells: frequency scales as wave speed / diameter, mass as D³.
    // Keep the requested pitch fixed when changing alloys; recast the size.
    const double scale = std::sqrt((modulus_ / metal.density) / (105e9 / .8844 / 8800));
    const double diameter = (temple ? 148 : carillon ? 253 : 235) * scale / d.pitch;
    geometry_ = {diameter, metal.density * (temple ? .081 : carillon ? .054 : .047) *
                           diameter * diameter * diameter};
    double sustain = d.decay / metal.loss * std::pow((temple ? 110 : 130.812783) / d.pitch, .68);
    if (carillon) sustain *= .62;

    static_assert(2 * std::size(profiles::western) <= maxModes);
    static_assert(2 * std::size(profiles::temple) <= maxModes);
    const auto* table = temple ? profiles::temple : profiles::western;
    const auto pairs = temple ? std::size(profiles::temple) : std::size(profiles::western);
    FoundryNoise random(d.seed);
    rate_ = rate;
    remaining_ = touching_ = lifetime_ = count_ = 0;
    for (std::size_t i = 0; i < pairs && count_ < d.modes; ++i) {
        const auto& p = table[i];
        // Tune the main intervals more closely than the upper partials.
        const double upper = std::max(0.0, std::log(p.ratio * .5));
        double ratio = p.ratio * (1 + (metal.stretch - (carillon ? .018 : 0)) * upper);
        const double scatter = (i < 5 ? .0014 : .007) * (random.next() - .5);
        if (p.ratio != 1 && p.ratio != 2) ratio *= 1 + scatter * d.split;
        const double center = d.pitch * ratio;
        const double spacing = (.0013 + random.next() * .0041) * d.split *
                               (temple ? 1.6 : 1) / std::sqrt(1 + .1 * ratio);
        // Reject a whole doublet before either pole approaches Nyquist.
        if (center * (1 + spacing / 2) >= rate * .455) continue;
        const double axis = pi * random.next();
        double gain = p.weight * (.90 + .20 * random.next());
        if (carillon) gain *= i == 1 ? 1.53 : i == 2 ? .62 : i == 4 ? 1.21 : .9;
        const double t60 = p.t60 * sustain * (.94 + .12 * random.next());
        const double dampingOffset = (random.next() - .5) * .042 * d.split;
        for (int direction : {-1, 1}) {
            Resonator& r = modes_[count_++];
            const double hz = center * (1 + direction * spacing * .5);
            const double seconds = t60 * (1 + direction * dampingOffset);
            r.info = {hz, seconds, gain, p.order};
            const double radius = std::exp(-log1000 / (rate * seconds));
            const double cosine = std::cos(2 * pi * hz / rate);
            r.a = 2 * radius * cosine;
            r.b = radius * radius;
            r.back = cosine / radius;
            r.y1 = r.y2 = 0;
            r.axis = axis + (direction > 0 ? pi / 2 : 0);
            r.vertical = p.vertical;
            // A stationary listener faces angle zero. Invert the radiation
            // from alternating vertical families (opposite moving surfaces).
            r.pickup = gain * std::cos(r.axis) * (p.vertical > 1.5 && p.vertical < 3 ? -1 : 1);
            r.life = static_cast<std::size_t>(1.8 * seconds * rate);
            lifetime_ = std::max(lifetime_, r.life);
        }
    }
    return true;
}

bool Bell::strike(const Strike& s) noexcept {
    if (!count_ || touching_ == maxContacts || s.mallet < Mallet::Iron || s.mallet > Mallet::Felt ||
        !in(s.velocity, .1, 5) || !in(s.height, .2, 1) || !in(s.angle, -180, 180)) return false;
    auto& c = contacts_[touching_++];
    const auto& hammer = hammers[static_cast<unsigned>(s.mallet)];
    const double effective = 1 / (1 / modulus_ + 1 / hammer.modulus);
    const double radius = .045 * geometry_.diameter;
    const double reducedMass = .009 * geometry_.mass;
    c.stiffness = (4.0 / 3) * effective * std::sqrt(radius) / reducedMass;
    c.loss = hammer.loss / s.velocity;
    c.speed = s.velocity;
    c.depth = 0;
    for (std::size_t i = 0; i < count_; ++i) {
        const auto& r = modes_[i];
        const double azimuth = r.info.order * s.angle * (pi / 180);
        const double shape = std::cos(r.vertical * pi * (.91 - s.height));
        c.weights[i] = .037 * r.pickup * std::cos(azimuth - r.axis) * shape * (.45 + .60 * s.height);
    }
    remaining_ = lifetime_;
    return true;
}

// Hunt-Crossley damped Hertz contact against a heavy target. Integrate at
// 8x only during the short collision. Return the impulse per unit striker mass.
double Bell::Contact::step(double dt) noexcept {
    double impulse = 0;
    for (int i = 0; i < 8; ++i) {
        const double dv = stiffness * depth * std::sqrt(depth) *
                          std::max(0.0, 1 + loss * speed) * dt;
        speed -= dv;
        impulse += dv;
        depth += speed * dt;
        if (depth <= 0) break;
    }
    return impulse;
}

void Bell::excite(float* out, std::size_t frames) noexcept {
    const double dt = 1.0 / (8 * rate_);
    std::size_t frame = 0;
    while (frame < frames && touching_) {
        double drive[maxModes]{};
        for (std::size_t j = touching_; j-- > 0;) {
            auto& c = contacts_[j];
            const double force = c.step(dt);
            for (std::size_t i = 0; i < count_; ++i) drive[i] += c.weights[i] * force;
            if (c.depth <= 0) {
                --touching_;
                if (j != touching_) c = contacts_[touching_];
            }
        }
        double total = 0;
        for (std::size_t i = 0; i < count_; ++i) {
            auto& r = modes_[i];
            // A velocity impulse has a damped cosine response. Advance the
            // homogeneous solution and add the impulse at times 0 and -1.
            const double next = r.a * r.y1 - r.b * r.y2 + drive[i];
            r.y2 = r.y1 + r.back * drive[i];
            r.y1 = next;
            total += next;
        }
        out[frame++] = static_cast<float>(total);
    }
    if (frame < frames) render(out + frame, frames - frame);
}

void Bell::render(float* out, std::size_t frames) noexcept {
    if (touching_) return excite(out, frames);
    std::fill_n(out, frames, 0.f);
    if (!remaining_) return;
    const auto elapsed = lifetime_ - remaining_;
    for (std::size_t i = 0; i < count_; ++i) {
        auto& r = modes_[i];
        if (r.life <= elapsed) continue;
        const auto n = std::min(frames, r.life - elapsed);
        double y = r.y1, z = r.y2;
        for (std::size_t j = 0; j < n; ++j) {
            const double next = r.a * y - r.b * z;
            z = y;
            y = next;
            out[j] += static_cast<float>(y);
        }
        r.y1 = elapsed + n == r.life ? 0 : y;
        r.y2 = elapsed + n == r.life ? 0 : z;
    }
    remaining_ -= std::min(remaining_, frames);
}

void Bell::silence() noexcept {
    remaining_ = touching_ = 0;
    for (std::size_t i = 0; i < count_; ++i) modes_[i].y1 = modes_[i].y2 = 0;
}

} // namespace bellfoundry
