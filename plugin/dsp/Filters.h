// The lowpass and the modulated delay line as Web Audio's BiquadFilterNode
// and DelayNode compute them in Chromium (platform/audio/biquad.cc and
// delay.cc), reduced to what the Loop Lab effect uses.
#pragma once

#include <cmath>
#include <vector>

namespace looplab {

/** BiquadFilterNode, type "lowpass", with Q given in decibels as the node defines it. */
class WebAudioLowpass {
 public:
  void reset() { x1_ = x2_ = y1_ = y2_ = 0.0; }

  /** `hz` cutoff, `qDb` resonance in dB (the node's default is 1). */
  void set(double hz, double sampleRate, double qDb = 1.0) {
    double cutoff = hz / (sampleRate / 2.0);
    if (cutoff < 0.0) cutoff = 0.0;
    if (cutoff > 1.0) cutoff = 1.0;
    if (cutoff == 1.0) {
      b0_ = 1; b1_ = b2_ = a1_ = a2_ = 0;
    } else if (cutoff > 0.0) {
      const double resonance = std::pow(10.0, qDb / 20.0);
      const double theta = 3.14159265358979323846 * cutoff;
      const double alpha = std::sin(theta) / (2.0 * resonance);
      const double cosw = std::cos(theta);
      const double beta = (1.0 - cosw) / 2.0;
      const double a0 = 1.0 + alpha;
      b0_ = beta / a0; b1_ = 2.0 * beta / a0; b2_ = beta / a0;
      a1_ = -2.0 * cosw / a0; a2_ = (1.0 - alpha) / a0;
    } else {
      b0_ = b1_ = b2_ = a1_ = a2_ = 0;
    }
  }

  float process(float in) {
    const double x = in;
    const double y = b0_ * x + b1_ * x1_ + b2_ * x2_ - a1_ * y1_ - a2_ * y2_;
    x2_ = x1_; x1_ = x; y2_ = y1_; y1_ = y;
    return static_cast<float>(y);
  }

 private:
  double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
  double x1_ = 0, x2_ = 0, y1_ = 0, y2_ = 0;
};

/** DelayNode with an audio-rate delay time: linear interpolation between samples. */
class WebAudioDelay {
 public:
  void prepare(double maxSeconds, float sampleRate) {
    sampleRate_ = sampleRate;
    buffer_.assign(static_cast<size_t>(128 + std::ceil(maxSeconds * sampleRate)), 0.0f);
    write_ = 0;
  }

  void reset() {
    std::fill(buffer_.begin(), buffer_.end(), 0.0f);
    write_ = 0;
  }

  /**
   * The browser works the read position out in single precision (its
   * vectorised path), and that rounding is audible in a null test, so the
   * same arithmetic is used here.
   */
  float process(float in, float delaySeconds) {
    const int length = static_cast<int>(buffer_.size());
    const float lengthF = static_cast<float>(length);
    buffer_[static_cast<size_t>(write_)] = in;
    const float desiredFrames = std::fmax(delaySeconds, 0.0f) * sampleRate_;
    float readPosition = static_cast<float>(write_) + (lengthF - desiredFrames);
    if (readPosition >= lengthF) readPosition -= lengthF;
    int i1 = static_cast<int>(readPosition);
    if (i1 >= length) i1 -= length;
    int i2 = i1 + 1;
    if (i2 >= length) i2 -= length;
    const float f = readPosition - static_cast<float>(i1);
    const float s1 = buffer_[static_cast<size_t>(i1)], s2 = buffer_[static_cast<size_t>(i2)];
    if (++write_ >= length) write_ -= length;
    return s1 + f * (s2 - s1);
  }

 private:
  std::vector<float> buffer_{std::vector<float>(2400, 0.0f)};
  int write_ = 0;
  float sampleRate_ = 44100.0f;
};

}  // namespace looplab
