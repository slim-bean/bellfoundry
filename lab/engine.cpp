#include "bellfoundry/patch.hpp"
#include <iterator>

// Deliberately small ABI: no host imports, dynamic memory, or WASI calls.
// An independent instance is used for analysis, offline bounces and playback.
namespace {
using namespace bellfoundry;
Instrument synth;
float samples[2 * 128];
double settings[13];
}

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

EXPORT(preset) const double* preset(unsigned index) {
    if (index >= std::size(presets)) return nullptr;
    const auto& p = presets[index];
    const auto& d = p.design;
    const auto& s = p.strike;
    settings[0] = static_cast<int>(d.alloy);
    settings[1] = d.pitch;
    settings[2] = d.decay;
    settings[3] = d.split;
    settings[4] = d.seed;
    settings[5] = static_cast<int>(s.mallet);
    settings[6] = s.velocity;
    settings[7] = s.height;
    settings[8] = s.angle;
    settings[9] = static_cast<int>(p.space);
    settings[10] = d.modes;
    settings[11] = d.damping;
    settings[12] = static_cast<int>(p.family);
    return settings;
}
EXPORT(cast) bool cast(int rate, int profile, int alloy, double pitch, double decay,
                       double split, unsigned seed, unsigned modes, double damping, int space) {
    return synth.cast({Profile(profile), Alloy(alloy), pitch, decay, split, seed, modes, damping}, Space(space), rate);
}
EXPORT(listen) void listen(unsigned limit, int family) { synth.listen(limit, Family(family)); }
EXPORT(ringing) unsigned ringing() { return synth.bell().activeModes(); }
EXPORT(strike) bool strike(int mallet, double velocity, double height, double angle) {
    return synth.strike({Mallet(mallet), velocity, height, angle});
}
EXPORT(stop) void stop() { synth.silence(); }
EXPORT(active) bool active() { return synth.active(); }
EXPORT(buffer) float* buffer() { return samples; }
EXPORT(render) void render() { synth.render(samples, 128); }
EXPORT(diameter) double diameter() { return synth.bell().geometry().diameter; }
EXPORT(mass) double mass() { return synth.bell().geometry().mass; }
EXPORT(count) unsigned count() { return synth.bell().modeCount(); }
EXPORT(mode) double mode(unsigned index, unsigned property) {
    if (index >= synth.bell().modeCount()) return 0;
    const auto& m = synth.bell().mode(index);
    if (property == 0) return m.hz;
    if (property == 1) return m.t60;
    if (property == 2) return m.radiation;
    if (property == 3) return m.order;
    return static_cast<int>(m.family);
}
