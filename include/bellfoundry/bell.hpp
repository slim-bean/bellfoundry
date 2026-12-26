#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace bellfoundry {

enum class Profile { Minster, Carillon, Temple };
enum class Alloy { Bronze, Brass, Steel };
enum class Mallet { Iron, Steel, Wood, Felt };

struct Design {
    Profile profile = Profile::Minster;
    Alloy alloy = Alloy::Bronze;
    double pitch = 130.812783; // strike pitch in Hz, not necessarily the lowest partial
    double decay = 1.0;       // multiplier on all T60s
    double split = 1.0;       // casting asymmetry; zero = degenerate pairs
    std::uint32_t seed = 1849;
    unsigned modes = 64;      // upper limit, in complete low-to-high pairs
};

struct Strike {
    Mallet mallet = Mallet::Iron;
    double velocity = 2.2;  // m/s normal to the wall
    double height = 0.91;   // fraction from shoulder toward mouth
    double angle = 0;       // degrees around the circumference
};

struct Geometry {
    double diameter; // m
    double mass;     // kg
};

struct Mode {
    double hz, t60; // Hz, seconds to decay by 60 dB
    double radiation;
    unsigned order; // number of nodal diameters
};

// One piece of metal. Strike adds an excitation; only cast() and silence()
// discard existing vibrations. Single audio-thread ownership, no heap use.
class Bell {
public:
    static constexpr std::size_t maxModes = 64;
    static constexpr std::size_t maxContacts = 4;

    // Invalid requests return false without changing the current instrument.
    bool cast(const Design& design, int sampleRate = 48000) noexcept;
    bool strike(const Strike& strike) noexcept;
    void render(float* mono, std::size_t frames) noexcept;
    void silence() noexcept;
    bool active() const noexcept { return remaining_ != 0; }
    Geometry geometry() const noexcept { return geometry_; }
    std::size_t modeCount() const noexcept { return count_; }
    const Mode& mode(std::size_t i) const noexcept { return modes_[i].info; }

private:
    struct Resonator {
        Mode info;
        double a, b, back, y1, y2; // recurrence and state
        double axis, vertical, pickup;
        std::size_t life;
    };
    struct Contact {
        std::array<double, maxModes> weights;
        double speed, depth, stiffness, loss;
        double step(double dt) noexcept;
    };
    void excite(float* out, std::size_t frames) noexcept;
    std::array<Resonator, maxModes> modes_{};
    std::array<Contact, maxContacts> contacts_{};
    std::size_t count_ = 0, touching_ = 0, remaining_ = 0, lifetime_ = 0;
    int rate_ = 0;
    Geometry geometry_{};
    double modulus_ = 0;
};

} // namespace bellfoundry
