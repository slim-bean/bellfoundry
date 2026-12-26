#pragma once

#include "patch.hpp"

#include <memory>
#include <vector>

namespace bellfoundry {

struct Ensemble {
    Space space = Space::Dry;    // one shared output stage, not one per bell
    unsigned threads = 1;        // includes the calling thread
    double sympathy = 0;         // 0..1, airborne coupling to the other shells
    bool simd = true;            // allow the native vector kernel if supported
    int sampleRate = 48000;
    double gain = 1;            // linear pre-room trim, 0..1
};

// Native producer-side renderer. Configure once; calls from the owner are
// serial. Multi-threaded render joins its workers at each block boundary.
class Carillon {
public:
    static constexpr std::size_t maxBells = 128;
    static constexpr unsigned maxThreads = 64;
    static constexpr std::size_t block = 512;

    // Uses each patch's design and family. Pass its strike (or your own)
    // on each hit. Invalid castings/settings throw std::invalid_argument.
    explicit Carillon(const std::vector<Patch>& bells, Ensemble setup = {});
    ~Carillon();
    Carillon(const Carillon&) = delete;
    Carillon& operator=(const Carillon&) = delete;
    bool strike(std::size_t index, const Strike& hit) noexcept;
    void render(float* interleaved, std::size_t frames);
    void silence() noexcept;
    bool active() const noexcept;
    const Bell& bell(std::size_t index) const;
    std::size_t activeModes() const noexcept; // direct oscillators, excluding room and sympathetic returns
    unsigned threads() const noexcept;
    bool vectorized() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace bellfoundry
