# Model notes

## A casting

`Design` specifies a profile, target pitch, alloy, decay, split, seed, mode cap and high-frequency loss. The starting point is a table of dimensionless frequency ratios, angular orders, vertical shape coefficients, radiation weights and reference T60s in `src/profiles.hpp`. Minster and Carillon use related Western profiles with different scaling, stretch, voicing and damping. Temple uses a distinct table. For a Western casting the hum sits about an octave **below** the specified pitch; for Temple the pitch is the lowest doublet.

For geometrically similar shells the estimated mouth diameter scales with `sqrt(E / (ρ (1 − ν²))) / pitch`. Mass scales with `ρ D³`. Each profile supplies the proportionality constants. Switching alloy **keeps the target pitch** and recasts the size. Material constants, radiative weights, dispersion and losses are approximations; the illustrated cross section is not a solver input.

Rotational symmetry gives two orientations of each non-axisymmetric mode. The seeded casting perturbs the pair center, frequency separation, damping and axis. A pair at 65.28 and 65.62 Hz beats at 0.34 Hz, about one cycle in three seconds. Zero split restores coincident frequencies and damping. Whole pairs above 45.5% of the sample rate are omitted to keep poles below Nyquist.

### The expanded bank

The original 32 Western or 24 Temple doublets come first. [`src/extension.hpp`](../src/extension.hpp) then samples a lattice of angular and vertical orders. For angular order `n` and axial index `m`, a dimensionless squared wave number and frequency ratio are

```
k² = n² + (a m)²
ratio = ratio_ref × k²/k_ref² × sqrt((1 + s k_ref²)/(1 + s k²))
```

Here `a` approximates πR/H and `s` controls the transition from quadratic flexural dispersion to an approximately linear high-order branch. Both are voicing parameters, not measured material constants. The last rim pair in the original template anchors `k_ref` and `ratio_ref`. Alloy stretch, casting perturbations and splitting are applied afterward.

Each full group of 32 new doublets contains one higher **rim** order, four **axial** orders with few nodal diameters, four **local** resonances and 23 **shell** combinations. Local bands have different effective stiffnesses and Gaussian strike-height windows. The other families use oscillatory vertical participation. Adding a group preserves the earlier modes. Pairs above the safety cutoff still consume their random draws so a different playback rate doesn't change subsequent casting imperfections.

The extension rolls off radiation and T60 with increasing order. **HF damping** multiplies loss (divides T60), with a smooth transition from no effect at 700 Hz to the full multiplier at 4 kHz. It does not change frequency. At 1×, soloing Original leaves the hand-voiced model unchanged. This is a synthesized basis, not a finite-element eigensolution; the extra partials need not lie above all the original ones.

## A strike

The striker starts with a specified inward speed. During contact an eight-times oversampled semi-implicit integrator follows a dissipative Hertz (Hunt–Crossley) law:

```
K = (4/3) E* sqrt(R)
F = K δ^(3/2) max(0, 1 + λ δ̇)
δ̈ = −F / m_eff
```

`δ` is indentation; contact ends on separation. The effective radius and reduced mass scale with the casting. Face compliance and loss distinguish iron, steel, wood and felt. Integrated impulse, not just a scalar velocity control, drives the modes. Faster impacts change the spectrum as well as level. This is a local heavy-target approximation: the moving shell does not push back into a simulated swinging clapper, and there is no automatic bounce train.

A broad contact can suppress almost all of the highest modes. To model brief local compression at the face, the generated families receive a blend of the bulk pulse and a 5:1 time-compressed copy. The latter sums five integration intervals per sample, preserving the impulse rather than adding another full impact. Steel couples more of this component than wood or felt. The original modes receive only the original bulk collision. These face weights are heuristic.

Each contact projects onto the angular pair and an approximate vertical mode shape. A fixed listener at azimuth zero weights the radiation. A hit close to a nodal line can nearly suppress one component. Four contacts can be **in collision** concurrently; there is no four-strike limit on the ringing tail. Subsequent blows add to the current state rather than triggering a recording or a new voice.

## Free motion and radiation

For each mode with frequency `f`, sample rate `Fs`, and time to lose 60 dB `T60`, set `r = exp(−ln(1000) / (Fs T60))` and `θ = 2π f / Fs`. Between collisions the recurrence is

```
y[n] = 2 r cos(θ) y[n−1] − r² y[n−2].
```

A velocity impulse of size `u` contributes `u` to the current sample and `u cos(θ) / r` to the previous state, producing a damped cosine response. The free-running path needs no per-sample trig. A mode sleeps after 1.8 times its T60 (−108 dB) since the last collision. Accumulation at the output is floating point; a soft knee at 0.78 protects the stereo output during hard rapid strikes. There is no per-strike normalization.

The active index list compacts as modes expire. Changing the monitored cap or solo fades the affected modes over 5 ms of free motion. Fully muted modes skip the per-sample recurrence. On unmute or a new hit, `Resonator::catchUp` applies the closed-form damped rotation for the skipped frames, so the hidden metal rejoins at the right amplitude and phase. The next strike excites modes up to the current cap, including hidden families. Previously unexcited modes don't ring retroactively.

The browser reports active modes and approximate render load at roughly 100 ms intervals. Load is accumulated elapsed time inside the worklet's `process` divided by the duration of its output blocks. It excludes UI and command handling, is limited by browser timer precision and can include scheduling delays. It isn't a measurement of system CPU or an underrun counter.

Dry sends the same signal to both channels. Tower and Cathedral use eight unequal delay paths. Their feedback mixing matrix `2/N · 11ᵀ − I` is orthogonal; distance-related feedback and a one-pole filter remove energy on each pass. The left and right taps use different sign patterns. This is synthetic room diffusion, not convolution with a sampled room or an architectural ray tracer.

## Embedding

Link the `foundry` CMake target. Configure away from a time-critical callback. The render path does not allocate, lock, open files or use system audio. Give each instance one owning thread and deliver commands to it at frame boundaries. The `Instrument` owns half a MiB of delay memory plus fixed storage for up to 2,048 oscillators and four contacts. Avoid allocating it on a small audio stack.

```cpp
#include <bellfoundry/patch.hpp>
#include <memory>

using namespace bellfoundry;
auto synth = std::make_unique<Instrument>();
Patch patch = presets[0];
patch.design.modes = Bell::maxModes;
if (synth->cast(patch.design, patch.space, 48000)) {
    synth->listen(512, patch.family);  // a live cap inside the prepared bank
    synth->strike(patch.strike);
    float stereo[2 * 128];
    synth->render(stereo, 128); // overwrites 128 interleaved L/R frames
    // Deliver the buffer to the host. Keep rendering and striking the same instance.
}
```

`cast` replaces the shell and clears the room on success. `listen(limit, family)` changes the monitored prefix and solo without recasting. The limit is rounded down to a whole pair and cannot exceed `bell().modeCount()`. `bell().activeModes()` counts unmuted resonators not yet retired, rather than estimating perceptual audibility. `strike` returns false for invalid values or a full contact bank. `active` includes the room tail. `silence` is immediate; fade before calling it if a click would matter. Use `Bell` directly for **unguarded mono** and access to individual mode metadata. The native CLI and the browser both use `Instrument`. Lab playback uses the browser's actual sample rate; exports are always at 48 kHz.

The next step toward geometry-driven design is to replace the hand-voiced frequencies and approximate strike shapes with a solved or measured modal basis. This can be done offline without putting a mesh solver in the render loop.
