# Rinse Cycle

A jungle break mangler. Put it on a drum bus and it keeps the last few bars of whatever comes in. Hold a pad, play a MIDI note, or let the auto mangler pick, and it reverses, half-speeds, double-speeds, time-stretches or rolls the break, all in time with the host.

- **Reverse**: the last Segment played backwards, looping.
- **Half / Double**: the Segment at half speed (an octave down, twice as long) or double speed (an octave up, twice over).
- **Stretch glitch**: a granular time-stretch that slows the break while keeping its pitch. Short grains buzz and glitch.
- **Roll**: repeats the slice from where you pressed, at 1/4, 1/8, 1/16 or 1/32, with Decay, Gate and a Pitch ramp for snare-roll risers.
- **Crush + band filter**: these only touch the mangled audio, never the dry signal.
- **Quantize**: a trigger waits for the next grid line (Off, 1/32 to 1/4), so every mangle lands on the beat.
- **Auto Mangle**: a chance on every 1/8 note to fire a random trigger. It is seeded, so a bounce sounds the same every time.

It works on any incoming audio, live or from the timeline, so there's nothing to load. MIDI triggers use white keys from C1: C1 reverse, D1 half, E1 double, F1 stretch, and G1, A1, B1 and C2 roll at 1/4, 1/8, 1/16 and 1/32. When several are held, the newest one wins. There are 16 factory presets in three banks and four UI themes. See `docs/DESIGN.md` for how it works.

![Themes](docs/screenshots/themes.png)

## Build

CI (`.github/workflows/build.yml`) builds universal macOS (11+) VST3 + AU + Standalone and Windows x64 VST3 + Standalone. It runs the engine tests and makes a `.pkg` and a `Setup.exe`. Every successful build of `main` (or a `v*` tag) publishes both to a GitHub Release.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release            # fetches JUCE 8.0.4
# or: cmake -B build -DJUCE_DIR=/path/to/JUCE
cmake --build build --config Release
ctest --test-dir build                                # engine tests
```

macOS builds target macOS 11+ universal (Intel + Apple Silicon). No AVX2 or other `-march` flags are used, because the DSP is scalar C++. Windows builds use the static runtime.

Layout: `Source/engine` is plain C++ with no JUCE (capture ring, playback heads, quantiser, auto mangler, crusher, filter, presets), with tests in `tests/`. `Source/plugin` holds the JUCE wrapper, the editor and the themes. `tools/Snapshots.cpp` (`-DRINSECYCLE_BUILD_SNAPSHOTS=ON`, run under `xvfb-run` on Linux) renders the screenshots.

User presets are `.rcpreset` files in `~/Library/Application Support/Rinse Cycle/Presets` (macOS) or `%APPDATA%\Rinse Cycle\Presets` (Windows).
