// Seesaw: tilt EQ with a movable range, loudness modes, and variable-slope low / high cuts.
#pragma once

#include <atomic>

#include "Core.h"

namespace pp {

class Seesaw {
 public:
  enum { TG, TRL, TRH, TLM, FRL, FRH, FSL, FSH, FRSL, FRSH, FLL, FLH, OUT, kNum };
  static constexpr int kStages = 8;

  static const PluginInfo& info() {
    static const ParamDef p[] = {
        {"tg", "Tilt", "Tilt", kFloat, -18, 18, 0, 0.1, "dB", nullptr, kPrimary},
        {"trl", "Range Low", "Tilt", kFloat, 10, 10000, 20, 0, "Hz", nullptr, kLog},
        {"trh", "Range High", "Tilt", kFloat, 130, 24000, 20000, 0, "Hz", nullptr, kLog},
        {"tlm", "Loudness", "Tilt", kChoice, 0, 3, 0, 1, "", "Auto|Standard|Treble|Bass", 0},
        {"frl", "Low Cut", "Filters", kFloat, 4, 1000, 4, 0, "Hz", nullptr, kLog | kPrimary},
        {"frh", "High Cut", "Filters", kFloat, 1800, 24000, 24000, 0, "Hz", nullptr, kLog | kPrimary},
        {"fsl", "Low Slope", "Filters", kFloat, 6, 48, 12, 0.1, "dB/oct", nullptr, 0},
        {"fsh", "High Slope", "Filters", kFloat, 6, 48, 12, 0.1, "dB/oct", nullptr, 0},
        {"frsl", "Low Resonance", "Filters", kFloat, 0, 12, 0, 0.1, "dB", nullptr, 0},
        {"frsh", "High Resonance", "Filters", kFloat, 0, 12, 0, 0.1, "dB", nullptr, 0},
        {"fll", "Listen Low", "Filters", kBool, 0, 1, 0, 1, "", nullptr, 0},
        {"flh", "Listen High", "Filters", kBool, 0, 1, 0, 1, "", nullptr, 0},
        {"out", "Output", "Output", kFloat, -24, 24, 0, 0.1, "dB", nullptr, 0},
    };
    static const Preset presets[] = {
        {"Default", ""},
        {"Lift", "tg=6"},
        {"Shade", "tg=-6"},
        {"Low Blanket", "tg=-6&trh=500"},
        {"Top Shelf", "tg=7.5&trl=10000&trh=24000"},
        {"Floor Weight", "tg=-6&trl=50&trh=130"},
        {"White to Pink", "tg=-16.5&trl=10&trh=24000"},
        {"Rumble Guard", "frl=30&fsl=24"},
        {"Telephone", "frl=300&fsl=24&frh=3400&fsh=24&frsl=3"},
    };
    static const PluginInfo i = {"Tilt EQ", p, kNum, presets, static_cast<int>(sizeof presets / sizeof presets[0]), false, nullptr, 0};
    return i;
  }

  void prepare(double sampleRate) {
    sr_ = sampleRate;
    const double cr = sr_ / kControlInterval;
    for (auto& s : sm_) s.setTime(cr, 20.0);
    sm_[kOffset].setTime(cr, 40.0);
  }

  void reset() {
    for (auto& ch : tiltState_)
      for (auto& s : ch) s.reset();
    lowCut_.reset();
    highCut_.reset();
    phase_ = 0;
    snap_ = true;
  }

  void setParams(const double* v) { std::memcpy(v_, v, sizeof v_); }
  void topologyChanged() {}
  int latency() const { return 0; }
  float meter() const { return 0; }

  void process(double* l, double* r, const double*, const double*, int n, const HostInfo&) {
    double* io[2] = {l, r};
    int i = 0;
    while (i < n) {
      if (phase_ == 0) control();
      const int m = std::min(n - i, kControlInterval - phase_);
      for (int ch = 0; ch < 2; ++ch) {
        double* x = io[ch] + i;
        for (int k = 0; k < m; ++k) {
          double y = x[k];
          if (tiltOn_)
            for (int s = 0; s < kStages; ++s) y = tiltState_[ch][s].tick(tilt_[s], y);
          y *= tiltGain_;
          if (lowOn_) {
            const double f = lowCut_.tick(ch, y);
            y = f + listenLow_ * (y - 2 * f);  // listen: what the cut removes
          } else {
            y *= 1.0 - listenLow_;
          }
          if (highOn_) {
            const double f = highCut_.tick(ch, y);
            y = f + listenHigh_ * (y - 2 * f);
          } else {
            y *= 1.0 - listenHigh_;
          }
          x[k] = y * outGain_;
        }
      }
      i += m;
      phase_ = (phase_ + m) % kControlInterval;
    }
  }

  /** The tilt's gain in dB at a frequency, from the current settings (analog prototype). For tests and display. */
  double tiltDbAt(double f) const {
    double db = 0;
    for (int s = 0; s < kStages; ++s) {
      const double q = (f / stageF_[s]) * (f / stageF_[s]);
      db += 10.0 * std::log10((stageA_ * q + 1.0) / (q / stageA_ + 1.0));
    }
    return db + offsetDb_;
  }

 private:
  enum { kTg, kTrl, kTrh, kFrl, kFrh, kFsl, kFsh, kFrsl, kFrsh, kOut, kOffset, kLl, kLh, kSm };

  void control() {
    const double t[kSm] = {v_[TG], std::log(v_[TRL]), std::log(v_[TRH]), std::log(v_[FRL]), std::log(v_[FRH]), v_[FSL], v_[FSH], v_[FRSL], v_[FRSH], v_[OUT], 0, v_[FLL], v_[FLH]};
    bool tiltMoved = false, lowMoved = false, highMoved = false;
    for (int i = 0; i < kSm; ++i) {
      if (i == kOffset) continue;
      bool moved;
      if (snap_) {
        sm_[i].snap(t[i]);
        moved = true;
      } else {
        moved = sm_[i].step(t[i]);
      }
      if (!moved) continue;
      if (i == kTg || i == kTrl || i == kTrh) tiltMoved = true;
      if (i == kFrl || i == kFsl || i == kFrsl) lowMoved = true;
      if (i == kFrh || i == kFsh || i == kFrsh) highMoved = true;
    }
    const int mode = static_cast<int>(v_[TLM]);
    if (tiltMoved || mode != mode_ || snap_) {
      mode_ = mode;
      designTilt();
    }
    // The loudness offset glides on its own, so changing mode never jumps.
    if (snap_)
      sm_[kOffset].snap(offsetTarget_);
    else
      sm_[kOffset].step(offsetTarget_);
    offsetDb_ = sm_[kOffset].y;
    tiltGain_ = dbToLin(offsetDb_);

    if (lowMoved) {
      const double f = std::exp(sm_[kFrl].y);
      lowOn_ = f > 4.05;  // the bottom of the range is "off"
      if (lowOn_) lowCut_.design(sm_[kFsl].y, f, sm_[kFrsl].y, true, sr_);
    }
    if (highMoved) {
      const double f = std::exp(sm_[kFrh].y);
      highOn_ = f < 23950.0 && f < 0.49 * sr_;  // the top of the range is "off"
      if (highOn_) highCut_.design(sm_[kFsh].y, f, sm_[kFrsh].y, false, sr_);
    }
    listenLow_ = sm_[kLl].y;
    listenHigh_ = sm_[kLh].y;
    outGain_ = dbToLin(sm_[kOut].y);
    snap_ = false;
  }

  void designTilt() {
    const double tg = sm_[kTg].y;
    double lo = std::exp(sm_[kTrl].y), hi = std::exp(sm_[kTrh].y);
    if (hi < lo) std::swap(lo, hi);
    hi = std::max(hi, lo * 1.01);
    tiltOn_ = std::abs(tg) > 1e-5;
    // Bass sits at 0 dB and treble at 2*tg before the offset: eight gentle first-order steps,
    // log-spaced across the range, add up to a near-straight line in dB per octave.
    const double perStage = 2.0 * tg / kStages;
    stageA_ = std::pow(10.0, perStage / 20.0);
    for (int s = 0; s < kStages; ++s) {
      stageF_[s] = lo * std::pow(hi / lo, (s + 0.5) / kStages);
      tilt_[s] = shelf1(stageF_[s], perStage, sr_);
    }
    switch (mode_) {
      case 1: offsetTarget_ = -tg; break;        // Standard: equal and opposite
      case 2: offsetTarget_ = 0; break;          // Treble: bass stays put
      case 3: offsetTarget_ = -2.0 * tg; break;  // Bass: treble stays put
      default: offsetTarget_ = tiltOn_ ? autoOffset() : 0; break;
    }
  }

  /** Gain that keeps the loudness of pink noise unchanged, with a rough K-weighting. */
  double autoOffset() const {
    double num = 0, den = 0;
    const int points = 24;
    for (int i = 0; i < points; ++i) {
      const double f = 30.0 * std::pow(16000.0 / 30.0, i / (points - 1.0));
      // K-weighting, approximately: +4 dB shelf above ~1.5 kHz, roll-off below ~60 Hz.
      const double hs = (f / 1500.0) * (f / 1500.0);
      const double shelf = (2.5 * hs + 1.0) / (hs + 1.0);
      const double hp = (f / 60.0) * (f / 60.0);
      const double w = shelf * hp / (hp + 1.0);
      double h2 = 1.0;
      for (int s = 0; s < kStages; ++s) {
        const double q = (f / stageF_[s]) * (f / stageF_[s]);
        h2 *= (stageA_ * q + 1.0) / (q / stageA_ + 1.0);
      }
      num += w * h2;
      den += w;
    }
    return -10.0 * std::log10(num / den);
  }

  double sr_ = 48000;
  double v_[kNum] = {};
  Smooth sm_[kSm];
  int phase_ = 0, mode_ = -1;
  bool snap_ = true, tiltOn_ = false, lowOn_ = false, highOn_ = false;
  BiCoef tilt_[kStages];
  BiState tiltState_[2][kStages];
  double stageF_[kStages] = {100, 200, 400, 800, 1600, 3200, 6400, 12800};
  double stageA_ = 1, offsetTarget_ = 0, offsetDb_ = 0, tiltGain_ = 1, outGain_ = 1;
  double listenLow_ = 0, listenHigh_ = 0;
  VarSlope lowCut_, highCut_;
};

}  // namespace pp
