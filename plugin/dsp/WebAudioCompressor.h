// A port of the dynamics compressor that Web Audio's DynamicsCompressorNode
// runs in Chromium (third_party/blink/renderer/platform/audio/
// dynamics_compressor.cc), so the plugin compresses exactly as Loop Lab does
// in the browser. Kept deliberately close to the original, single-precision
// state included; only the buffer plumbing is different.
//
// Original code:
// Copyright (C) 2011 Google Inc. All rights reserved.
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

#include <algorithm>
#include <array>
#include <cmath>

namespace looplab {

class WebAudioCompressor {
 public:
  explicit WebAudioCompressor(float sampleRate = 44100.0f) { prepare(sampleRate); }

  void prepare(float sampleRate) {
    sampleRate_ = sampleRate;
    dbThreshold_ = ratio_ = dbKnee_ = kUninitialized;
    lastPreDelayFrames_ = kDefaultPreDelayFrames;
    reset();
  }

  void reset() {
    detectorAverage_ = 0;
    compressorGain_ = 1;
    for (auto& b : preDelay_) b.fill(0.0f);
    preDelayReadIndex_ = 0;
    preDelayWriteIndex_ = kDefaultPreDelayFrames;
    dbMaxAttackCompressionDiff_ = -1;
    division_ = 0;
    envelopeRate_ = 0;
    scaledDesiredGain_ = 0;
    // The pre-delay itself is set on the first process() call, as in the browser.
  }

  /** dB, dB, n:1, seconds, seconds: the node's own parameters. */
  void setParameters(float thresholdDb, float kneeDb, float ratio, float attackSec, float releaseSec) {
    paramThreshold_ = thresholdDb;
    paramKnee_ = kneeDb;
    paramRatio_ = ratio;
    paramAttack_ = attackSec;
    paramRelease_ = releaseSec;
  }

  /** Lookahead in frames at the current sample rate. */
  int latencyFrames() const { return static_cast<int>(static_cast<unsigned>(kPreDelay * sampleRate_)); }

  /** In-place stereo processing. The detector is linked: it follows the louder channel. */
  void process(float* left, float* right, int frames) {
    const float k = updateStaticCurveParameters(paramThreshold_, paramKnee_, paramRatio_);
    const float linearPostGain = std::pow(1.0f / saturate(1.0f, k), 0.6f);
    const float attackFrames = std::max(0.001f, paramAttack_) * sampleRate_;
    const float releaseFrames = sampleRate_ * paramRelease_;
    const float satReleaseFrames = kSatReleaseTime * sampleRate_;

    const float a = releaseFrames * kA();
    const float b = releaseFrames * kB();
    const float c = releaseFrames * kC();
    const float d = releaseFrames * kD();
    const float e = releaseFrames * kE();

    setPreDelayTime(kPreDelay);

    for (int i = 0; i < frames; ++i) {
      // The envelope rate is worked out once per 32 frames, as in the browser.
      if (division_ == 0) {
        detectorAverage_ = ensureFinite(detectorAverage_, 1);
        const float desiredGain = detectorAverage_;
        scaledDesiredGain_ = std::asin(desiredGain) / kPiOverTwo;
        const bool isReleasing = scaledDesiredGain_ > compressorGain_;

        float dbCompressionDiff = 0.0f;
        if (scaledDesiredGain_ == 0) dbCompressionDiff = isReleasing ? -1.0f : 1.0f;
        else dbCompressionDiff = linearToDb(compressorGain_ / scaledDesiredGain_);

        if (isReleasing) {
          dbMaxAttackCompressionDiff_ = -1;
          dbCompressionDiff = ensureFinite(dbCompressionDiff, -1);
          float x = std::clamp(dbCompressionDiff, -12.0f, 0.0f);
          x = 0.25f * (x + 12);
          const float x2 = x * x, x3 = x2 * x, x4 = x2 * x2;
          const float calcReleaseFrames = a + b * x + c * x2 + d * x3 + e * x4;
          const float dbPerFrame = 5.0f / calcReleaseFrames;
          envelopeRate_ = dbToLinear(dbPerFrame);
        } else {
          dbCompressionDiff = ensureFinite(dbCompressionDiff, 1);
          if (dbMaxAttackCompressionDiff_ == -1 || dbMaxAttackCompressionDiff_ < dbCompressionDiff) dbMaxAttackCompressionDiff_ = dbCompressionDiff;
          const float dbEffAttenDiff = std::max(0.5f, dbMaxAttackCompressionDiff_);
          const float x = 0.25f / dbEffAttenDiff;
          envelopeRate_ = 1 - std::pow(x, 1 / attackFrames);
        }
      }

      const float inL = left[i], inR = right[i];
      preDelay_[0][preDelayWriteIndex_] = inL;
      preDelay_[1][preDelayWriteIndex_] = inR;
      const float absInput = std::max(inL > 0 ? inL : -inL, inR > 0 ? inR : -inR);

      const float shapedInput = saturate(absInput, k);
      const float attenuation = absInput <= 0.0001f ? 1 : shapedInput / absInput;
      const float dbAttenuation = std::max(2.0f, -linearToDb(attenuation));
      const float dbPerFrame = dbAttenuation / satReleaseFrames;
      const float satReleaseRate = dbToLinear(dbPerFrame) - 1;

      const bool isRelease = attenuation > detectorAverage_;
      const float rate = isRelease ? satReleaseRate : 1;
      detectorAverage_ += (attenuation - detectorAverage_) * rate;
      detectorAverage_ = std::min(1.0f, detectorAverage_);
      detectorAverage_ = ensureFinite(detectorAverage_, 1);

      if (envelopeRate_ < 1) {
        compressorGain_ += (scaledDesiredGain_ - compressorGain_) * envelopeRate_;
      } else {
        compressorGain_ *= envelopeRate_;
        compressorGain_ = std::min(1.0f, compressorGain_);
      }

      const float postWarp = static_cast<float>(std::sin(static_cast<double>(kPiOverTwo * compressorGain_)));
      const float totalGain = linearPostGain * postWarp;

      left[i] = preDelay_[0][preDelayReadIndex_] * totalGain;
      right[i] = preDelay_[1][preDelayReadIndex_] * totalGain;

      preDelayReadIndex_ = (preDelayReadIndex_ + 1) & kMaxPreDelayFramesMask;
      preDelayWriteIndex_ = (preDelayWriteIndex_ + 1) & kMaxPreDelayFramesMask;

      if (++division_ == kDivisionFrames) {
        division_ = 0;
        detectorAverage_ = flushDenormal(detectorAverage_);
        compressorGain_ = flushDenormal(compressorGain_);
      }
    }
  }

 private:
  static constexpr float kUninitialized = -1;
  static constexpr float kPreDelay = 0.006f;
  static constexpr float kSatReleaseTime = 0.0025f;
  static constexpr float kPiOverTwo = 1.57079632679489661923f;
  static constexpr int kMaxPreDelayFrames = 1024;
  static constexpr int kMaxPreDelayFramesMask = kMaxPreDelayFrames - 1;
  static constexpr int kDefaultPreDelayFrames = 256;
  static constexpr int kDivisionFrames = 32;

  static constexpr float kZ1 = 0.09f, kZ2 = 0.16f, kZ3 = 0.42f, kZ4 = 0.98f;
  static constexpr float kA() { return 0.9999999999999998f * kZ1 + 1.8432219684323923e-16f * kZ2 - 1.9373394351676423e-16f * kZ3 + 8.824516011816245e-18f * kZ4; }
  static constexpr float kB() { return -1.5788320352845888f * kZ1 + 2.3305837032074286f * kZ2 - 0.9141194204840429f * kZ3 + 0.1623677525612032f * kZ4; }
  static constexpr float kC() { return 0.5334142869106424f * kZ1 - 1.272736789213631f * kZ2 + 0.9258856042207512f * kZ3 - 0.18656310191776226f * kZ4; }
  static constexpr float kD() { return 0.08783463138207234f * kZ1 - 0.1694162967925622f * kZ2 + 0.08588057951595272f * kZ3 - 0.00429891410546283f * kZ4; }
  static constexpr float kE() { return -0.042416883008123074f * kZ1 + 0.1115693827987602f * kZ2 - 0.09764676325265872f * kZ3 + 0.028494263462021576f * kZ4; }

  static float linearToDb(float linear) { return 20 * std::log10(linear); }
  static float dbToLinear(float db) { return std::pow(10.0f, 0.05f * db); }
  static float ensureFinite(float x, float fallback) { return std::isfinite(x) ? x : fallback; }
  static float flushDenormal(float x) { return std::fabs(x) < 1.17549435e-38f ? 0.0f : x; }

  void setPreDelayTime(float seconds) {
    unsigned frames = static_cast<unsigned>(seconds * sampleRate_);
    if (frames > kMaxPreDelayFrames - 1) frames = kMaxPreDelayFrames - 1;
    if (lastPreDelayFrames_ != frames) {
      lastPreDelayFrames_ = frames;
      for (auto& b : preDelay_) b.fill(0.0f);
      preDelayReadIndex_ = 0;
      preDelayWriteIndex_ = static_cast<int>(frames);
    }
  }

  float kneeCurve(float x, float k) const {
    if (x < linearThreshold_) return x;
    return linearThreshold_ + (1 - static_cast<float>(std::exp(static_cast<double>(-k * (x - linearThreshold_))))) / k;
  }

  float saturate(float x, float k) const {
    if (x < kneeThreshold_) return kneeCurve(x, k);
    const float dbX = linearToDb(x);
    const float dbY = dbYKneeThreshold_ + slope_ * (dbX - dbKneeThreshold_);
    return dbToLinear(dbY);
  }

  float kAtSlope(float desiredSlope) const {
    const float dbX = dbThreshold_ + dbKnee_;
    const float x = dbToLinear(dbX);
    float x2 = 1, dbX2 = 0;
    if (!(x < linearThreshold_)) {
      x2 = static_cast<float>(x * 1.001);
      dbX2 = linearToDb(x2);
    }
    float minK = 0.1f, maxK = 10000, k = 5, slope = 1;
    for (int i = 0; i < 15; ++i) {
      if (!(x < linearThreshold_)) {
        const float dbY = linearToDb(kneeCurve(x, k));
        const float dbY2 = linearToDb(kneeCurve(x2, k));
        slope = (dbY2 - dbY) / (dbX2 - dbX);
      }
      if (slope < desiredSlope) maxK = k;
      else minK = k;
      k = std::sqrt(minK * maxK);
    }
    return k;
  }

  float updateStaticCurveParameters(float dbThreshold, float dbKnee, float ratio) {
    if (dbThreshold != dbThreshold_ || dbKnee != dbKnee_ || ratio != ratio_) {
      dbThreshold_ = dbThreshold;
      linearThreshold_ = dbToLinear(dbThreshold);
      dbKnee_ = dbKnee;
      ratio_ = ratio;
      slope_ = 1 / ratio_;
      const float k = kAtSlope(1 / ratio_);
      dbKneeThreshold_ = dbThreshold + dbKnee;
      kneeThreshold_ = dbToLinear(dbKneeThreshold_);
      dbYKneeThreshold_ = linearToDb(kneeCurve(kneeThreshold_, k));
      knee_ = k;
    }
    return knee_;
  }

  float sampleRate_ = 44100.0f;
  float paramThreshold_ = -24, paramKnee_ = 30, paramRatio_ = 12, paramAttack_ = 0.003f, paramRelease_ = 0.25f;

  float ratio_ = kUninitialized, slope_ = kUninitialized, linearThreshold_ = kUninitialized, dbThreshold_ = kUninitialized;
  float dbKnee_ = kUninitialized, kneeThreshold_ = kUninitialized, dbKneeThreshold_ = kUninitialized, dbYKneeThreshold_ = kUninitialized, knee_ = kUninitialized;

  float detectorAverage_ = 0, compressorGain_ = 1, dbMaxAttackCompressionDiff_ = -1;
  float envelopeRate_ = 0, scaledDesiredGain_ = 0;
  int division_ = 0;

  std::array<std::array<float, kMaxPreDelayFrames>, 2> preDelay_{};
  unsigned lastPreDelayFrames_ = kDefaultPreDelayFrames;
  int preDelayReadIndex_ = 0, preDelayWriteIndex_ = kDefaultPreDelayFrames;
};

}  // namespace looplab
