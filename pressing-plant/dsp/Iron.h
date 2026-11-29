// Iron: a coloured limiter / compressor. Frequency-dependent detector ("warmth"), transformer-style
// saturation before and after the gain cell ("color"), closed-form auto gain, stereo or mid/side linking.
#pragma once

#include <atomic>

#include "Core.h"

namespace pp {

/** Transformer-style stage: bass is pushed into an odd soft saturator, then restored. Flat when not driven. */
struct Transformer {
  BiCoef pre, post;
  BiState ps[2], qs[2];
  void prepare(double sr, double bassDb) {
    pre = shelf1(110.0, -bassDb, sr);  // shelf1 is 0 dB at DC ... so a negative top gain = relative bass lift
    post = shelf1(110.0, bassDb, sr);
    bassLift_ = dbToLin(bassDb);
  }
  void reset() {
    for (int i = 0; i < 2; ++i) {
      ps[i].reset();
      qs[i].reset();
    }
  }
  /** drive: gain into the curve. amount: 0 = clean, 1 = modelled; above 1 the core is driven harder
      (up to 2.5x at 2) rather than extrapolated, so it always stays a saturator. */
  inline double tick(int ch, double x, double drive, double amount) {
    const double d = drive * (amount > 1.0 ? 1.0 + 1.5 * (amount - 1.0) : 1.0);
    const double u = ps[ch].tick(pre, x) * bassLift_ * d;
    const double v = u / std::sqrt(1.0 + u * u);
    const double y = qs[ch].tick(post, v / (d * bassLift_));
    return x + std::min(amount, 1.0) * (y - x);
  }
  double bassLift_ = 1;
};

class Iron {
 public:
  enum { TH, RT, CO, WM, CAT, CRE, OUT, AUTO, MIX, SCL, SCS, SCT, SCF, LM, LSG, LA, kNum };

  static const PluginInfo& info() {
    static const ParamDef p[] = {
        {"th", "Threshold", "Limiter", kFloat, -36, 0, 0, 0.1, "dB", nullptr, kPrimary},
        {"rt", "Ratio", "Limiter", kChoice, 0, 3, 3, 1, "", "2:1|4:1|8:1|20:1", 0},
        {"co", "Color", "Limiter", kFloat, 0, 200, 100, 1, "%", nullptr, kPrimary},
        {"wm", "Warmth", "Limiter", kFloat, -100, 100, 0, 1, "%", nullptr, kPrimary},
        {"cat", "Attack", "Time", kFloat, 0.125, 8, 1, 0, "x", nullptr, kLog},
        {"cre", "Release", "Time", kFloat, 0.125, 8, 1, 0, "x", nullptr, kLog},
        {"out", "Output", "Output", kFloat, -24, 24, 0, 0.1, "dB", nullptr, kPrimary},
        {"auto", "Auto Gain", "Output", kFloat, -20, 0, 0, 0.1, "dB", nullptr, 0},
        {"mix", "Mix", "Output", kFloat, 0, 100, 100, 1, "%", nullptr, kPrimary},
        {"scl", "Listen", "Sidechain", kBool, 0, 1, 0, 1, "", nullptr, 0},
        {"scs", "Source", "Sidechain", kChoice, 0, 1, 0, 1, "", "Internal|External", 0},
        {"sct", "Trim", "Sidechain", kFloat, -12, 12, 0, 0.1, "dB", nullptr, 0},
        {"scf", "High Pass", "Sidechain", kFloat, 20, 500, 20, 0, "Hz", nullptr, kLog},
        {"lm", "Link Mode", "Link", kChoice, 0, 1, 0, 1, "", "Left/Right|Mid/Side", kTopology},
        {"lsg", "Side Gain", "Link", kFloat, -18, 6, 6, 0.1, "dB", nullptr, 0},
        {"la", "Link Amount", "Link", kFloat, 0, 100, 50, 1, "%", nullptr, 0},
    };
    static const Preset presets[] = {
        {"Default", ""},
        {"Thick Punch", "th=-20&rt=2&wm=100&cat=4&auto=-12&lm=1&la=100&scf=80"},
        {"Core Growl", "th=-20&co=200&wm=100&cat=8&auto=-12&lm=1"},
        {"Peak Tamer", "th=-21&co=0&cat=0.125&cre=1.5&auto=-15"},
        {"Quick Bright", "th=-18&wm=-100&auto=-12"},
        {"Slow Rider", "th=-18&rt=2&wm=100&cre=8&auto=-12"},
        {"Bring Up The Room", "th=-30&wm=-50&cat=0.5&cre=0.5&auto=-12&lm=1&lsg=3&mix=62"},
    };
    static const PluginInfo i = {"Color Limiter", p, kNum, presets, static_cast<int>(sizeof presets / sizeof presets[0]), true, "GR", 24.0};
    return i;
  }

  void prepare(double sampleRate) {
    sr_ = sampleRate;
    const double cr = sr_ / kControlInterval;
    for (auto& s : sm_) s.setTime(cr, 15.0);
    inX_.prepare(sr_, 6.0);
    outX_.prepare(sr_, 4.0);
    split_ = lowpass1(250.0, sr_);
    grSmooth_ = 1.0 - std::exp(-1.0 / (0.0003 * sr_));
    meterDecay_ = std::exp(-1.0 / (0.3 * sr_));
  }

  void reset() {
    inX_.reset();
    outX_.reset();
    for (int c = 0; c < 2; ++c) {
      hp_[c].reset();
      splitState_[c].reset();
      for (auto& e : env_[c]) e.y = 0;
      slow_[c] = 0;
      gr_[c] = 0;
    }
    phase_ = 0;
    snap_ = true;
    meterHold_ = 0;
    meter_.store(0);
  }

  void setParams(const double* v) { std::memcpy(v_, v, sizeof v_); }
  void topologyChanged() {}
  int latency() const { return 0; }
  float meter() const { return meter_.load(std::memory_order_relaxed); }

  void process(double* l, double* r, const double* scl, const double* scr, int n, const HostInfo&) {
    int i = 0;
    while (i < n) {
      if (phase_ == 0) control();
      const int m = std::min(n - i, kControlInterval - phase_);
      for (int k = i; k < i + m; ++k) {
        const double dl = l[k], dr = r[k];
        // detector feed
        double a = dl, b = dr;
        if (external_ && scl) {
          a = scl[k];
          b = scr[k];
        }
        a = hp_[0].tick(hpCoef_, a * scTrim_);
        b = hp_[1].tick(hpCoef_, b * scTrim_);
        if (midSide_) {
          const double mid = 0.5 * (a + b), side = 0.5 * (a - b) * sideGain_;
          a = mid;
          b = side;
        }
        const double g0 = detect(0, a), g1 = detect(1, b);
        const double deepest = std::min(g0, g1);
        const double t0 = g0 + link_ * (deepest - g0), t1 = g1 + link_ * (deepest - g1);
        gr_[0] += grSmooth_ * (t0 - gr_[0]);
        gr_[1] += grSmooth_ * (t1 - gr_[1]);
        const double lin0 = std::exp(gr_[0] * 0.115129254649702), lin1 = std::exp(gr_[1] * 0.115129254649702);  // dB -> linear

        // audio path
        double x0 = inX_.tick(0, dl, drive_ * 0.32, color_), x1 = inX_.tick(1, dr, drive_ * 0.32, color_);
        if (midSide_) {
          const double mid = 0.5 * (x0 + x1) * lin0, side = 0.5 * (x0 - x1) * lin1;
          x0 = mid + side;
          x1 = mid - side;
        } else {
          x0 *= lin0;
          x1 *= lin1;
        }
        x0 = outX_.tick(0, x0, drive_, color_) * makeup_;
        x1 = outX_.tick(1, x1, drive_, color_) * makeup_;
        double y0 = dl + mix_ * (x0 - dl), y1 = dr + mix_ * (x1 - dr);
        if (listen_ > 0) {
          const double sa = midSide_ ? a + b / std::max(sideGain_, 1e-3) : a, sb = midSide_ ? a - b / std::max(sideGain_, 1e-3) : b;
          y0 += listen_ * (sa - y0);
          y1 += listen_ * (sb - y1);
        }
        l[k] = y0 * outGain_;
        r[k] = y1 * outGain_;
        const double red = std::max(0.0, -std::min(gr_[0], gr_[1]));
        meterHold_ = std::max(red, meterHold_ * meterDecay_);
      }
      i += m;
      phase_ = (phase_ + m) % kControlInterval;
    }
    meter_.store(static_cast<float>(meterHold_), std::memory_order_relaxed);
  }

  /** Static makeup in dB: depends on threshold, ratio and the auto reference only, never on the signal. */
  static double autoGainDb(double thresholdDb, double ratio, double autoDb) { return -thresholdDb * (1.0 - 1.0 / ratio) * clampd(1.0 + autoDb / 20.0, 0.0, 1.0); }

 private:
  enum { kTh, kCo, kWm, kOut, kAuto, kMix, kScl, kSct, kLsg, kLa, kSm };

  /** Gain reduction in dB (<= 0) wanted by one detector channel. */
  inline double detect(int c, double x) {
    const double lo = splitState_[c].tick(split_, x), hi = x - lo;
    const double eLo = env_[c][0].tick(lo), eHi = env_[c][1].tick(hi);
    double level = std::sqrt(wLow_ * eLo * eLo + wHigh_ * eHi * eHi);
    // second, slower stage: after sustained limiting the release lengthens (auto-levelling feel)
    slow_[c] += (level > slow_[c] ? slowUp_ : slowDown_) * (level - slow_[c]);
    level = std::max(level, 0.7 * slow_[c]);
    const double db = level > 1e-7 ? 8.685889638065035 * std::log(level) : -140.0;
    const double over = db - thr_;
    const double knee = 6.0;
    double amt;
    if (over <= -knee / 2)
      amt = 0;
    else if (over >= knee / 2)
      amt = over;
    else
      amt = (over + knee / 2) * (over + knee / 2) / (2 * knee);
    return -amt * slopeK_;
  }

  void control() {
    const double t[kSm] = {v_[TH], v_[CO], v_[WM], v_[OUT], v_[AUTO], v_[MIX], v_[SCL], v_[SCT], v_[LSG], v_[LA]};
    for (int i = 0; i < kSm; ++i) {
      if (snap_)
        sm_[i].snap(t[i]);
      else
        sm_[i].step(t[i]);
    }
    static const double ratios[] = {2, 4, 8, 20};
    const double ratio = ratios[static_cast<int>(clampd(v_[RT], 0, 3))];
    // ratio changes glide through the slope, so the switch is click-free
    const double slopeTarget = 1.0 - 1.0 / ratio;
    slopeK_ = snap_ ? slopeTarget : slopeK_ + 0.05 * (slopeTarget - slopeK_);
    const double ratioNow = 1.0 / std::max(1e-3, 1.0 - slopeK_);

    thr_ = sm_[kTh].y;
    color_ = sm_[kCo].y / 100.0;
    // Saturation sets in around the threshold: the lower it is, the harder the cores are driven.
    drive_ = dbToLin(-thr_ - 10.0);  // output core; the input core runs 10 dB cooler
    const double w = sm_[kWm].y / 100.0;
    wLow_ = dbToLin(-9.0 * w) * dbToLin(-9.0 * w);  // warm: the detector hears less bass, so lows stay thick
    wHigh_ = dbToLin(3.0 * w) * dbToLin(3.0 * w);
    const double at = v_[CAT] * std::pow(2.0, 1.2 * w), rl = v_[CRE] * std::pow(2.0, 0.6 * w);
    for (int c = 0; c < 2; ++c) {
      env_[c][0].set(sr_, 3.0 * at, 140.0 * rl);
      env_[c][1].set(sr_, 0.6 * at, 70.0 * rl);
    }
    slowUp_ = 1.0 - std::exp(-1.0 / (0.25 * at * sr_));
    slowDown_ = 1.0 - std::exp(-1.0 / (0.9 * rl * sr_));
    makeup_ = dbToLin(autoGainDb(thr_, ratioNow, sm_[kAuto].y));
    outGain_ = dbToLin(sm_[kOut].y);
    mix_ = sm_[kMix].y / 100.0;
    listen_ = sm_[kScl].y;
    scTrim_ = dbToLin(sm_[kSct].y);
    sideGain_ = dbToLin(sm_[kLsg].y);
    link_ = sm_[kLa].y / 100.0;
    external_ = v_[SCS] > 0.5;
    midSide_ = v_[LM] > 0.5;
    if (snap_ || v_[SCF] != hpF_) {
      hpF_ = v_[SCF];
      hpCoef_ = highpass2(hpF_, 0.7071, sr_);
    }
    snap_ = false;
  }

  double sr_ = 48000;
  double v_[kNum] = {};
  Smooth sm_[kSm];
  int phase_ = 0;
  bool snap_ = true, external_ = false, midSide_ = false;
  Transformer inX_, outX_;
  BiCoef split_, hpCoef_;
  BiState splitState_[2], hp_[2];
  Env env_[2][2];
  double slow_[2] = {0, 0}, gr_[2] = {0, 0};
  double thr_ = 0, slopeK_ = 0.95, color_ = 1, drive_ = 1, wLow_ = 1, wHigh_ = 1, slowUp_ = 0, slowDown_ = 0;
  double makeup_ = 1, outGain_ = 1, mix_ = 1, listen_ = 0, scTrim_ = 1, sideGain_ = 2, link_ = 0.5, hpF_ = -1, grSmooth_ = 1;
  double meterHold_ = 0, meterDecay_ = 0.999;
  std::atomic<float> meter_{0};
};

}  // namespace pp
