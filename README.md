# Bellfoundry

A playable, sample-free bell synthesizer. A C++17 engine turns a short mechanical collision into the motion of a resonant shell. The same engine runs in a browser AudioWorklet, renders WAV files, and plays through ALSA on Linux. No sample downloads, audio service or network connection are needed to play.

## Play the lab

Open **`build/Bellfoundry.html`** in a current desktop browser. The file is self-contained: it can be copied by itself. If you have a source checkout, [build the lab](#build-the-lab) first.

- Turn the listening volume down to start. Click **Strike** or press **Space**. Strike again before the tail fades: the first strike is still moving the same metal. **Stop** or **Esc** damps it.
- Click the bell itself to change the contact point and strike. Angle 0° faces the listener. The height and angle sliders can reach around to the back.
- Edit **Ø** under the bell to set the mouth diameter in meters. Press Enter to scale the entire shell. Doubling the diameter lowers the pitch one octave and multiplies the estimated mass by eight. Diameter and pitch are linked, not independent: recipes store the resulting pitch. Changing alloy holds pitch fixed and recalculates size.
- Try **Minster** dry with iron, then wood, without changing velocity. Compare a zero mode split to a split of 2×. Listen to the slow pulse in the decay of **Temple**.
- Selecting a factory bell replaces all settings. Changing the casting or space damps the current sound. Changes to mallet, speed and position apply to the next hit without stopping the tail.
- Save a `.bell` recipe with the disk icon; reopen it with the folder. **Export WAV** renders one fresh 20-second strike at 48 kHz, independent of listening volume and mute. Use the CLI for longer decays and repeated impacts.

The lab uses WebAssembly and AudioWorklet. If a browser disallows worklets from a local file, run `python3 -m http.server 8090 --bind 127.0.0.1 --directory build` and open `http://127.0.0.1:8090/Bellfoundry.html`. For use on another device, copy the HTML or serve it over HTTPS; ordinary LAN HTTP isn't a secure audio context.

## Listen inside the bell

Open [great-bell.bell](examples/great-bell.bell) with the folder button. This is a four-meter Minster with a steel striker and 2,048 resonators. Strike once on **All**, then again on **Original**. Most of the difference is in the attack. Try **Shell** alone, then switch back to **All** while it rings. Use **Dry** to compare families without a lingering room tail.

- **Modes** is logarithmic. Type an even number in the readout, use the arrow keys for single pairs, or click **Max**. Minster at 2 isolates the hum; 10 gives the five principal pairs; 64 is the original bank. Beyond the original bank, each group adds a mixture of mode families, not simply ever-higher pitches.
- **Original** solos the hand-voiced pairs. **Rim** follows the circumference, **Axial** runs up the wall, **Shell** combines both directions and **Local** concentrates around the lip, bow, shoulder and crown. Selecting a family outside the current cap expands the bank. Strike to excite newly added modes. Solos aren't normalized; some are much quieter than the complete bell.
- **Mode split** controls beating within a pair. **HF damping** changes how quickly the treble fades: 0.25× gives a longer shimmer, 4× a shorter attack. At 1× the original damping is unchanged.
- The chart shows the selected pairs at the 48 kHz export rate. Hover to inspect frequency, beating and decay. The moving trace measures browser playback before volume. High pitches and lower sample rates can leave fewer than 2,048 usable modes: pairs too close to Nyquist are excluded.
- **Active** counts the unmuted resonators still ringing. **DSP** estimates the percentage of the real-time audio budget spent rendering blocks, not total device CPU. The worklet timer is coarse. If playback breaks up, lower Modes and strike again. Offline export doesn't need to run in real time.

## Build the native engine

CMake 3.13+ and a C++17 compiler with threads and filesystem support are sufficient. ALSA development headers (`libasound2-dev` on Debian) are optional and auto-detected. Python 3.8+ enables the CLI/adapter tests. No build step plays sound.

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

### Gong listening study

`cmake --build build --target gongs` renders three original 18-second desktop stereo strikes to `build/previews/gongs/` and packages `build/GongAudition.html` (Python 3, no network or Zig needed). Open it locally and choose A, B or C; Escape stops playback. These are not split-channel tree mixes.

`examples/gong.cpp` explores a separate plate model using the engine's Cathedral room. Eight split pairs carry the strike. A decaying frequency shift bends the low modes; 360 weak modes swell after impact to suggest the spreading shimmer of a tam-tam. The curves are prescribed, not a simulation of nonlinear energy transfer. This experiment does not change the bell presets or CLI.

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

Set `--modes` (even, 2–2048), `--damping` (0.25–4) and `--family` (`all`, `original`, `rim`, `axial`, `shell`, `local`) or use the same keys without `--` in a recipe. The default sound is the original factory casting. Requesting an extension family without a cap selects the maximum. An explicit cap applies **before** the solo. Run `build/bellfoundry --help` for ranges.

Recipes are UTF-8 `key=value` lines with optional `#` comment lines. See [vesper.bell](examples/vesper.bell). `profile` selects defaults, then recipe settings apply, then command-line overrides. `pitch` is in Hz, `velocity` in m/s, `height` is a fraction down the shell (0.91 at the sound bow), and `angle` is in degrees. Seed and settings together identify a casting.

```sh
# Compare the same dry strike with and without the extension families.
build/bellfoundry render build/full.wav --patch examples/great-bell.bell
build/bellfoundry render build/original.wav --patch examples/great-bell.bell --family original
build/bellfoundry inspect --modes 2048 --family rim

# Try a different striker without modifying the recipe.
build/bellfoundry render build/felt.wav --patch examples/vesper.bell --mallet felt --space dry

# Two blows on ONE ringing bell, at different positions and speeds.
# --hit seconds[:velocity[:height[:angle]]] replaces the implicit hit at zero.
build/bellfoundry render build/restrike.wav --hit 0:1.2 --hit 1.85:2.6:0.92:18
```

The CLI streams 48 kHz, stereo, signed 16-bit PCM. `--seconds` includes any initial silence. The last 50 ms fade out; set a longer duration to capture a very deep bell. `render` overwrites its destination. `inspect` lists the estimated size, frequencies, doublet beat rates and T60s. The engine is deterministic; the last bits can differ between compilers.

## Desktop carillon

The native engine can ring **up to 128 independently cast bells**, each with its own 2–2,048 modes and up to four concurrent mechanical contacts. All share one acoustic space. The offline browser lab remains a single-bell editor: the desktop engine can play the recipes you make there.

```sh
# No sound device. Compare with --sympathy 0 to remove the unstruck receiver.
build/bellfoundry render build/coupled.wav --score examples/coupling.score \
  --modes 2048 --space cathedral --sympathy 0.8 --gain -6 --seconds 25

# Silent full-bank stress test; then measure a specific performance.
build/bellfoundry bench --bells 22 --modes 2048 --threads 8 --seconds 30 \
  --space cathedral --sympathy 0.5 --gain -24
build/bellfoundry bench --score examples/coupling.score --modes 2048 --seconds 25
```

A [score](examples/coupling.score) is plain text. Declare each shell before its first hit; an unstruck shell can still respond to its neighbors.

```text
# bell NAME PITCH_HZ [PATH_TO_RECIPE]
bell bass 110
bell neighbor 220 "vesper.bell"
# hit NAME SECONDS[:VELOCITY[:HEIGHT[:ANGLE]]]
hit bass 0.25:1.8
hit bass 2.75:1.2:0.88:20
```

- Names, not pitches, identify physical bells. Repeat a name to re-excite the same shell. Equal timestamps give simultaneous impacts. Timestamps are rounded to the nearest frame; set `--seconds` long enough for every hit plus the tail. `--score` replaces `--hit` and `--pitch`.
- Recipe paths are relative to the score. A local recipe replaces the global `--patch` for that bell. Explicit CLI voicing options override either. The declared pitch always wins. Without an explicit seed, declaration order gives different castings. `--space` (or the global patch/profile) sets the **one** room, never a per-bell room.
- `--sympathy 0..1` adds the response of neighboring shells; default 0. This is a first-order approximation, not an acoustic feedback loop. `--gain -60..0` dB trims the sum before the room and peak guard. Allow headroom for dense chords. Neither option changes stored recipes.
- `--threads` includes the caller; default up to eight, limited by the number of bells. `--engine auto` uses AVX2 on supported x86 GCC/Clang builds. Other targets fall back to scalar. `--engine scalar --threads 1` is the reference. Single-bell renders without a score still default to scalar for compatibility.
- With no score, `bench` strikes every bell in unison four times per second (default 22 low Minsters at 2,048 modes). It measures synthesis, not WAV conversion, playback, or network throughput. Look at the slowest blocks as well as the average. A block over budget indicates a possible need for buffering, **not** an observed dropout. See [model notes](docs/model.md#native-ensembles) for architecture and embedding.

## Private score arranger

The optional [arranger](arranger/arrange.py) turns local MIDI (type 0/1), MusicXML (`.musicxml`, `.xml`, `.mxl`), ABC and Humdrum `**kern` files into stereo bell performances. Build the native CLI first, then set up Python 3.10+ in a separate environment:

```sh
python3 -m venv build/arranger-env
. build/arranger-env/bin/activate
pip install -r arranger/requirements.txt
python tests/arranger.py
mkdir -p ~/Music/Bellfoundry/Inbox
python arranger/demo.py ~/Music/Bellfoundry/Inbox/Glass.mid
python arranger/arrange.py ~/Music/Bellfoundry/Inbox
```

Open `~/Music/Bellfoundry/Library/index.html` directly in a browser. Select an arrangement, press Play, or click the strike timeline to seek. Nothing plays automatically. Drop more scores into Inbox and repeat the last command; the importer scans one directory level, caches by file content, name and settings, and keeps previous variations. To remove an entry, move its generated directory out of Library and the source out of Inbox before rerunning. Keep both directories outside Git. After installing dependencies no network service is needed. Import only trusted local files.

```sh
python arranger/arrange.py song.mid --list
python arranger/arrange.py song.mid --track 1 --track 2 --space cathedral --speed 0.9 --transpose -5
python arranger/arrange.py piece.mxl --library /path/to/private/library --tail 12 --gain -18
```

Mido merges track timing including conductor tempo changes. Verovio converts notation first; verify repeats, dynamics and tempo, especially for ABC. Use one work per file. Track numbers start at zero. Each pitch drives one persistent shell: wood-struck Mellow above the bass register, steel-struck Colossus below C3. Repeated pitches shorten the chosen decay. Simultaneous unisons use the highest velocity. Notes outside MIDI 30–86 shift by octaves. Channel 10 percussion is skipped; bends, pedals, program changes and note releases do not control the bells. Limits: 600 seconds including a 250 ms lead and final tail. Long, dense scores can take time and disk space (about 11 MiB/minute of audio).

Each entry includes `preview.wav`, a reusable `music.score` with its `.bell` recipes, and `cues.json` containing `[milliseconds, sounding MIDI pitch, velocity]` from the WAV start. The score ZIP bundles the recipes and cues, not the input or WAV. **Desktop stereo is not a calibrated split-channel tree mix.** No tree connection, schedule changes or automatic deployment.

## First customer: Evergreen

`examples/tree_export.py` adapts an ordinary Bellfoundry WAV to the RGBLED tree's unusual DAC routing **offline**. It only creates a new file; it doesn't contact the Pi or change the working show.

```sh
python3 examples/tree_export.py build/minster.wav build/tree-preview.wav --wake
```

Right: mono fold-down at −12 dB. Left: low-passed fold-down at −36 dB. `--wake` **prepends one second** with a −46 dBFS, 200 Hz subwoofer wake tone from 250–1000 ms. Omit it to preserve strike times. This is a preview, not a drop-in replacement for scheduled recordings with their own light cues. Audition the original stereo WAV on normal speakers.

### Buffered desktop-to-player stream (experimental)

`render -` writes a finite WAV to stdout as it is synthesized. The optional [tree stream adapter](examples/tree_stream.py) reads that pipe, applies exactly the same calibration as the offline adapter **on the desktop**, then pipes raw PCM through SSH to a remote `aplay`. No receiver install, extra listening port or remote file is needed. The desktop need not have ALSA. The remote needs SSH, key-based login, a verified host key and ALSA utilities.

```sh
# Bash: silent end-to-end test on a receiver you control. Replace USER@HOST.
set -o pipefail
build/bellfoundry render - --score examples/coupling.score --modes 2048 \
  --space cathedral --gain -6 --seconds 25 | \
  python3 examples/tree_stream.py USER@HOST --device null --wake
```

`null` is the default. Only select the actual DAC with `--device` during a coordinated test, with the speakers turned down and the device free. **Do not pipe uncalibrated `render -` output straight to a split subwoofer/speaker DAC.** This adapter expects the original stereo signal, not an already calibrated WAV.

The stream is 48 kHz stereo S16_LE (1.536 Mbit/s before SSH overhead). The player requests a 250 ms ALSA buffer (`--buffer-ms 80..1000`); network and pipe queues add variable delay. `--wake` adds one second to the timeline. This is for buffered performances, not interactive pads, guaranteed synchronized lighting or automatic failover. It neither arbitrates audio with Evergreen nor changes its schedule. Keep local scheduled files available when the desktop or network is down.

## Inside the foundry

- [`include/bellfoundry/`](include/bellfoundry/) — public C++ types and factory presets
- [`src/`](src/) — collision, modal bank and stereo room
- [`cli/`](cli/) — scores, event timing, benchmark, WAV writer and optional ALSA output
- [`lab/`](lab/) — browser instrument, artwork and WASM bridge
- [Model notes](docs/model.md) — equations, assumptions and C++ integration

This is a reduced modal model, **not** a finite-element solver. The shell templates are hand-voiced, not predictions of a particular historical bell. The dimensions are estimates. The tree is a consumer, not a runtime dependency.

## License

[MIT](LICENSE) © 2026 Edward Welch.
