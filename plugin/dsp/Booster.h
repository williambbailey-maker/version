// The Loop Lab effect: the same chain the web app builds from Web Audio
// nodes, as plain C++.
//
//   input ─┬─ dry ─────────────────────────────────────────────┬─ output
//          └─ pre ─ compressor ─ shaper ─ lowpass ─ wow ─ post ─┘
//
// Each stage is a port of the browser's own node, so a preset sounds here
// as it does in Loop Lab. As in the app, the dry path is not delayed to
// meet the wet path; that is part of how the parallel presets sound.
#pragma once

#include <array>
#include <cmath>
#include <vector>

#include "BoosterParams.h"
#include "Filters.h"
#include "WebAudioCompressor.h"
#include "WebAudioShaper.h"

namespace looplab {

class Booster {
 public:
  void prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    compressor_.prepare(static_cast<float>(sampleRate));
    for (auto& d : delay_) d.prepare(0.05, static_cast<float>(sampleRate));
    // Time constant of the control ramps: 10 ms, as the app's setTargetAtTime calls use.
    smoothing_ = 1.0 - std::exp(-1.0 / (0.01 * sampleRate));
    reset();
    apply(params_, true);
  }

  void reset() {
    compressor_.reset();
    for (auto& s : shaper_) s.reset();
    for (auto& f : lowpass_) f.reset();
    for (auto& d : delay_) d.reset();
    wowPhase_ = wowStartPhase_;
    flutterPhase_ = flutterStartPhase_;
  }

  /** Wet-path delay the host can compensate: compressor lookahead plus the oversampler. */
  int latencyFrames() const { return compressor_.latencyFrames() + WebAudioShaper2x::latencyFrames(); }

  const BoostParams& params() const { return params_; }

  /** Load a full parameter set. `snap` jumps to it; otherwise the gains glide over about 30 ms. */
  void apply(const BoostParams& p, bool snap = false) {
    params_ = p;
    const auto c = compressorSettings(p);
    compressor_.setParameters(static_cast<float>(c.threshold), static_cast<float>(c.knee), static_cast<float>(c.ratio), static_cast<float>(c.attack), static_cast<float>(c.release));
    curve_ = shaperCurve(p);
    const auto w = wowSettings(p);
    const auto io = ioGains(p);
    wowHz_ = w.wowHz;
    flutterHz_ = w.flutterHz;
    target_ = {io.pre, io.post, w.wet, 1.0 - w.wet, w.wowDepth, w.flutterDepth, w.base, lowpassHz(p)};
    setMixTarget();
    if (snap) {
      now_ = target_;
      mixNow_ = mixTarget_;
      for (auto& f : lowpass_) f.set(now_.lowpass, sampleRate_);
    }
  }

  /** Effect in or out. Ramped, so it never clicks. */
  void setOn(bool on, bool snap = false) {
    on_ = on;
    setMixTarget();
    if (snap) mixNow_ = mixTarget_;
  }

  bool on() const { return on_; }

  /** Where the two LFOs start, in cycles. Only the measurement harness needs this. */
  void setLfoStartPhase(double wowCycles, double flutterCycles) {
    wowStartPhase_ = wowCycles;
    flutterStartPhase_ = flutterCycles;
    wowPhase_ = wowCycles;
    flutterPhase_ = flutterCycles;
  }

  /** In-place stereo processing; any block size. */
  void process(float* left, float* right, int frames) {
    while (frames > 0) {
      const int n = std::min(frames, kChunk);
      processChunk(left, right, n);
      left += n;
      right += n;
      frames -= n;
    }
  }

 private:
  static constexpr int kChunk = 32;
  struct Controls { double pre, post, wowWet, wowDry, wowDepth, flutterDepth, base, lowpass; };

  void setMixTarget() { mixTarget_ = on_ ? clampd(params_.mix, 0, 100) / 100 : 0.0; }

  static double glide(double now, double target, double k) { return now + (target - now) * k; }

  void processChunk(float* left, float* right, int n) {
    float* io[2] = {left, right};
    std::array<std::array<float, kChunk>, 2> dry{};
    std::array<std::array<float, kChunk>, 2> wet{};

    // pre gain
    for (int i = 0; i < n; ++i) {
      now_.pre = glide(now_.pre, target_.pre, smoothing_);
      for (int ch = 0; ch < 2; ++ch) {
        dry[ch][i] = io[ch][i];
        wet[ch][i] = static_cast<float>(io[ch][i] * now_.pre);
      }
    }

    compressor_.process(wet[0].data(), wet[1].data(), n);

    // The filter follows its cutoff once per chunk.
    now_.lowpass = glide(now_.lowpass, target_.lowpass, 1.0 - std::pow(1.0 - smoothing_, n));
    for (auto& f : lowpass_) f.set(now_.lowpass, sampleRate_);

    const double twoPi = 6.283185307179586476925;
    for (int i = 0; i < n; ++i) {
      now_.post = glide(now_.post, target_.post, smoothing_);
      now_.wowWet = glide(now_.wowWet, target_.wowWet, smoothing_);
      now_.wowDry = glide(now_.wowDry, target_.wowDry, smoothing_);
      now_.wowDepth = glide(now_.wowDepth, target_.wowDepth, smoothing_);
      now_.flutterDepth = glide(now_.flutterDepth, target_.flutterDepth, smoothing_);
      now_.base = glide(now_.base, target_.base, smoothing_);
      mixNow_ = glide(mixNow_, mixTarget_, smoothing_);

      // wow: a sine at the platter's rotation rate; flutter: a triangle at 6.5 Hz
      const float wowLfo = static_cast<float>(std::sin(twoPi * wowPhase_));
      const float flutterLfo = static_cast<float>((2.0 / 3.14159265358979323846) * std::asin(std::sin(twoPi * flutterPhase_)));
      wowPhase_ += wowHz_ / sampleRate_;
      flutterPhase_ += flutterHz_ / sampleRate_;
      if (wowPhase_ >= 1.0) wowPhase_ -= 1.0;
      if (flutterPhase_ >= 1.0) flutterPhase_ -= 1.0;
      // Summed in the browser's order: the two LFO signals first, then the base time.
      float delayTime = static_cast<float>(now_.base) + (wowLfo * static_cast<float>(now_.wowDepth) + flutterLfo * static_cast<float>(now_.flutterDepth));
      if (delayTime < 0.0f) delayTime = 0.0f;
      if (delayTime > 0.05f) delayTime = 0.05f;

      for (int ch = 0; ch < 2; ++ch) {
        float x = shaper_[ch].process(wet[ch][i], curve_);
        x = lowpass_[ch].process(x);
        const float delayed = delay_[ch].process(x, delayTime);
        x = x * static_cast<float>(now_.wowDry) + delayed * static_cast<float>(now_.wowWet);
        x *= static_cast<float>(now_.post);
        io[ch][i] = dry[ch][i] * static_cast<float>(1.0 - mixNow_) + x * static_cast<float>(mixNow_);
      }
    }
  }

  double sampleRate_ = 44100.0;
  double smoothing_ = 1.0;
  BoostParams params_{};
  bool on_ = true;
  Controls target_{1, 1, 0, 1, 0, 0, 0.008, 18000};
  Controls now_{1, 1, 0, 1, 0, 0, 0.008, 18000};
  double mixTarget_ = 1.0, mixNow_ = 1.0;
  double wowHz_ = 0.555, flutterHz_ = 6.5;
  double wowPhase_ = 0, flutterPhase_ = 0, wowStartPhase_ = 0, flutterStartPhase_ = 0;

  WebAudioCompressor compressor_;
  std::array<WebAudioShaper2x, 2> shaper_;
  std::array<WebAudioLowpass, 2> lowpass_;
  std::array<WebAudioDelay, 2> delay_;
  std::vector<float> curve_;
};

}  // namespace looplab
