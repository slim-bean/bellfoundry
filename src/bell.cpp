#include "bellfoundry/bell.hpp"
#include "extension.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

// Keep the generic binary (including the WASM lab) independent of AVX2.
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#define FOUNDRY_AVX2 1
#endif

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
struct Hammer { double modulus, loss, faceCoupling; };
constexpr Hammer hammers[] = {
    {115e9, .42, .14}, {230e9, .20, .19}, {8.4e9, .75, .095}, {0.75e9, 1.45, .010}
};

bool in(double x, double lo, double hi) noexcept { return x >= lo && x <= hi; }
} // namespace

bool Bell::cast(const Design& d, int rate) noexcept {
    if (d.profile < Profile::Minster || d.profile > Profile::Temple ||
        d.alloy < Alloy::Bronze || d.alloy > Alloy::Steel ||
        !in(d.pitch, 45, 1200) || !in(d.decay, .2, 2.5) || !in(d.split, 0, 4) ||
        !in(d.damping, .25, 4) || d.modes < 2 || d.modes > maxModes || d.modes % 2 ||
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

    const auto* table = temple ? profiles::temple : profiles::western;
    const auto original = temple ? std::size(profiles::temple) : std::size(profiles::western);
    FoundryNoise random(d.seed);
    rate_ = rate;
    elapsed_ = touching_ = live_ = count_ = struck_ = 0;
    for (std::size_t i = 0; i < maxModes/2 && count_ < d.modes; ++i) {
        const auto entry = i < original ? profiles::Extension{table[i], Family::Original}
                                        : profiles::higher(static_cast<unsigned>(i-original), temple);
        const auto& p = entry.partial;
        const double upper = std::max(0.0, std::log(p.ratio * .5));
        double ratio = p.ratio * (1 + (metal.stretch - (carillon ? .018 : 0)) * upper);
        const double scatter = (i < 5 ? .0014 : .007) * (random.next() - .5);
        if (p.ratio != 1 && p.ratio != 2) ratio *= 1 + scatter * d.split;
        const double center = d.pitch * ratio;
        const double spacing = (.0013 + random.next() * .0041) * d.split *
                               (temple ? 1.6 : 1) / std::sqrt(1 + .1 * ratio);
        const double axis = pi * random.next();
        double gain = p.weight * (.90 + .20 * random.next());
        if (carillon) gain *= i == 1 ? 1.53 : i == 2 ? .62 : i == 4 ? 1.21 : .9;
        const double high = std::clamp((center - 700) / 3300, 0., 1.);
        const double loss = 1 + (d.damping - 1) * high * high * (3 - 2*high);
        const double t60 = p.t60 * sustain * (.94 + .12 * random.next()) / loss;
        const double dampingOffset = (random.next() - .5) * .042 * d.split;
        // Consume the same draws even when a pair is culled, so changing the
        // sample rate never re-randomizes the rest of a casting.
        if (center * (1 + spacing / 2) >= rate * .455) continue;
        // Opposite moving surfaces radiate with opposite polarity. Keep the
        // old template's sign convention; higher sheets alternate by order.
        const bool invert = i < original ? p.vertical > 1.5 && p.vertical < 3
                                         : (p.order + static_cast<unsigned>(p.vertical)) % 2 != 0;
        for (int direction : {-1, 1}) {
            Resonator& r = modes_[count_++];
            const double hz = center * (1 + direction * spacing * .5);
            const double seconds = t60 * (1 + direction * dampingOffset);
            r.info = {hz, seconds, gain, p.order, entry.family};
            const double radius = std::exp(-log1000 / (rate * seconds));
            const double cosine = std::cos(2 * pi * hz / rate);
            r.a = 2 * radius * cosine;
            r.b = radius * radius;
            r.back = cosine / radius;
            r.y1 = r.y2 = 0;
            r.axis = axis + (direction > 0 ? pi / 2 : 0);
            r.vertical = p.vertical;
            r.pickup = gain * std::cos(r.axis) * (invert ? -1 : 1);
            r.zone = entry.zone;
            r.width = entry.width;
            r.life = static_cast<std::size_t>(1.8 * seconds * rate);
            r.skipped = 0;
            r.mix = r.target = 1;
        }
    }
    limit_ = count_;
    return true;
}

void Bell::listen(std::size_t limit, Family family) noexcept {
    limit_ = std::min(limit - limit%2, count_);
    for (std::size_t i = 0; i < count_; ++i) {
        auto& r = modes_[i];
        r.target = i < limit_ && (family == Family::All || r.info.family == family) ? 1 : 0;
        if (i >= struck_ || !live_ || elapsed_ >= r.life) r.mix = r.target;
    }
}

std::size_t Bell::activeModes() const noexcept {
    std::size_t n = 0;
    for (std::size_t i = 0; i < live_; ++i) {
        const auto& r = modes_[liveIndices_[i]];
        if (r.mix || r.target) ++n;
    }
    return n;
}

// While a family is muted the homogeneous solution needn't run sample by
// sample. Raise the two-pole transition to the skipped power analytically
// on unmute or re-strike. This preserves both phase and energy decay.
void Bell::Resonator::catchUp() noexcept {
    const double radius = std::sqrt(b);
    const double c = a / (2 * radius);
    const double theta = std::acos(c);
    const double envelope = std::pow(radius, static_cast<double>(skipped));
    const double C = envelope * std::cos(skipped * theta);
    const double S = envelope * std::sin(skipped * theta) / std::sin(theta);
    const double y = y1;
    y1 = (C + c*S) * y - radius*S * y2;
    y2 = S/radius * y + (C - c*S) * y2;
    skipped = 0;
}

bool Bell::strike(const Strike& s) noexcept {
    if (!limit_ || touching_ == maxContacts || s.mallet < Mallet::Iron || s.mallet > Mallet::Felt ||
        !in(s.velocity, .1, 5) || !in(s.height, .2, 1) || !in(s.angle, -180, 180)) return false;
    auto& c = contacts_[touching_++];
    const auto& hammer = hammers[static_cast<unsigned>(s.mallet)];
    const double effective = 1 / (1 / modulus_ + 1 / hammer.modulus);
    const double radius = .045 * geometry_.diameter;
    const double reducedMass = .009 * geometry_.mass;
    const double stiffness = (4.0 / 3) * effective * std::sqrt(radius) / reducedMass;
    c.bulk = {s.velocity, 0, stiffness, hammer.loss / s.velocity};
    c.face = c.bulk;
    c.coupling = modes_[limit_-1].info.family == Family::Original ? 0 : hammer.faceCoupling;
    // Project on the first render, not on the scheduling thread: otherwise
    // simultaneous strikes serialize every bell's trigonometry on one core.
    c.height = s.height;
    c.angle = s.angle;
    c.pending = limit_;
    for (std::size_t j = 0; j + 1 < touching_; ++j)
        contacts_[j].pending = std::min(contacts_[j].pending, limit_);
    // A new mode must not inherit stale state or an older contact.
    for (std::size_t i = struck_; i < limit_; ++i) {
        modes_[i].y1 = modes_[i].y2 = 0;
        modes_[i].skipped = 0;
        for (std::size_t j = 0; j + 1 < touching_; ++j) contacts_[j].weights[i] = 0;
    }
    for (std::size_t i = 0; i < limit_; ++i) {
        auto& r = modes_[i];
        if (r.skipped) r.catchUp();
        liveIndices_[i] = static_cast<std::uint16_t>(i);
    }
    live_ = struck_ = limit_;
    elapsed_ = 0;
    return true;
}

void Bell::project(Contact& c) const noexcept {
    for (std::size_t i = 0; i < c.pending; ++i) {
        const auto& r = modes_[i];
        const double azimuth = r.info.order * c.angle * (pi / 180);
        double shape = std::cos(r.vertical * pi * (.91 - c.height));
        if (r.width) {
            const double distance = (c.height - r.zone) / r.width;
            shape = std::exp(-.5 * distance * distance);
        }
        c.weights[i] = .037 * r.pickup * std::cos(azimuth - r.axis) * shape * (.45 + .60 * c.height);
    }
    c.pending = 0;
}

// Hunt-Crossley damped Hertz contact against a heavy target. Integrate at
// 8x only during the short collision. Return the impulse per unit striker mass.
double Bell::Collision::step(double dt) noexcept {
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
    // Integrate the few contacts once per block. Traverse each resonator's
    // state once, not the entire bank for every individual driven sample.
    constexpr std::size_t block = 128;
    while (frames && touching_) {
        double forces[2][maxContacts][block]{};
        double total[block]{};
        std::size_t n = 0;
        for (std::size_t j = 0; j < touching_; ++j) {
            auto& c = contacts_[j];
            if (c.pending) project(c);
            std::size_t k = 0;
            do {
                const double bulk = c.bulk.step(dt);
                // Short-wavelength modes also see the brief local indentation
                // at the striker face. Compress the same impact 5:1 without
                // coarsening the integrator or adding a second full impulse.
                double face = 0;
                if (c.coupling) {
                    for (int sub=0; sub<5 && (c.face.speed > 0 || c.face.depth > 0); ++sub)
                        face += c.face.step(dt);
                }
                forces[0][j][k] = bulk;
                forces[1][j][k++] = bulk + c.coupling * (face - bulk);
            } while (k < std::min(frames, block) && c.bulk.depth > 0);
            n = std::max(n, k);
        }
        for (std::size_t i = 0; i < struck_; ++i) {
            auto& r = modes_[i];
            const auto& pulse = forces[r.info.family == Family::Original ? 0 : 1];
            double y = r.y1, z = r.y2;
            for (std::size_t k = 0; k < n; ++k) {
                double drive = contacts_[0].weights[i] * pulse[0][k];
                for (std::size_t j = 1; j < touching_; ++j) drive += contacts_[j].weights[i] * pulse[j][k];
                // A velocity impulse adds at times 0 and -1 for a damped cosine.
                const double next = r.a * y - r.b * z + drive;
                z = y + r.back * drive;
                y = next;
                total[k] += next * r.mix;
            }
            r.y1 = y;
            r.y2 = z;
        }
        for (std::size_t j = touching_; j-- > 0;) {
            if (contacts_[j].bulk.depth <= 0) {
                --touching_;
                if (j != touching_) contacts_[j] = contacts_[touching_];
            }
        }
        for (std::size_t k=0; k<n; ++k) out[k] = static_cast<float>(total[k]);
        out += n;
        frames -= n;
    }
    if (frames) render(out, frames);
}

bool Bell::enableSIMD(bool enable) noexcept {
#ifdef FOUNDRY_AVX2
    vectorized_ = enable && __builtin_cpu_supports("avx2");
#else
    (void)enable;
#endif
    return vectorized_;
}

void Bell::render(float* out, std::size_t frames) noexcept {
    if (touching_) return excite(out, frames);
    std::fill_n(out, frames, 0.f);
    if (!live_) return;
    std::size_t stillLive = 0;
#ifdef FOUNDRY_AVX2
    std::uint16_t fast[maxModes];
    std::size_t packed = 0;
#endif
    const double ramp = 1. / (.005 * rate_);
    for (std::size_t i = 0; i < live_; ++i) {
        const auto index = liveIndices_[i];
        auto& r = modes_[index];
        const auto n = std::min(frames, r.life - elapsed_);
#ifdef FOUNDRY_AVX2
        // Only batch modes that run at unity gain for this entire block.
        if (vectorized_ && frames >= 16 && n == frames && r.mix == 1 && r.target == 1 && !r.skipped) {
            fast[packed++] = index;
            if (elapsed_ + n < r.life) liveIndices_[stillLive++] = index;
            continue;
        }
#endif
        if (r.skipped && r.target) r.catchUp();
        double y = r.y1, z = r.y2;
        std::size_t j = 0;
        for (; j < n && r.mix != r.target; ++j) {
            r.mix = std::clamp(r.mix + (r.target ? ramp : -ramp), 0., 1.);
            const double next = r.a * y - r.b * z;
            z = y;
            y = next;
            out[j] += static_cast<float>(y * r.mix);
        }
        if (!r.mix) {
            r.skipped += n - j;
        } else {
            // The steady-state inner loop has no gain or family branches.
            for (; j < n; ++j) {
                const double next = r.a * y - r.b * z;
                z = y;
                y = next;
                out[j] += static_cast<float>(y);
            }
        }
        if (elapsed_ + n < r.life) {
            r.y1 = y;
            r.y2 = z;
            liveIndices_[stillLive++] = index;
        } else {
            r.y1 = r.y2 = 0;
            r.skipped = 0;
            r.mix = r.target;
        }
    }
#ifdef FOUNDRY_AVX2
    if (packed) advanceAVX2(fast, packed, out, frames);
#endif
    live_ = stillLive;
    elapsed_ += frames;
}

void Bell::silence() noexcept {
    touching_ = live_ = elapsed_ = struck_ = 0;
    for (std::size_t i = 0; i < count_; ++i) {
        auto& r = modes_[i];
        r.y1 = r.y2 = 0;
        r.skipped = 0;
        r.mix = r.target;
    }
}

} // namespace bellfoundry
