# Plugin build playbook

What was learned building **Loop Lab Booster** (AU + VST3, macOS), written so a new
project can go from a written spec to an installable plugin without rediscovering it.
Working reference: <https://github.com/williambbailey-maker/version/tree/main/plugin>
and `.github/workflows/plugin.yml` in the same repository.

## 1. Constraints this playbook assumes

- The owner works on a Mac and installs **no toolchain**. Everything builds on GitHub
  Actions (`macos-latest`) and arrives as a `.pkg` on the repo's Releases page.
- Formats: **AU and VST3**, universal (Apple Silicon + Intel). No AAX.
- **Pro Tools** only loads AAX, and retail Pro Tools refuses AAX that Avid has not
  signed (Avid developer account + PACE/iLok signing). So Pro Tools use goes through
  a wrapper: **DDMF Metaplugin** (use "Metaplugin", not "MetapluginSynth", which has no
  audio input) or Blue Cat PatchWork. One wrapper purchase covers every plugin.
- Builds are **ad-hoc signed, not notarized**. The installer needs a one-time
  "Open Anyway" in System Settings, Privacy & Security.

## 2. Architecture that worked

```
plugin/
  CMakeLists.txt        # DSP tests (no JUCE) + juce_add_plugin
  dsp/                  # header-only C++17, zero dependencies: ALL the sound
    <Stage>.h           # one stage per file (compressor, shaper, filters, ...)
    <Name>Params.h      # the control struct + pure mapping functions
    <Name>.h            # the chain: prepare / reset / apply / process
    Presets.h           # preset table (generated if there is a source of truth)
  src/
    PluginProcessor.*   # JUCE: parameters, state, calls dsp/. No DSP here.
    PluginEditor.*      # JUCE: window
  tests/
    unit.cpp            # plain C++ executable, returns non-zero on failure
    render.cpp          # CLI: raw float file in -> out, for measurements
```

Rule: **JUCE is only the shell.** `dsp/` compiles with `g++ -std=c++17` alone, so it
can be tested, measured and compile-checked on any machine in seconds.

## 3. CMake essentials

```cmake
cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")   # before project()
project(MyPlugin VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)

enable_testing()
add_executable(dsp_tests tests/unit.cpp)        # no JUCE
add_test(NAME dsp COMMAND dsp_tests)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                     GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(MyPlugin
  PRODUCT_NAME "My Plugin"  COMPANY_NAME "My Company"
  BUNDLE_ID "com.example.myplugin"
  PLUGIN_MANUFACTURER_CODE Mfgr     # 4 chars, at least one UPPERCASE (AU rule); same for all your plugins
  PLUGIN_CODE Mypl                  # 4 chars, UNIQUE per plugin, never change after release
  FORMATS AU VST3                   # add Standalone off-Mac to look at the window
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Fx Dynamics  AU_MAIN_TYPE kAudioUnitType_Effect)
target_sources(MyPlugin PRIVATE src/PluginProcessor.cpp src/PluginEditor.cpp)
target_include_directories(MyPlugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(MyPlugin PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(MyPlugin PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
```

Useful options to add: a `-D..._JUCE_DIR=` to use a JUCE checkout on disk
(`add_subdirectory`), and a switch to build only the DSP tests.

## 4. DSP rules

- **Any block size must give identical output.** Keep stage state as a sample-by-sample
  stream; if something updates "every N frames", count frames across calls. Test it by
  hashing output at block sizes 1, 37, 128, 512, 4096.
- **Sample-rate aware.** Every time constant and delay in seconds, converted in
  `prepare(sampleRate)`. Hosts will ask for 22 kHz to 192 kHz (Apple's validator does).
- **Smooth gains and mixes** with a one-pole (about 10 ms) to avoid zipper noise; offer a
  `snap` flag so tests can jump straight to a setting.
- **No allocation, locks or file access in `process`.** Recomputing a lookup table when a
  parameter changes is acceptable; doing it every block is not.
- **Report latency** (lookahead, oversampling filters) so the host keeps the track in time.
- **Bypass must be bit-transparent** when the effect is off; test it.
- `juce::ScopedNoDenormals` at the top of `processBlock`.
- Mono: run the stereo chain on two identical channels and keep one.

## 5. JUCE processor pattern

- Parameters in an `AudioProcessorValueTreeState`; cache `getRawParameterValue` pointers.
- Each block: read parameters into the plain params struct, compare with the last one
  applied, call `dsp.apply(params)` only when different.
- **Gotcha: stepped ranges do not read back exactly.** `NormalisableRange(0.1f, 5, 0.1f)`
  returns 1.0000001 for 1.0. Snap in code: `round(v / step) * step` (in double), or
  presets will never match and "Custom" shows instead of the preset name.
- Presets: a table in `dsp/Presets.h`; expose them as host programs
  (`getNumPrograms` / `setCurrentProgram`) and in a ComboBox. `loadPreset` sets every
  parameter with `setValueNotifyingHost(convertTo0to1(v))`. Show "Custom" when no preset
  matches the current values (poll at ~10 Hz).
- State: `state.copyState().createXml()` / `replaceState`. `setLatencySamples` in
  `prepareToPlay`. Support mono and stereo in `isBusesLayoutSupported` (in == out).

## 6. JUCE editor pattern

- One `LookAndFeel_V4` member with colours set, `setLookAndFeel(&look)` in the
  constructor and `setLookAndFeel(nullptr)` in the destructor.
- **Gotcha:** sliders built as members pick their colours up before the look is set.
  Call `sendLookAndFeelChange()` at the end of the constructor or value text is invisible.
- `SliderAttachment` / `ComboBoxAttachment` per control; fixed `setSize`; lay out in
  `resized()` with a simple grid. `juce::FontOptions` for fonts in JUCE 8.

## 7. Testing and proof

1. **`tests/unit.cpp`** (runs in CI): control mapping against known values, block-size
   independence, bypass transparency, reported latency, finite and non-silent output.
2. **Null test** when a reference implementation exists: render the same audio through
   both, subtract, report `10*log10(sum(err^2)/sum(ref^2))`. Below about -100 dB is
   rounding error. Anything with a free-running LFO needs its phase lined up first.
3. **Apple `auval`** in CI: `auval -v aufx <PLUGIN_CODE> <MANUFACTURER_CODE>` after
   copying the `.component` to `~/Library/Audio/Plug-Ins/Components` and
   `killall -9 AudioComponentRegistrar`.
4. **Compile check and screenshot without a Mac:** on Linux, build `VST3` +
   `Standalone`, run the standalone under `Xvfb`, and screenshot it. Packages needed:
   `libasound2-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev
   libfreetype-dev libfontconfig1-dev libgl1-mesa-dev`.
5. If there is a single source of truth for presets or mappings (here, the web app's
   TypeScript), **generate** the C++ table from it and add a test that fails when the
   generated file is stale.

Not verified by any of the above: loading in a real host. That needs the owner's Mac.

## 8. CI workflow (macos-latest), in order

```
cmake -S plugin -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target dsp_tests -j 4 && ./build/dsp_tests
cmake --build build --target MyPlugin_AU MyPlugin_VST3 -j 4
# artefacts: build/MyPlugin_artefacts/Release/{AU/*.component,VST3/*.vst3}
lipo -archs "<bundle>/Contents/MacOS/<Product Name>"          # expect: x86_64 arm64
codesign --force --deep --sign - "<bundle>"                   # ad-hoc
auval -v aufx Mypl Mfgr
# installer: system plugin folders, so nothing is quarantined after install
mkdir -p pkgroot/Library/Audio/Plug-Ins/{Components,VST3} && cp -R ...
pkgbuild --root pkgroot --identifier com.example.myplugin.pkg --version "$VERSION" \
         --install-location / "My-Plugin-$VERSION.pkg"
# publish on main only (permissions: contents: write, GH_TOKEN set)
gh release view "$TAG" && gh release upload "$TAG" "$FILE" --clobber \
  || gh release create "$TAG" "$FILE" --title ... --notes-file notes.md --target "$GITHUB_SHA"
```

- Trigger on `plugin/**` path changes, pull requests (build + validate only), and
  `workflow_dispatch`. Read the version from `project(... VERSION x.y.z)`.
- A full run took about 4 minutes.

## 9. What the owner does

Install: open the `.pkg`, "Open Anyway" once, enter the Mac password, restart the host.
The plugin appears under the company name. In Pro Tools: insert **Metaplugin**, scan,
drag the plugin onto the board, cable Audio Input -> plugin -> Audio Output (left and
right), double-click the plugin box to open its window.

## 10. Reusable DSP from the reference build

All in `plugin/dsp/` of the reference repo, header-only:

| File | What it is |
| --- | --- |
| `WebAudioCompressor.h` | Feed-forward compressor with 6 ms lookahead, soft knee, adaptive release, auto make-up (port of Chromium's, BSD) |
| `WebAudioShaper.h` | Lookup-curve waveshaper with 2x oversampling (two half-band FIRs; 128 frames latency) |
| `Filters.h` | Biquad lowpass (Q in dB) and a linearly interpolated, modulatable delay line |
| `Booster.h` | Example chain: pre gain, compressor, shaper, lowpass, wow/flutter, post gain, dry/wet, smoothing, chunked processing |
| `BoosterParams.h` | Example of control struct + pure mapping functions |

Keep the BSD notices when copying the first two.

## 11. Things to settle from each spec before writing code

- Every control: name, unit, range, step, default, and what it maps to.
- Signal flow as a diagram, including where dry/wet splits and rejoins.
- Channel layouts (mono, stereo, mono-to-stereo), and whether stereo is linked.
- Latency: is lookahead or oversampling involved, and is the dry path delayed to match?
- Presets: names and full values. **Do not reuse another product's name or preset
  names** in anything public.
- Metering or visual feedback the window must show.
- What "correct" means: a reference to null against, or listening only.

## 12. Several plugins in one project

- One `dsp/` library shared by all; one folder per plugin with its own `src/` and
  preset table; a small CMake function wrapping `juce_add_plugin`.
- Keep a table of `PLUGIN_CODE`s in the repo. They must be unique and permanent.
- One manufacturer code and company name for all, so they group together in hosts.
- CI: a matrix over plugins, or one job building all targets; one installer per
  plugin or a single bundle installer. Tag releases `<plugin>-v<version>`.

## 13. Licences and limits

- **JUCE** is AGPLv3 or commercial. An open repository satisfies AGPLv3; a closed-source
  release needs a JUCE licence.
- Code ported from Chromium is BSD: keep the notice in the file.
- In the build environment used here, running a downloaded third-party validator
  (pluginval) was blocked; `auval` covers the Audio Unit.
