#pragma once

#include "bell.hpp"

namespace bellfoundry {

enum class Space { Dry, Tower, Cathedral };

// Stereo output stage shared by the native renderer and the AudioWorklet.
// Owns about 0.5 MiB of delay memory; allocate outside the render loop.
class Room {
public:
    bool configure(Space space, int sampleRate) noexcept;
    void process(const float* mono, float* interleaved, std::size_t frames) noexcept;
    void clear() noexcept;
    bool active() const noexcept { return tail_ != 0; }

private:
    struct Delay {
        std::array<float, 16384> line{};
        int length = 0, head = 0;
        float pole = 0, feedback = 0;
    };
    void reflect(float in, float& left, float& right) noexcept;
    std::array<Delay, 8> delays_{};
    float wet_ = 0, damping_ = 0;
    std::size_t tail_ = 0, tailLength_ = 0;
};

class Instrument {
public:
    bool cast(const Design& design, Space space = Space::Dry, int sampleRate = 48000) noexcept;
    bool strike(const Strike& strike) noexcept { return bell_.strike(strike); }
    void render(float* interleaved, std::size_t frames) noexcept;
    void silence() noexcept;
    void listen(std::size_t limit, Family family) noexcept { bell_.listen(limit, family); }
    bool active() const noexcept { return bell_.active() || room_.active(); }
    const Bell& bell() const noexcept { return bell_; }

private:
    Bell bell_;
    Room room_;
};

} // namespace bellfoundry
