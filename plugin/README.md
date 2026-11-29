# Loop Lab Booster

The track effect from Loop Lab (the FX button in the mixer) as an AU and
VST3 plugin, with the same 17 presets.

## How it matches the app

In the app the effect is a chain of Web Audio nodes (`src/engine/booster.ts`).
`dsp/` is that chain in plain C++:

| Stage in the app | Here |
| --- | --- |
| `DynamicsCompressorNode` | `dsp/WebAudioCompressor.h`, a port of Chromium's compressor |
| `WaveShaperNode`, 2x oversampling | `dsp/WebAudioShaper.h`, a port of Chromium's shaper and half-band filters |
| `BiquadFilterNode` lowpass, modulated `DelayNode` | `dsp/Filters.h` |
| the control mapping and presets | `dsp/BoosterParams.h`, and `dsp/Presets.h` generated from `booster.ts` |

`tests/null-test.mjs` renders the same audio through the app's effect in
Chromium and through this code, and prints the difference. Measured at 44.1
and 48 kHz:

- The 12 presets without wow and flutter differ from the app by -127 to
  -138 dB, which is rounding error.
- The 5 presets with wow and flutter (Default, Master Hump, Vacuum Pumped,
  Old School Crunch, Gentle Wow) match to between -76 and -85 dB once the
  wobble's phase is lined up. The phase is free-running in the app as well:
  it depends on the moment the effect is switched on.

Two things are deliberately the same as the app: the dry signal is not
delayed to meet the processed signal (that is how the parallel presets
sound there), and the wow LFOs are a plain sine and triangle.

One thing differs: the plugin reports the wet path's delay (the compressor's
6 ms lookahead plus the oversampler) to the host, so a fully wet track stays
in time with the rest of the session. The app does not compensate for it.

`npm test` fails if the presets or the control mapping in `booster.ts`
change without `npm run gen:plugin` being run, and `tests/unit.cpp` fails if
the C++ mapping stops reproducing the generated values.

## Building

GitHub Actions builds it (`.github/workflows/plugin.yml`) and publishes an
installer on the repository's Releases page. To build by hand on a Mac:

    cmake -S plugin -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --target LoopLabBooster_AU LoopLabBooster_VST3 -j

## Pro Tools

Pro Tools only loads AAX plugins, which need a signature from Avid. Until
there is one, load the VST3 or AU inside Pro Tools through a wrapper plugin
(DDMF Metaplugin, Blue Cat PatchWork).

## Licences

The plugin formats and the window come from [JUCE](https://juce.com), used
under its AGPLv3 option. The compressor and waveshaper are ports of code from
Chromium (BSD; the notices are in the source files).
