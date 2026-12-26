# Bellfoundry

A playable, sample-free bell synthesizer. A C++17 engine turns a short mechanical collision into the motion of a resonant shell. The same engine runs in a browser AudioWorklet, renders WAV files, and plays through ALSA on Linux. No sample downloads, audio service or network connection are needed to play.

## Play the lab

Open **`build/Bellfoundry.html`** in a current desktop browser. The file is self-contained: it can be copied by itself. If you have a source checkout, [build the lab](#build-the-lab) first.

- Turn the listening volume down to start. Click **Strike** or press **Space**. Strike again before the tail fades: the first strike is still moving the same metal. **Stop** or **Esc** damps it.
- Click the bell itself to change the contact point and strike. Angle 0° faces the listener. The height and angle sliders can reach around to the back.
- Edit **Ø** under the bell to set the mouth diameter in meters. Press Enter to scale the entire shell. Doubling the diameter lowers the pitch one octave and multiplies the estimated mass by eight. Diameter and pitch are linked, not independent: recipes store the resulting pitch. Changing alloy holds pitch fixed and recalculates size.
- Try **Minster** dry with iron, then wood, without changing velocity. Compare a zero mode split to a split of 2×. Listen to the slow pulse in the decay of **Temple**.
- **Resonance modes** sets a cap, adding pairs from low to high without retuning the earlier ones. Try Minster at 2 (hum only), 10 (five principal pairs), then 64. **Mode split** controls beating within each pair, not the count. The readout shows used / available at the 48 kHz export rate. Temple has 48 modes; very high pitches or lower playback sample rates can reduce the available count to avoid aliasing.
- The stationary chart marks the center and nominal strength of each resonance pair. The moving trace is the actual audio spectrum before the volume control. Hover to inspect beat rate and decay.
- Selecting a factory bell replaces all settings. Changing the casting or space damps the current sound. Changes to mallet, speed and position apply to the next hit without stopping the tail.
- Save a `.bell` recipe with the disk icon; reopen it with the folder. **Export WAV** renders one fresh 20-second strike at 48 kHz, independent of listening volume and mute. Use the CLI for longer decays and repeated impacts.

The lab uses WebAssembly and AudioWorklet. If a browser disallows worklets from a local file, run `python3 -m http.server 8090 --bind 127.0.0.1 --directory build` and open `http://127.0.0.1:8090/Bellfoundry.html`. For use on another device, copy the HTML or serve it over HTTPS; ordinary LAN HTTP isn't a secure audio context.

## Build the native engine

CMake 3.13+ and a C++17 compiler are sufficient. ALSA development headers (`libasound2-dev` on Debian) are optional and auto-detected. Python 3 enables the CLI/adapter tests. No build step plays sound.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
(cd build && ctest --output-on-failure)

build/bellfoundry inspect
build/bellfoundry render build/minster.wav
build/bellfoundry render build/vesper.wav --patch examples/vesper.bell --seconds 32
build/bellfoundry render build/temple.wav --profile temple --seconds 40
```

Only `play` opens a sound device. `build/bellfoundry play --device null --seconds 1` is a silent ALSA check. For deliberate playback, select your own device or omit `--device` for the default. Set `-DBELLFOUNDRY_ALSA=OFF` to build offline only.

### Build the lab

Python 3 and Zig 0.14.1 are build tools only. Zig supplies a C++ compiler and WASI sysroot; there is no second implementation of the synth. Use `zig` on `PATH`, set `ZIG=/absolute/path/to/zig`, or install a project-local copy:

```sh
# Optional if Zig is already available. This puts the toolchain in ignored build/.
python3 -m pip install --target build/tools ziglang==0.14.1
cmake --build build --target lab
# Optional verification with Node.js, after building both targets:
node tests/lab.mjs build
```

`python3 lab/build.py build` also works without CMake. Edit files in `lab/`, not the generated HTML. The WASM module has no host imports. All graphics, including the cast-metal relief, are drawn locally.

The Node test checks the audio processor, not browser module loading. For a release smoke test, open the generated HTML directly via `file://` in Chromium with normal web security, press Space and check for a moving spectrum and no console errors. A localhost-only test or a harness using `--disable-web-security` can hide local-file origin failures.

## Recipes and strikes

| Profile | Starting pitch | Striker | Space | Resonators at default pitch |
|---|---:|---|---|---:|
| `minster` | C3 · 130.81 Hz | Iron | Dry | 64 |
| `carillon` | E4 · 329.63 Hz | Steel | Tower | 64 |
| `temple` | A2 · 110 Hz | Wood | Dry | 48 |

Use `--modes 10` or `modes=10` in a recipe to set the same cap (even numbers from 2 through 64). Omit it for the full bank. Run `build/bellfoundry --help` for ranges. Recipes are UTF-8 `key=value` lines with optional `#` comment lines. See [vesper.bell](examples/vesper.bell). `profile` selects defaults, then recipe settings apply, then command-line overrides. `pitch` is in Hz, `velocity` in m/s, `height` is a fraction down the shell (0.91 at the sound bow), and `angle` is in degrees. Seed and settings together identify a casting.

```sh
# Try a different striker without modifying the recipe.
build/bellfoundry render build/felt.wav --patch examples/vesper.bell --mallet felt --space dry

# Two blows on ONE ringing bell, at different positions and speeds.
# --hit seconds[:velocity[:height[:angle]]] replaces the implicit hit at zero.
build/bellfoundry render build/restrike.wav --hit 0:1.2 --hit 1.85:2.6:0.92:18
```

The CLI streams 48 kHz, stereo, signed 16-bit PCM. `--seconds` includes any initial silence. The last 50 ms fade out; set a longer duration to capture a very deep bell. `render` overwrites its destination. `inspect` lists the estimated size, frequencies, doublet beat rates and T60s. The engine is deterministic; the last bits can differ between compilers.

## First customer: Evergreen

`examples/tree_export.py` adapts an ordinary Bellfoundry WAV to the RGBLED tree's unusual DAC routing **offline**. It only creates a new file; it doesn't contact the Pi or change the working show.

```sh
python3 examples/tree_export.py build/minster.wav build/tree-preview.wav --wake
```

Right: mono fold-down at −12 dB. Left: low-passed fold-down at −36 dB. `--wake` **prepends one second** with a −46 dBFS, 200 Hz subwoofer wake tone from 250–1000 ms. Omit it to preserve strike times. This is a preview, not a drop-in replacement for scheduled recordings with their own light cues. Audition the original stereo WAV on normal speakers.

## Inside the foundry

- [`include/bellfoundry/`](include/bellfoundry/) — public C++ types and factory presets
- [`src/`](src/) — collision, modal bank and stereo room
- [`cli/`](cli/) — event timing, WAV writer and optional ALSA output
- [`lab/`](lab/) — browser instrument, artwork and WASM bridge
- [Model notes](docs/model.md) — equations, assumptions and C++ integration

This is a reduced modal model, **not** a finite-element solver. The shell templates are hand-voiced, not predictions of a particular historical bell. The dimensions are estimates. The tree is a consumer, not a runtime dependency.

## License

[MIT](LICENSE) © 2026 Edward Welch.
