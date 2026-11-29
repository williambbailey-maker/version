// DSP tests with no dependencies. They hold the C++ port to the web app:
// the control mapping must reproduce the values generated from
// src/engine/booster.ts, and the audio must not depend on the host's
// block size.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../dsp/Booster.h"
#include "../dsp/Presets.h"
#include "Golden.h"

static int failures = 0;

static void expectNear(const char* what, const char* id, double got, double want, double tol) {
  if (std::fabs(got - want) > tol) {
    std::printf("FAIL %s [%s]: got %.12g, want %.12g\n", what, id, got, want);
    ++failures;
  }
}

static std::vector<float> testSignal(int frames, double sampleRate, int channel) {
  std::vector<float> x(static_cast<size_t>(frames));
  unsigned seed = 12345u + static_cast<unsigned>(channel);
  for (int i = 0; i < frames; ++i) {
    seed = seed * 1664525u + 1013904223u;
    const double noise = (static_cast<double>(seed >> 8) / 8388608.0) - 1.0;
    const double t = i / sampleRate;
    // a kick-like thump every half second, a tone, and some noise
    const double beat = std::fmod(t, 0.5);
    const double kick = std::exp(-beat * 18.0) * std::sin(6.2831853 * (55.0 + 90.0 * std::exp(-beat * 30.0)) * beat);
    x[static_cast<size_t>(i)] = static_cast<float>(0.8 * kick + 0.2 * std::sin(6.2831853 * 440.0 * t) + 0.05 * noise);
  }
  return x;
}

int main() {
  using namespace looplab;

  // 1. Every preset's controls map to the same stage settings as in the web app.
  const int goldenCount = static_cast<int>(sizeof(kGolden) / sizeof(kGolden[0]));
  if (goldenCount != kPresetCount) { std::printf("FAIL preset count %d vs golden %d\n", kPresetCount, goldenCount); ++failures; }
  for (int i = 0; i < kPresetCount && i < goldenCount; ++i) {
    const auto& p = kPresets[i];
    const auto& g = kGolden[i];
    if (std::strcmp(p.id, g.id) != 0) { std::printf("FAIL order: %s vs %s\n", p.id, g.id); ++failures; continue; }
    const auto c = compressorSettings(p.params);
    const auto w = wowSettings(p.params);
    const auto io = ioGains(p.params);
    expectNear("threshold", p.id, c.threshold, g.threshold, 1e-4);
    expectNear("ratio", p.id, c.ratio, g.ratio, 1e-4);
    expectNear("knee", p.id, c.knee, g.knee, 1e-4);
    expectNear("attack", p.id, c.attack, g.attack, 1e-7);
    expectNear("release", p.id, c.release, g.release, 1e-6);
    expectNear("lowpassHz", p.id, lowpassHz(p.params), g.lowpassHz, 1e-2);
    expectNear("wowHz", p.id, w.wowHz, g.wowHz, 1e-6);
    expectNear("flutterHz", p.id, w.flutterHz, g.flutterHz, 1e-9);
    expectNear("wowDepth", p.id, w.wowDepth, g.wowDepth, 1e-9);
    expectNear("flutterDepth", p.id, w.flutterDepth, g.flutterDepth, 1e-10);
    expectNear("base", p.id, w.base, g.base, 1e-12);
    expectNear("wet", p.id, w.wet, g.wet, 1e-6);
    expectNear("pre", p.id, io.pre, g.pre, 1e-5);
    expectNear("post", p.id, io.post, g.post, 1e-5);
    const auto curve = shaperCurve(p.params);
    const int points = static_cast<int>(sizeof(kGoldenCurveIndex) / sizeof(kGoldenCurveIndex[0]));
    for (int k = 0; k < points; ++k) expectNear("curve", p.id, curve[static_cast<size_t>(kGoldenCurveIndex[k])], g.curve[k], 2e-7);
  }

  // 2. The same audio comes out whatever block size the host uses.
  const double sr = 48000.0;
  const int frames = 48000;
  for (const char* id : {"default", "slam", "gentle-wow", "glue"}) {
    const Preset* preset = nullptr;
    for (const auto& p : kPresets) if (std::strcmp(p.id, id) == 0) preset = &p;
    std::vector<float> refL, refR;
    for (int block : {128, 1, 37, 512, 4096}) {
      auto l = testSignal(frames, sr, 0), r = testSignal(frames, sr, 1);
      Booster fx;
      fx.prepare(sr);
      fx.apply(preset->params, true);
      fx.setOn(true, true);
      for (int at = 0; at < frames; at += block) fx.process(l.data() + at, r.data() + at, std::min(block, frames - at));
      if (refL.empty()) { refL = l; refR = r; continue; }
      if (std::memcmp(refL.data(), l.data(), l.size() * sizeof(float)) != 0 || std::memcmp(refR.data(), r.data(), r.size() * sizeof(float)) != 0) {
        std::printf("FAIL block size %d changes the output of %s\n", block, id);
        ++failures;
      }
    }
    // 3. Sanity: finite, and not silent.
    double energy = 0;
    for (float v : refL) { if (!std::isfinite(v)) { std::printf("FAIL non-finite output in %s\n", id); ++failures; break; } energy += static_cast<double>(v) * v; }
    if (!(energy > 1.0)) { std::printf("FAIL %s is silent\n", id); ++failures; }
  }

  // 4. Switched off, the effect passes audio through untouched.
  {
    auto l = testSignal(4800, sr, 0), r = testSignal(4800, sr, 1);
    const auto l0 = l, r0 = r;
    Booster fx;
    fx.prepare(sr);
    fx.apply(kPresets[0].params, true);
    fx.setOn(false, true);
    fx.process(l.data(), r.data(), 4800);
    if (l != l0 || r != r0) { std::printf("FAIL bypass is not transparent\n"); ++failures; }
  }

  // 5. Reported latency: the compressor's 6 ms lookahead plus the oversampler.
  {
    Booster fx;
    fx.prepare(44100.0);
    if (fx.latencyFrames() != 264 + 128) { std::printf("FAIL latency at 44.1k: %d\n", fx.latencyFrames()); ++failures; }
    fx.prepare(48000.0);
    if (fx.latencyFrames() != 288 + 128) { std::printf("FAIL latency at 48k: %d\n", fx.latencyFrames()); ++failures; }
  }

  std::printf(failures ? "%d FAILED\n" : "all DSP tests passed\n", failures);
  return failures ? 1 : 0;
}
