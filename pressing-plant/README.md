# Pressing Plant

A suite of audio plugins (AU + VST3, macOS, Apple Silicon and Intel) built from one DSP
library and one JUCE shell. Everything builds on GitHub Actions; nothing is installed locally.
See `.github/workflows/pressing-plant.yml`.

| Plugin | What it is | AU code | Folder |
| --- | --- | --- | --- |
| Tilt EQ | Tilt EQ with a movable range, loudness modes, variable-slope cuts | `Sesw` | `plugins/seesaw` |
| Color Limiter | Coloured limiter / compressor with transformer saturation | `Iron` | `plugins/iron` |
| Tube Tape | Tube + tape saturation, opto compressor, tone and emphasis filters | `Vlrl` | `plugins/valve-reel` |
| Dual Delay | Dual delay for performing: glide, note grid, ping-pong, tape, spring | `Thrw` | `plugins/throw` |

Source files and build targets keep their working names (Seesaw, Iron, ValveReel, Throw).
Manufacturer code `Prpl`, company "Pressing Plant". **Plugin codes are permanent**: never
change one after a release, and add new ones to this table.

## Layout

```
dsp/        header-only C++17, no dependencies: all the sound
  Core.h      parameter tables, settings strings, filters, small utilities
  Shell.h     on/off crossfade, hidden trims, click-free routing switches, mono handling
  <Plugin>.h  one chain per plugin: parameter table, presets, prepare / reset / setParams / process
shared/
  Wrapper.h   the JUCE processor and window, generated from each plugin's parameter table
plugins/<name>/Plugin.cpp   one line per plugin
tests/
  unit.cpp    plain C++ executable, non-zero on failure (runs in CI)
  render.cpp  CLI: raw float file in -> out, for measurements
```

`g++ -std=c++17 -O2 tests/unit.cpp -o unit && ./unit` runs every DSP test without JUCE.

## Shared behaviour

- **On** is a 15 ms crossfade; fully off, the audio is passed through untouched (bit-exact).
- Hidden **Input Trim / Output Trim** (`ppig`, `ppog`) sit before and after everything.
- Continuous controls are smoothed. Routing and model switches dip the output for about 4 ms
  on each side of the change instead of clicking.
- **Settings strings**: `key=value&key=value`, only non-default values; the older
  `key:value/key:value` also parses. "Copy settings" / "Paste settings" in every window.
  Parameter IDs are the keys.
- Any block size gives identical output; every time constant is in seconds and converted in
  `prepare(sampleRate)`; no allocation in `process`. All four report zero latency.

## What each chain does

All DSP here is original. Values with no published basis are design choices to tune by ear.

**Tilt EQ.** Eight first-order shelves, log-spaced between Range Low and Range High, sum to a
near-straight line in dB per octave (a 33 dB span over 10 Hz to 24 kHz measures -2.9 dB/oct).
Loudness modes: Standard (equal and opposite), Treble (bass fixed), Bass (treble fixed), Auto
(offset that keeps K-weighted pink noise at the same loudness). Low and high cuts: 6 to 48
dB/oct continuous, by blending Butterworth cascades of neighbouring order; -3 dB at the corner
at every slope; resonance is a bell at the corner. The cut at the end of its range is off.

**Color Limiter.** Feed-forward limiter with a 6 dB knee and ratios 2 / 4 / 8 / 20. The detector is split
at 250 Hz with separate attack and release per band; Warmth re-weights the bands and scales
the times (it is not an EQ). A slower second stage lengthens release after sustained limiting.
Color drives an input and an output transformer stage (bass-weighted odd saturation), harder
as the threshold drops; above 100 % the cores are driven up to 2.5x harder. Auto Gain is
`-threshold * (1 - 1/ratio) * (1 + auto/20)`: never derived from the signal. Left/Right or
Mid/Side linking with side detector gain. External sidechain bus.

**Tube Tape.** Drive and Calibration set the level into the models and are taken back out
afterwards. Nine tube voicings (asymmetric shaper with bias, bass weighting, sag) and ten tape
voicings (band limits from the published machine specs, head bump, odd saturation, level-
dependent high-frequency loss, hiss and mains hum). Amounts: 0 to 100 % blends the stage in,
100 to 200 % drives it up to 2.5x harder. Opto: COMP (3:1, reduction tops out near 14 dB) or
LIMIT (12:1, about ten times faster), at PRE / BTW / POST, or SAT, which compresses only what
feeds the saturators and undoes the gain after. Tone filter: low and high bands whose slope
runs from shelf boost through shelf cut to a true 12 dB/oct cut. Emphasis: the same shape as
shelves only, applied before the saturators and exactly inverted after (flat to 0.0001 dB with
the saturators off).

**Dual Delay.** Two mono delay lines, 3 ms to 8 s. Time is 0 to 1000 thousandths of the tempo unit
(a quarter note, or the MS value) times the multiplier, pulled toward the enabled note buttons
by Quantize. Glide slews the read head (pitch bends); with glide off, a second head crossfades
in. The write side of each loop runs soft limiter, tape (lo-fi morphs from a wide clean machine
to a worn cassette) and a band filter whose gain is normalised so it never lengthens decay.
With unequal times B's feedback is scaled so both lines share one RT60. Ping-pong A and A+B.
Panners blend level panning with a binaural model (0.66 ms delay and head shadow). Spring:
long allpass chains inside two feedback delays per side. Kill All, Kill Feedback, Infinite
Hold and Spring Hold are switches to automate or click.

## Not done yet

- HQ mode (oversampling). The saturators run at the host rate; very hard drive will alias.
- A/B, undo, per-control preset locks, typed note entry, tap tempo, meters inside sliders.
- Dual Delay: `abts` (A/B Time Sync) is stored and recalled but does not link the two time knobs;
  the tempo-multiplier steps (1/2x, 1x, 2x, 3x, 4x) are a guess.
- Tube Tape: filter resonance is a bell and does not self-oscillate.
- Loading in a real host is not covered by CI. Apple's `auval` is.

## Licences

JUCE is AGPLv3 or commercial; this repository is open, which satisfies AGPLv3.
