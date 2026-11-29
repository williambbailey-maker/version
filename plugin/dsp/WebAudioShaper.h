// The waveshaper with 2x oversampling that Web Audio's WaveShaperNode runs in
// Chromium (wave_shaper_handler.cc, up_sampler.cc, down_sampler.cc), written
// as a sample-by-sample stream so it gives the same output at any host block
// size. The curve lookup and both half-band filters follow the originals.
//
// Original code:
// Copyright (C) 2010, 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#pragma once

#include <array>
#include <cmath>
#include <vector>

namespace looplab {

/** One channel of curve shaping at twice the sample rate. */
class WebAudioShaper2x {
 public:
  WebAudioShaper2x() {
    makeUpKernel();
    makeDownKernel();
    reset();
  }

  void reset() {
    upHistory_.fill(0.0f);
    downOdd_.fill(0.0f);
    downEven_.fill(0.0f);
    upPos_ = downOddPos_ = downEvenPos_ = 0;
    previousShaped_ = 0.0f;
  }

  /** Frames of delay through the up and down samplers, at the base rate. */
  static constexpr int latencyFrames() { return kUpKernel / 2 + kDownKernel / 2; }

  /** `curve` must outlive the calls; an empty curve passes audio through. */
  float process(float x, const std::vector<float>& curve) {
    if (curve.empty()) return x;

    // ---- up: even samples are the input delayed by half the kernel, odd
    // samples are the input convolved with the half-band kernel.
    upHistory_[upPos_] = x;
    const float even = upHistory_[(upPos_ + kUpKernel - kUpKernel / 2) & (kUpKernel - 1)];
    float odd = 0.0f;
    // history newest-first: h[n], h[n-1], ...; the kernel is symmetric.
    for (int j = 0; j < kUpKernel; ++j) odd += upHistory_[(upPos_ - j + kUpKernel) & (kUpKernel - 1)] * upKernel_[j];
    upPos_ = (upPos_ + 1) & (kUpKernel - 1);

    const float s0 = shape(even, curve);
    const float s1 = shape(odd, curve);

    // ---- down: in the 2x stream u[2n] = s0, u[2n+1] = s1.
    //   out[n] = sum_j oddTaps[n-j] * k[j]  +  0.5 * u[2n - 128]
    // where oddTaps[n] = u[2n - 1], the odd sample of the previous pair.
    downOdd_[downOddPos_] = previousShaped_;
    float acc = 0.0f;
    for (int j = 0; j < kDownKernel; ++j) acc += downOdd_[(downOddPos_ - j + kDownKernel) & (kDownKernel - 1)] * downKernel_[j];
    downOddPos_ = (downOddPos_ + 1) & (kDownKernel - 1);

    downEven_[downEvenPos_] = s0;
    const float delayedEven = downEven_[(downEvenPos_ + kEvenDelay - kEvenLag) & (kEvenDelay - 1)];
    downEvenPos_ = (downEvenPos_ + 1) & (kEvenDelay - 1);

    previousShaped_ = s1;
    return acc + 0.5f * delayedEven;
  }

 private:
  static constexpr int kUpKernel = 128;
  static constexpr int kDownKernel = 128;  // the "reduced" kernel of a 256-tap half-band filter
  static constexpr int kEvenDelay = 128;   // ring size for the even path
  static constexpr int kEvenLag = 64;      // the even path is delayed by 64 output frames

  /** The node's curve lookup: linear interpolation, clamped at both ends. */
  static float shape(float input, const std::vector<float>& curve) {
    const float last = static_cast<float>(curve.size() - 1);
    float v = (input + 1.0f) * (0.5f * last);
    if (v < 0.0f) v = 0.0f;
    if (v > last) v = last;
    const int i1 = static_cast<int>(v);
    const int i2 = i1 + 1 > static_cast<int>(curve.size() - 1) ? i1 : i1 + 1;
    const float f = v - static_cast<float>(i1);
    return curve[static_cast<size_t>(i1)] + f * (curve[static_cast<size_t>(i2)] - curve[static_cast<size_t>(i1)]);
  }

  void makeUpKernel() {
    const double alpha = 0.16, a0 = 0.5 * (1.0 - alpha), a1 = 0.5, a2 = 0.5 * alpha;
    const int n = kUpKernel, half = n / 2;
    const double offset = -0.5, pi = 3.14159265358979323846;
    for (int i = 0; i < n; ++i) {
      const double s = pi * (i - half - offset);
      const double sinc = s == 0.0 ? 1.0 : std::sin(s) / s;
      const double x = (i - offset) / n;
      const double window = a0 - a1 * std::cos(2.0 * pi * x) + a2 * std::cos(2.0 * pi * 2.0 * x);
      upKernel_[static_cast<size_t>(i)] = static_cast<float>(sinc * window);
    }
  }

  void makeDownKernel() {
    const double alpha = 0.16, a0 = 0.5 * (1.0 - alpha), a1 = 0.5, a2 = 0.5 * alpha;
    const int n = 256, half = n / 2;
    const double scale = 0.5, pi = 3.14159265358979323846;
    for (int i = 1; i < n; i += 2) {
      const double s = scale * pi * (i - half);
      double sinc = s == 0.0 ? 1.0 : std::sin(s) / s;
      sinc *= scale;
      const double x = static_cast<double>(i) / n;
      const double window = a0 - a1 * std::cos(2.0 * pi * x) + a2 * std::cos(2.0 * pi * 2.0 * x);
      downKernel_[static_cast<size_t>((i - 1) / 2)] = static_cast<float>(sinc * window);
    }
  }

  std::array<float, kUpKernel> upKernel_{};
  std::array<float, kDownKernel> downKernel_{};
  std::array<float, kUpKernel> upHistory_{};
  std::array<float, kDownKernel> downOdd_{};
  std::array<float, kEvenDelay> downEven_{};
  int upPos_ = 0, downOddPos_ = 0, downEvenPos_ = 0;
  float previousShaped_ = 0.0f;
};

}  // namespace looplab
