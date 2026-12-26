#include "bellfoundry/instrument.hpp"

#include <algorithm>
#include <cmath>

namespace bellfoundry {
namespace {
// Leave normal playing linear; bend the peaks of exceptionally hard or
// closely spaced blows smoothly toward full scale instead of wrapping PCM.
float guard(float x) noexcept {
    const float excess = std::abs(x) - .78f;
    if (excess <= 0) return x;
    return std::copysign(.78f + .22f * excess / (.22f + excess), x);
}
} // namespace

bool Instrument::cast(const Design& d, Space space, int rate) noexcept {
    return space >= Space::Dry && space <= Space::Cathedral && bell_.cast(d, rate) && room_.configure(space, rate);
}

bool Room::configure(Space space, int rate) noexcept {
    if (space < Space::Dry || space > Space::Cathedral || rate < 32000 || rate > 192000) return false;
    const bool large = space == Space::Cathedral;
    wet_ = large ? .43f : space == Space::Tower ? .29f : 0.f;
    const double t60 = large ? 6.3 : 2.15;
    damping_ = static_cast<float>(std::exp(-6.28318530718 * (large ? 6400 : 4700) / rate));
    tailLength_ = static_cast<std::size_t>(rate * t60 * 2);
    constexpr int lengths[] = {1489, 1789, 1999, 2339, 2593, 2857, 3163, 3511};
    for (std::size_t i = 0; i < delays_.size(); ++i) {
        auto& dly = delays_[i];
        dly.length = static_cast<int>(lengths[i] * (large ? 1 : .58) * rate / 48000) | 1;
        dly.feedback = static_cast<float>(std::pow(.001, dly.length / (rate * t60)));
    }
    clear();
    return true;
}

void Instrument::silence() noexcept {
    bell_.silence();
    room_.clear();
}

void Room::clear() noexcept {
    tail_ = 0;
    for (auto& d : delays_) {
        d.head = 0;
        d.pole = 0;
        std::fill_n(d.line.begin(), d.length, 0.f);
    }
}

void Room::reflect(float in, float& l, float& r) noexcept {
    // Eight unequal paths with a lossless Householder reflection. Each path
    // has its own distance attenuation and a low-pass on successive returns.
    float sum = 0;
    for (auto& d : delays_) {
        const float tap = d.line[d.head];
        d.pole = tap + damping_ * (d.pole - tap);
        sum += d.pole;
    }
    float a = 0, b = 0;
    for (std::size_t i = 0; i < delays_.size(); ++i) {
        auto& d = delays_[i];
        a += (i & 1) ? d.pole : -d.pole;
        b += (i & 2) ? d.pole : -d.pole;
        const float input = (i & 4) ? in : -in;
        d.line[d.head] = input * .32f + d.feedback * (.25f * sum - d.pole);
        if (++d.head == d.length) d.head = 0;
    }
    l += wet_ * a * .37f;
    r += wet_ * b * .37f;
}

void Instrument::render(float* out, std::size_t frames) noexcept {
    constexpr std::size_t block = 128;
    float dry[block];
    while (frames) {
        const auto n = std::min(frames, block);
        bell_.render(dry, n);
        room_.process(dry, out, n);
        out += 2*n;
        frames -= n;
    }
}

void Room::process(const float* dry, float* out, std::size_t frames) noexcept {
    for (std::size_t i = 0; i < frames; ++i) {
        float l = dry[i], r = l;
        if (wet_) {
            if (dry[i] != 0) tail_ = tailLength_;
            if (tail_) {
                reflect(dry[i], l, r);
                // The room may fall silent while a solo hides the hum.
                if (--tail_ == 0) clear();
            }
        }
        *out++ = guard(l);
        *out++ = guard(r);
    }
}

} // namespace bellfoundry
