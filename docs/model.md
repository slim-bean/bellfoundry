# Model notes

## A casting

`Design` specifies a family, target pitch, alloy, decay multiplier, mode-split multiplier and seed. The starting point is a table of dimensionless frequency ratios, angular orders, vertical shape coefficients, radiation weights and reference T60s in `src/profiles.hpp`. Minster and Carillon use related Western profiles with different scaling, stretch, voicing and damping. Temple uses a distinct table. For a Western casting the hum sits about an octave **below** the specified pitch; for Temple the pitch is the lowest doublet.

For geometrically similar shells the estimated mouth diameter scales with `sqrt(E / (ρ (1 − ν²))) / pitch`. Mass scales with `ρ D³`. Each profile supplies the proportionality constants. Switching alloy **keeps the target pitch** and recasts the size. Material constants, radiative weights, dispersion and losses are approximations; the illustrated cross section is not a solver input.

Rotational symmetry gives two orientations of each non-axisymmetric mode. The seeded casting perturbs the pair center, frequency separation, damping and axis. A pair at 65.28 and 65.62 Hz beats at 0.34 Hz, about one cycle in three seconds. Zero split restores coincident frequencies and damping. Whole pairs above 45.5% of the sample rate are omitted to keep poles below Nyquist.

## A strike

The striker starts with a specified inward speed. During contact an eight-times oversampled semi-implicit integrator follows a dissipative Hertz (Hunt–Crossley) law:

```
K = (4/3) E* sqrt(R)
F = K δ^(3/2) max(0, 1 + λ δ̇)
δ̈ = −F / m_eff
```

`δ` is indentation; contact ends on separation. The effective radius and reduced mass scale with the casting. Face compliance and loss distinguish iron, steel, wood and felt. Integrated impulse, not just a scalar velocity control, drives the modes. Faster impacts change the spectrum as well as level. This is a local heavy-target approximation: the moving shell does not push back into a simulated swinging clapper, and there is no automatic bounce train.

Each contact projects onto the angular pair and an approximate vertical mode shape. A fixed listener at azimuth zero weights the radiation. A hit close to a nodal line can nearly suppress one component. Four contacts can be **in collision** concurrently; there is no four-strike limit on the ringing tail. Subsequent blows add to the current state rather than triggering a recording or a new voice.

## Free motion and radiation

For each mode with frequency `f`, sample rate `Fs`, and time to lose 60 dB `T60`, set `r = exp(−ln(1000) / (Fs T60))` and `θ = 2π f / Fs`. Between collisions the recurrence is

```
y[n] = 2 r cos(θ) y[n−1] − r² y[n−2].
```

A velocity impulse of size `u` contributes `u` to the current sample and `u cos(θ) / r` to the previous state, producing a damped cosine response. The free-running path needs no per-sample trig. A mode sleeps after 1.8 times its T60 (−108 dB) since the last collision. Accumulation at the output is floating point; a soft knee at 0.78 protects the stereo output during hard rapid strikes. There is no per-strike normalization.

Dry sends the same signal to both channels. Tower and Cathedral use eight unequal delay paths. Their feedback mixing matrix `2/N · 11ᵀ − I` is orthogonal; distance-related feedback and a one-pole filter remove energy on each pass. The left and right taps use different sign patterns. This is synthetic room diffusion, not convolution with a sampled room or an architectural ray tracer.

## Embedding

Link the `foundry` CMake target. Configure away from a time-critical callback. The render path does not allocate, lock, open files or use system audio. Give each instance one owning thread and deliver commands to it at frame boundaries. The `Instrument` owns about half a MiB of delay memory, so avoid allocating it on a small audio stack.

```cpp
#include <bellfoundry/patch.hpp>
#include <memory>

using namespace bellfoundry;
auto synth = std::make_unique<Instrument>();
Patch patch = presets[0];
if (synth->cast(patch.design, patch.space, 48000) && synth->strike(patch.strike)) {
    float stereo[2 * 128];
    synth->render(stereo, 128); // overwrites 128 interleaved L/R frames
    // Deliver the buffer to the host. Keep rendering and striking the same instance.
}
```

`cast` replaces the shell and clears the room on success. `strike` returns false for invalid values or a full contact bank. `active` includes the room tail. `silence` is immediate; fade before calling it if a click would matter. Use `Bell` directly for **unguarded mono** and access to individual mode metadata. The native CLI and the browser both use `Instrument`. Lab playback uses the browser's actual sample rate; exports are always at 48 kHz.

The next step toward geometry-driven design is to replace the hand-voiced frequencies and approximate strike shapes with a solved or measured modal basis. This can be done offline without putting a mesh solver in the render loop.
