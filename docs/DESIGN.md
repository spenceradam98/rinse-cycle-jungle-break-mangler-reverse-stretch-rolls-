# Rinse Cycle: design

A tempo-synced break mangler for jungle and drum & bass: reverse, half / double speed, time-stretch glitch and repeat rolls, with a crusher and band filter on the repeats.
JUCE 8 + CMake, VST3 + AU + Standalone, macOS 11+ (universal, Intel safe: scalar C++, no `-march`) and Windows (static CRT).
Family: break tools, next to chop-shop, step-grid and touchstorm.

## Signal flow

```
in --+--> capture ring (32 s, stereo, always recording)
     |            |
     |            v
     |    playback head (Reverse | Half | Double | Stretch | Roll), 3 ms crossfade between heads
     |            |
     |            v
     |    crusher (downsample + bits, Crush Mix) -> band filter (on/off, Freq, Q)
     |            |
     +-- dry -----+--> mix -> output gain -> bypass crossfade -> out
```

While nothing is held, the output is the input, bit for bit. When a head is active, the dry level is `1 - Mix` and the wet level is `Mix`, so at 100% only the mangle plays.

## Triggers

| Source | How |
|---|---|
| Pads | Eight pads. They are momentary, or click-to-hold with Latch on, in which case latched pads are exclusive. Each pad writes the matching parameter with a host gesture, so it records as automation. |
| Parameters | `reverse`, `half`, `double`, `stretch`, `roll` (with `roll_div`). These are automatable on/off switches. |
| MIDI | C1 reverse, D1 half, E1 double, F1 stretch, G1 / A1 / B1 / C2 roll 1/4, 1/8, 1/16, 1/32. The plugin splits each block at MIDI events so notes land on the right sample. |
| Auto Mangle | On each 1/8 note with no manual trigger held, there is an `auto` chance of a random action (40% roll, 20% reverse, 15% half, 15% double, 10% stretch) for 1, 2 or 4 eighths. The RNG is seeded on reset, so bounces repeat exactly. |

Each trigger source carries an activation stamp, and the newest held one wins. Releasing it falls back to the next newest one still held, then to dry.

**Quantize.** A new trigger waits for the next grid line (1/32 to 1/4) of the host's beat position, or of the engine's own beat clock when the host is stopped. Releases and auto-mangler actions (which already start on the grid) engage immediately. The beat position is that of the current sample, so a trigger engages exactly on the line.

## Playback heads

Every head is anchored at the capture index where it started, `t`. "Segment" is 1/4, 1/2, 1 bar or 2 bars (4/4 is assumed), and lengths are fixed at the tempo when the head starts.

| Head | Reads | Loops every |
|---|---|---|
| Reverse | `t - phase`: the Segment before the press, backwards | Segment |
| Half | `t + phase / 2`: starts exactly where the audio is, half speed, an octave down | 2 x Segment |
| Double | `t - Segment + 2 phase`: the Segment before the press, twice as fast | Segment / 2 |
| Stretch | two Hann grains half a grain apart (sin² windows sum to one), each reading at normal speed from a start point that crawls forward at Stretch Speed. Pitch holds, time slows, and short grains glitch. On the first pass the outgoing grain is the live input, so it starts seamlessly. | 2 x Segment |
| Roll | `t + phase x rate`: the slice from the press. The first pass is the live audio, and later passes repeat it. Gate silences the tail of each repeat, Decay multiplies each repeat by `(1 - 0.4 decay)^n`, and Pitch ramps the rate to `2^(pitch/12)` over the first bar of rolling. Repeats stay on the grid (the slice is re-read faster or slower, not shortened). | Roll Length |

No head ever reads past the write position, and positions are clamped to it. Half, Stretch and the roll's first pass trail the live input. Each pass fades out over 2 ms at its end and fades in at the start of each repeat, and switching heads crossfades for 3 ms, so nothing clicks (the tests check the largest sample-to-sample step while hopping between all modes).

The capture holds 32 s. That's enough for Half or Stretch over a 2-bar Segment (4 bars of output) down to 40 BPM. Tempo is clamped to 40 to 300 BPM.

## Repeats processing

- **Crusher**: sample-and-hold at `rate` (1x to 32x), then rounding to `2^(bits - 1)` levels (16 bits is off). Crush Mix blends it.
- **Band filter**: a topology-preserving SVF band-pass, normalised to unity gain at the centre, 80 Hz to 12 kHz, Q 0.5 to 12. The cutoff is smoothed in log frequency and the on/off switch crossfades.

Neither ever touches the dry signal. The tests check that the dry is bit exact before a trigger.

## Controls

| Section | Controls |
|---|---|
| Triggers | Reverse, Half, Double, Stretch, Roll 1/4, 1/8, 1/16, 1/32; Latch |
| Timing & Stretch | Segment (1/4, 1/2, 1 Bar, 2 Bars), Quantize (Off, 1/32, 1/16, 1/8, 1/4), Auto Mangle, Stretch Speed (0.125x to 1x), Grain (5 to 150 ms) |
| Roll | Decay, Gate, Pitch (-12 to +12 st) |
| Crush | Bits (16 to 2), Downsample (1x to 32x), Mix |
| Band Filter | On, Freq, Q |
| Output | Mix, Output (-24 to +12 dB), Bypass |

Zero latency. Presets and saved sessions never come back with a trigger held.

## UI

The drum is a washing-machine porthole that shows the last five seconds of input painted around it. It spins with the playback head: forwards normally, backwards on Reverse, slower on Half and faster on Double. The region being mangled lights up, and a marker shows the read head. The hub shows the action, the roll count, the speed, or WAITING while a trigger waits for the grid. Four beat lights follow the bar.

Themes change rendering, not only colours:

| Theme | Knobs | Pads | Drum |
|---|---|---|---|
| Laundromat | bakelite timer dials | enamel push buttons | chrome bezel, smoked glass |
| Pirate Radio | flat matte | backlit rubber pads | green LCD scope, scanlines |
| Rave Flyer | neon rings | neon outlines | glowing ring, stars |
| Spin Dry | soft glass | flat stencil | flat print, concrete grain |

The editor resizes (from 70% to 200%, fixed aspect), and the theme and size are saved with the session.

## Tests (`tests/EngineTests.cpp`)

The tests cover:

- the parameter table, and every preset (in range, never holds a trigger, finite at 44.1, 48 and 96 kHz while cycling all triggers)
- a bit-exact idle passthrough
- roll repeats sample for sample, with gate, decay and pitch (+12 st doubles the zero-crossing rate after a bar)
- reverse, both passes
- half and double speed against an interpolated reference
- stretch keeping pitch within 5% at half speed
- quantised engagement on the exact grid sample, free-running and host-synced
- MIDI and last-pressed priority
- the crusher on a 4-bit grid and the band filter only on the repeats
- no clicks when hopping modes
- the auto mangler being repeatable and doing something
- a clean bypass
- CPU: 20 s of audio at full auto with crush and filter takes well under a second

The suite is clean under AddressSanitizer and UBSan.
