// Throw: a dual delay made to be played. Tape-style glide between times, note-grid quantising,
// ping-pong routing, tape and a filter inside the feedback loop, spring reverb, binaural panning,
// and momentary performance switches. No latency.
#pragma once

#include <atomic>
#include <vector>

#include "Core.h"

namespace pp {

class Throw {
 public:
  enum {
    AOO, BOO, AT, BT, AQ, BQ,
    AQ0, AQ1, AQ2, AQ3, AQ4, AQ5, AQ6, AQ7, AQ8, AQ9,
    BQ0, BQ1, BQ2, BQ3, BQ4, BQ5, BQ6, BQ7, BQ8, BQ9,
    PONG, ABTS, TMO, TBPM, TMS, TMULD, TMULC, TMULM,
    SA, FB, OG, MIX, KALL, KFB, HOLD, SHOLD,
    TAPEOO, TAPE, TAPELF, TAPEW, TAPEWS, FOO, FA, FF,
    DRYP, PANL, AIM, BIM, APAN, BPAN, AOG, BOG, PANBI, PANSP,
    GOO, GT, GMO, SPOO, SPAD, SPD, SPDM, kNum
  };
  static constexpr double kMaxDelay = 8.0, kMinDelay = 0.003;

  static const PluginInfo& info() {
#define PP_Q(k, n, sec) {k, n, sec, kBool, 0, 1, 0, 1, "", nullptr, 0}
    static const ParamDef p[] = {
        {"aoo", "A On", "Delay A", kBool, 0, 1, 1, 1, "", nullptr, 0},
        {"boo", "B On", "Delay B", kBool, 0, 1, 1, 1, "", nullptr, 0},
        {"at", "A Time", "Delay A", kFloat, 0, 1000, 900, 0.1, "", nullptr, kPrimary},
        {"bt", "B Time", "Delay B", kFloat, 0, 1000, 500, 0.1, "", nullptr, kPrimary},
        {"aq", "A Quantize", "Delay A", kFloat, 0, 100, 100, 1, "%", nullptr, 0},
        {"bq", "B Quantize", "Delay B", kFloat, 0, 100, 100, 1, "%", nullptr, 0},
        PP_Q("aq32", "1/32", "Delay A"), PP_Q("aqt16", "1/16T", "Delay A"), PP_Q("aqd32", "1/32D", "Delay A"), PP_Q("aq16", "1/16", "Delay A"),
        PP_Q("aqt8", "1/8T", "Delay A"), PP_Q("aqd16", "1/16D", "Delay A"), PP_Q("aq8", "1/8", "Delay A"), PP_Q("aqtq", "1/4T", "Delay A"),
        PP_Q("aqd8", "1/8D", "Delay A"), PP_Q("aqq", "1/4", "Delay A"),
        PP_Q("bq32", "1/32", "Delay B"), PP_Q("bqt16", "1/16T", "Delay B"), PP_Q("bqd32", "1/32D", "Delay B"), PP_Q("bq16", "1/16", "Delay B"),
        PP_Q("bqt8", "1/8T", "Delay B"), PP_Q("bqd16", "1/16D", "Delay B"), PP_Q("bq8", "1/8", "Delay B"), PP_Q("bqtq", "1/4T", "Delay B"),
        PP_Q("bqd8", "1/8D", "Delay B"), PP_Q("bqq", "1/4", "Delay B"),
        {"pong", "Ping Pong", "Main", kChoice, 0, 2, 0, 1, "", "Off|A|A+B", kTopology},
        {"abts", "A/B Time Sync", "Tempo", kFloat, 0, 100, 0, 1, "%", nullptr, 0},
        {"t-mo", "Tempo Mode", "Tempo", kChoice, 0, 2, 0, 1, "", "BPM Sync|BPM Free|MS", 0},
        {"t-bpm", "BPM", "Tempo", kFloat, 30, 300, 120, 0.1, "bpm", nullptr, 0},
        {"t-ms", "MS", "Tempo", kFloat, 3, 2000, 500, 1, "ms", nullptr, kLog},
        {"t-mul-d", "Multiplier", "Tempo", kChoice, 0, 4, 1, 1, "", "1/2x|1x|2x|3x|4x", 0},
        {"t-mul-c", "Multiplier Fine", "Tempo", kFloat, 0.25, 4, 1, 0.01, "x", nullptr, 0},
        {"t-mul-m", "Multiplier Mode", "Tempo", kChoice, 0, 1, 0, 1, "", "Discrete|Continuous", 0},
        {"sa", "Spring", "Main", kFloat, 0, 100, 0, 1, "%", nullptr, kPrimary},
        {"fb", "Feedback", "Main", kFloat, 0, 120, 50, 1, "%", nullptr, kPrimary},
        {"og", "Output", "Main", kFloat, -24, 24, 0, 0.1, "dB", nullptr, 0},
        {"mix", "Mix", "Main", kFloat, 0, 100, 50, 1, "%", nullptr, kPrimary},
        {"kall", "Kill All", "Perform", kBool, 0, 1, 0, 1, "", nullptr, kMomentary},
        {"kfb", "Kill Feedback", "Perform", kBool, 0, 1, 0, 1, "", nullptr, kMomentary},
        {"hold", "Infinite Hold", "Perform", kBool, 0, 1, 0, 1, "", nullptr, kMomentary},
        {"shold", "Spring Hold", "Perform", kBool, 0, 1, 0, 1, "", nullptr, kMomentary},
        {"tapeoo", "Tape On", "Tape", kBool, 0, 1, 1, 1, "", nullptr, 0},
        {"tape", "Tape", "Tape", kFloat, 0, 200, 100, 1, "%", nullptr, 0},
        {"tapelf", "Lo-Fi", "Tape", kFloat, 0, 200, 0, 1, "%", nullptr, 0},
        {"tapew", "Wobble", "Tape", kFloat, 0, 200, 0, 1, "%", nullptr, 0},
        {"tapews", "Wobble Stereo", "Tape", kBool, 0, 1, 1, 1, "", nullptr, 0},
        {"foo", "Filter On", "Filter", kBool, 0, 1, 1, 1, "", nullptr, 0},
        {"fa", "Filter", "Filter", kFloat, 0, 100, 25, 1, "%", nullptr, 0},
        {"ff", "Filter Freq", "Filter", kFloat, 20, 20000, 500, 0, "Hz", nullptr, kLog},
        {"dryp", "Dry Pan", "Pan", kFloat, -100, 100, 0, 1, "%", nullptr, 0},
        {"panl", "Pan Link", "Pan", kBool, 0, 1, 1, 1, "", nullptr, 0},
        {"aim", "A Input", "Pan", kChoice, 0, 2, 0, 1, "", "Left|Right|Sum", 0},
        {"bim", "B Input", "Pan", kChoice, 0, 2, 0, 1, "", "Right|Left|Sum", 0},
        {"apan", "A Pan", "Pan", kFloat, -100, 100, -100, 1, "%", nullptr, 0},
        {"bpan", "B Pan", "Pan", kFloat, -100, 100, 100, 1, "%", nullptr, 0},
        {"aog", "A Level", "Pan", kFloat, -24, 6, 0, 0.1, "dB", nullptr, 0},
        {"bog", "B Level", "Pan", kFloat, -24, 6, 0, 0.1, "dB", nullptr, 0},
        {"panbi", "Binaural", "Pan", kFloat, 0, 100, 0, 1, "%", nullptr, 0},
        {"pansp", "Spread", "Pan", kFloat, 0, 100, 0, 1, "%", nullptr, 0},
        {"g-oo", "Glide On", "Glide", kBool, 0, 1, 1, 1, "", nullptr, 0},
        {"g-t", "Glide Time", "Glide", kFloat, 10, 10000, 1000, 1, "ms", nullptr, kLog},
        {"g-mo", "Glide Mode", "Glide", kChoice, 0, 1, 0, 1, "", "Relative|Absolute", 0},
        {"sp-oo", "Spring On", "Spring", kBool, 0, 1, 1, 1, "", nullptr, 0},
        {"sp-ad", "Add Dry", "Spring", kBool, 0, 1, 0, 1, "", nullptr, 0},
        {"sp-d", "Decay", "Spring", kFloat, 0, 100, 50, 1, "%", nullptr, 0},
        {"sp-dm", "Decay Mode", "Spring", kChoice, 0, 1, 0, 1, "", "Auto|Manual", 0},
    };
#undef PP_Q
    static const Preset presets[] = {
        {"Default", ""},
        {"Dotted Grid", "bt=500&aqd32=1&aqd16=1&aqd8=1&bqd32=1&bqd16=1&bqd8=1"},
        {"Off The Grid", "aq=0&bq=0"},
        {"Table Tennis", "at=650&bt=650&pong=1&fb=65&aim=2&bim=2&aq8=1&aqd8=1&bq8=1&bqd8=1"},
        {"Sixteenth Slap", "at=200&bt=300&t-ms=100&fb=0&tape=150&fa=50&ff=1000&aim=2&aq16=1&bq16=1"},
        {"Spring Double", "at=551.5&abts=100&bt=407.9&t-mo=2&t-ms=100&sa=30&fb=0&tape=50&tapelf=200&tapew=50&aim=2&aog=-3&sp-dm=1"},
        {"Chewed Loop", "at=500&pong=2&t-mo=2&t-ms=2000&t-mul-d=0&sa=50&fb=52&mix=100&tape=150&tapelf=200&tapew=200&fa=65&ff=2000&apan=0&aog=-6&g-t=2000&g-mo=1"},
    };
    static const PluginInfo i = {"Dual Delay", p, kNum, presets, static_cast<int>(sizeof presets / sizeof presets[0]), false, nullptr, 0};
    return i;
  }

  void prepare(double sampleRate) {
    sr_ = sampleRate;
    size_t size = 1;
    while (size < static_cast<size_t>((kMaxDelay + 0.2) * sr_) + 64) size <<= 1;
    for (auto& ln : line_) {
      ln.buf.assign(size, 0.f);
      ln.mask = size - 1;
      ln.pan.prepare(sr_);
    }
    const double cr = sr_ / kControlInterval;
    for (auto& s : sm_) s.setTime(cr, 20.0);
    for (auto& g : lag_) g.setTime(sr_, 8.0);
    wobLag_[0].setTime(sr_, 30.0);
    wobLag_[1].setTime(sr_, 30.0);
    wobA_ = 1.0 - std::exp(-2 * kPi * 1.3 / cr);
    static const double lens[2][2] = {{0.041, 0.059}, {0.047, 0.067}};
    for (int c = 0; c < 2; ++c)
      for (int k = 0; k < 2; ++k) spring_[c][k].prepare(sr_, lens[c][k]);
    xfStep_ = 1.0 / (0.03 * sr_);
  }

  void reset() {
    for (auto& ln : line_) ln.reset();
    for (auto& c : spring_)
      for (auto& s : c) s.reset();
    phase_ = 0;
    snap_ = true;
    cleared_ = false;
    rng_.seed(0xC0FFEEu);
    for (int k = 0; k < 2; ++k) wob1_[k] = wob2_[k] = dip_[k] = wobTarget_[k] = 0, wobLag_[k].y = 0;
  }

  void setParams(const double* v) { std::memcpy(v_, v, sizeof v_); }
  void topologyChanged() {}
  int latency() const { return 0; }
  float meter() const { return 0; }

  /** The two delay times in seconds, as currently targeted. For tests and display. */
  double targetSeconds(int lineIndex) const { return line_[lineIndex].target; }

  void process(double* l, double* r, const double*, const double*, int n, const HostInfo& host) {
    host_ = host;
    int i = 0;
    while (i < n) {
      if (phase_ == 0) control();
      const int m = std::min(n - i, kControlInterval - phase_);
      for (int k = i; k < i + m; ++k) {
        const double dl = l[k], dr = r[k];
        const double sum = 0.5 * (dl + dr);
        const double inA = (aIn_ == 0 ? dl : (aIn_ == 1 ? dr : sum)) * lag_[kGateA].tick(gateA_);
        const double inB = (bIn_ == 0 ? dr : (bIn_ == 1 ? dl : sum)) * lag_[kGateB].tick(gateB_);
        const double fa = lag_[kFbA].tick(fbA_), fbv = lag_[kFbB].tick(fbB_);
        const double hold = lag_[kHold].tick(hold_);

        const double rA = line_[0].read(sr_, wobLag_[0].tick(wobTarget_[0]), xfStep_);
        const double rB = line_[1].read(sr_, wobLag_[1].tick(wobTarget_[1]), xfStep_);

        double sA, sB;
        if (pong_ == 0) {
          sA = inA + fa * rA;
          sB = inB + fbv * rB;
        } else if (pong_ == 1) {
          sA = inA + fa * rB;
          sB = rA;
        } else {
          sA = inA + fa * rB;
          sB = inB + fbv * rA;
        }
        double wA = loopProc(0, sA), wB = loopProc(1, sB);
        wA += hold * (rA - wA);  // hold: the loop recirculates untouched
        wB += hold * (rB - wB);
        line_[0].write(wA);
        line_[1].write(wB);

        const double oA = rA * lag_[kOgA].tick(ogA_), oB = rB * lag_[kOgB].tick(ogB_);
        double wl = 0, wr = 0;
        line_[0].pan.tick(oA, wl, wr);
        line_[1].pan.tick(oB, wl, wr);

        const double dryL = dl * dryGl_, dryR = dr * dryGr_;
        const double sa = lag_[kSpring].tick(springSend_), sh = lag_[kSpringHold].tick(springHold_);
        double spL = 0, spR = 0;
        if (springRun_) {
          const double dsend = addDry_ ? 1.0 : 0.0;
          const double il = sa * (wl + dsend * dl) + sh * ((wl + dl) - sa * (wl + dsend * dl));
          const double ir = sa * (wr + dsend * dr) + sh * ((wr + dr) - sa * (wr + dsend * dr));
          spL = 0.5 * (spring_[0][0].tick(il, springFb_) + spring_[0][1].tick(il, springFb_));
          spR = 0.5 * (spring_[1][0].tick(ir, springFb_) + spring_[1][1].tick(ir, springFb_));
        }
        const double kill = lag_[kKill].tick(kill_);
        const double mix = lag_[kMix].tick(mix_), og = lag_[kOut].tick(out_);
        const double wetL = (wl + spL) * kill, wetR = (wr + spR) * kill;
        double yl = dryL + mix * (wetL - dryL), yr = dryR + mix * (wetR - dryR);
        yl += sh * (spL * kill - yl);  // spring hold: everything is heard through the spring
        yr += sh * (spR * kill - yr);
        l[k] = yl * og;
        r[k] = yr * og;

        if (kill_ == 0.0 && !cleared_ && kill < 1e-3) {
          for (auto& ln : line_) std::fill(ln.buf.begin(), ln.buf.end(), 0.f);
          for (auto& c : spring_)
            for (auto& s : c) s.reset();
          cleared_ = true;
        }
      }
      i += m;
      phase_ = (phase_ + m) % kControlInterval;
    }
  }

 private:
  struct Pan {
    static constexpr int kItd = 512, kAp = 4096;
    float itd[kItd] = {};
    float ap[2][kAp] = {};
    int w = 0, apW = 0, apLen[2] = {350, 571};
    double shadow = 0, shadowA = 0.2;
    double gl = 0.7071, gr = 0.7071, pan = 0, bin = 0, spread = 0, itdSamples = 0, nearG = 0.7071, farG = 0.7071, sr = 48000;

    void prepare(double sampleRate) {
      sr = sampleRate;
      shadowA = 1.0 - std::exp(-2 * kPi * 1800.0 / sr);
      apLen[0] = std::min(kAp - 1, static_cast<int>(0.0073 * sr));
      apLen[1] = std::min(kAp - 1, static_cast<int>(0.0119 * sr));
    }
    void reset() {
      std::fill(std::begin(itd), std::end(itd), 0.f);
      for (auto& a : ap) std::fill(std::begin(a), std::end(a), 0.f);
      w = apW = 0;
      shadow = 0;
    }
    void set(double p, double binaural, double sp) {
      spread = sp;
      bin = binaural;
      pan = clampd(p * (1.0 - 0.5 * sp), -1, 1);
      const double th = (pan + 1.0) * kPi / 4.0;
      gl = std::cos(th);
      gr = std::sin(th);
      const double a = std::abs(pan);
      itdSamples = std::min(0.00066 * a * sr, kItd - 2.0);
      nearG = lerp(0.7071, 1.0, a);
      farG = lerp(0.7071, 0.5, a);
    }
    /** Adds the panned signal to l and r. */
    inline void tick(double x, double& l, double& r) {
      itd[w] = static_cast<float>(x);
      double outL = x * gl, outR = x * gr;
      if (bin > 0) {
        const double pos = w - itdSamples + kItd;
        const int i0 = static_cast<int>(pos);
        const double f = pos - i0;
        const double far = itd[i0 & (kItd - 1)] * (1 - f) + itd[(i0 + kItd - 1) & (kItd - 1)] * f;
        shadow += shadowA * (far - shadow);
        const double a = std::abs(pan);
        const double farS = (far + 0.7 * a * (shadow - far)) * farG;  // the head shadows the highs
        const double nearS = x * nearG;
        const double bl = pan <= 0 ? nearS : farS, br = pan <= 0 ? farS : nearS;
        outL += bin * (bl - outL);
        outR += bin * (br - outR);
      }
      if (spread > 0) {
        double d[2];
        for (int k = 0; k < 2; ++k) {
          const int rd = (apW - apLen[k] + kAp) & (kAp - 1);
          const double delayed = ap[k][rd];
          const double in = x + 0.6 * delayed;
          ap[k][apW] = static_cast<float>(in);
          d[k] = delayed - 0.6 * in;
        }
        apW = (apW + 1) & (kAp - 1);
        outL = outL * (1.0 - 0.3 * spread) + 0.45 * spread * d[0];
        outR = outR * (1.0 - 0.3 * spread) + 0.45 * spread * d[1];
      }
      w = (w + 1) & (kItd - 1);
      l += outL;
      r += outR;
    }
  };

  struct Line {
    std::vector<float> buf;
    size_t mask = 0, w = 0;
    double cur = 0.5, target = 0.5, rate = 0;  // seconds; rate in seconds of delay per second
    double alt = 0.5, xf = 0;
    bool fading = false, glide = true;
    BiCoef hp, lp, fhp, flp;
    BiState s[4];
    double tapeAmt = 1, tapeDrive = 1, filterNorm = 1;
    bool tapeOn = true, filterOn = true;
    Pan pan;

    void reset() {
      std::fill(buf.begin(), buf.end(), 0.f);
      w = 0;
      for (auto& st : s) st.reset();
      fading = false;
      xf = 0;
      cur = alt = target;
      pan.reset();
    }
    inline double tap(double sr, double seconds) const {
      const double d = clampd(seconds * sr, 2.0, static_cast<double>(mask) - 8.0);
      return hermiteRead(buf.data(), mask, static_cast<double>(w + mask + 1) - d);
    }
    inline double read(double sr, double wobble, double xfStep) {
      if (glide) {
        // the read head slews toward the new time, so pitch bends like tape
        const double step = rate / sr;
        if (cur < target)
          cur = std::min(target, cur + step);
        else if (cur > target)
          cur = std::max(target, cur - step);
        return tap(sr, cur + wobble);
      }
      if (!fading && cur != target) {  // jump: crossfade to a second head, no pitch bend
        alt = target;
        fading = true;
        xf = 0;
      }
      if (!fading) return tap(sr, cur + wobble);
      xf += xfStep;
      const double a = tap(sr, cur + wobble), b = tap(sr, alt + wobble);
      const double y = a + std::min(xf, 1.0) * (b - a);
      if (xf >= 1.0) {
        cur = alt;
        fading = false;
      }
      return y;
    }
    inline void write(double x) {
      buf[w] = static_cast<float>(x);
      w = (w + 1) & mask;
    }
  };

  struct Spring {
    static constexpr int kMaxStages = 96;
    std::vector<float> dl;
    size_t mask = 0, w = 0, len = 1;
    double ap[kMaxStages] = {};
    int stages = 24;
    double lp = 0, lpA = 0.3, hp = 0, hpA = 0.01;

    void prepare(double sr, double seconds) {
      size_t size = 1;
      while (size < static_cast<size_t>(seconds * sr) + 8) size <<= 1;
      dl.assign(size, 0.f);
      mask = size - 1;
      len = static_cast<size_t>(seconds * sr);
      stages = std::min(kMaxStages, 24 * std::max(1, static_cast<int>(std::lround(sr / 44100.0))));
      lpA = 1.0 - std::exp(-2 * kPi * 3200.0 / sr);
      hpA = 1.0 - std::exp(-2 * kPi * 120.0 / sr);
    }
    void reset() {
      std::fill(dl.begin(), dl.end(), 0.f);
      std::fill(std::begin(ap), std::end(ap), 0.0);
      lp = hp = 0;
      w = 0;
    }
    inline double tick(double x, double fb) {
      hp += hpA * (x - hp);
      const double d = dl[(w + mask + 1 - len) & mask];
      lp += lpA * (d - lp);
      double y = (x - hp) + fb * lp;
      for (int i = 0; i < stages; ++i) {  // a long allpass chain smears arrivals into the spring's chirp
        const double o = -0.62 * y + ap[i];
        ap[i] = y + 0.62 * o;
        y = o;
      }
      y = loopLimit(y);
      dl[w] = static_cast<float>(y);
      w = (w + 1) & mask;
      return y;
    }
  };

  inline double loopProc(int idx, double x) {
    Line& ln = line_[idx];
    x = loopLimit(x);
    if (ln.tapeOn) {
      double u = ln.s[0].tick(ln.hp, x);
      u = std::tanh(u * ln.tapeDrive) / ln.tapeDrive;
      u = ln.s[1].tick(ln.lp, u);
      x += ln.tapeAmt * (u - x);
    }
    if (ln.filterOn) {
      double u = ln.s[2].tick(ln.fhp, x);
      u = ln.s[3].tick(ln.flp, u);
      x = u * ln.filterNorm;
    }
    return x;
  }

  static double quantize(double raw, double q, const double* buttons) {
    static const double grid[10] = {125.0, 1000.0 / 6.0, 187.5, 250.0, 1000.0 / 3.0, 375.0, 500.0, 2000.0 / 3.0, 750.0, 1000.0};
    double best = -1, bestD = 1e9;
    for (int i = 0; i < 10; ++i) {
      if (buttons[i] < 0.5) continue;
      const double d = std::abs(grid[i] - raw);
      if (d < bestD) {
        bestD = d;
        best = grid[i];
      }
    }
    return best < 0 ? raw : raw + q * (best - raw);
  }

  enum { kGateA, kGateB, kFbA, kFbB, kHold, kOgA, kOgB, kSpring, kSpringHold, kKill, kMix, kOut, kLags };
  enum { kTape, kLofi, kFa, kFf, kPanA, kPanB, kBin, kSpread, kDryP, kSm };

  void control() {
    // ---- times
    const int tmo = static_cast<int>(v_[TMO]);
    const double bpm = (tmo == 0 && host_.hasBpm && host_.bpm > 1.0) ? host_.bpm : v_[TBPM];
    const double unit = tmo == 2 ? v_[TMS] / 1000.0 : 60.0 / bpm;
    static const double mults[] = {0.5, 1, 2, 3, 4};
    const double mult = v_[TMULM] > 0.5 ? v_[TMULC] : mults[static_cast<int>(clampd(v_[TMULD], 0, 4))];
    const double span = unit * mult;
    const double tA = quantize(v_[AT], v_[AQ] / 100.0, &v_[AQ0]), tB = quantize(v_[BT], v_[BQ] / 100.0, &v_[BQ0]);
    const double secs[2] = {clampd(tA / 1000.0 * span, kMinDelay, kMaxDelay), clampd(tB / 1000.0 * span, kMinDelay, kMaxDelay)};
    const bool glide = v_[GOO] > 0.5;
    const double gt = v_[GT] / 1000.0;
    for (int k = 0; k < 2; ++k) {
      Line& ln = line_[k];
      ln.glide = glide;
      if (snap_) {
        ln.target = ln.cur = ln.alt = secs[k];
      } else if (secs[k] != ln.target) {
        ln.target = secs[k];
        // Relative: the whole 0..1000 range takes the glide time, so short moves are quick.
        // Absolute: every move takes the glide time.
        const double rate = v_[GMO] > 0.5 ? std::abs(ln.target - ln.cur) / gt : std::min(span, kMaxDelay) / gt;
        ln.rate = clampd(rate, 1e-4, 3.0);
      }
    }

    // ---- smoothed controls
    const double t[kSm] = {v_[TAPE], v_[TAPELF], v_[FA], std::log(v_[FF]), v_[APAN], v_[BPAN], v_[PANBI], v_[PANSP], v_[DRYP]};
    bool tapeMoved = false, filterMoved = false;
    for (int i = 0; i < kSm; ++i) {
      bool moved = true;
      if (snap_)
        sm_[i].snap(t[i]);
      else
        moved = sm_[i].step(t[i]);
      if (moved && (i == kTape || i == kLofi)) tapeMoved = true;
      if (moved && (i == kFa || i == kFf)) filterMoved = true;
    }
    if (tapeMoved) {
      // lo-fi walks from a wide, clean machine to a worn cassette
      const double lf = sm_[kLofi].y / 200.0;
      const double hi = 20000.0 * std::pow(3800.0 / 20000.0, lf), lo = 18.0 * std::pow(130.0 / 18.0, lf);
      const double drive = lerp(0.6, 2.3, lf);
      for (auto& ln : line_) {
        ln.hp = highpass2(lo, 0.7071, sr_);
        ln.lp = lowpass2(hi, 0.65, sr_);
        ln.tapeDrive = drive;
        ln.tapeAmt = sm_[kTape].y / 100.0;
      }
    }
    if (filterMoved) {
      // amount narrows the band and adds resonance; at the ends of the range one side falls away
      const double a = sm_[kFa].y / 100.0, f = std::exp(sm_[kFf].y);
      const double octaves = lerp(9.0, 0.6, a), q = lerp(0.6, 2.2, a);
      const double fl = f * std::pow(2.0, -octaves / 2), fh = f * std::pow(2.0, octaves / 2);
      const BiCoef hp = highpass2(std::max(fl, 5.0), q, sr_), lp = lowpass2(std::min(fh, 0.45 * sr_), q, sr_);
      double peakGain = 0;
      for (int i = 0; i < 24; ++i) {
        const double fr = 20.0 * std::pow(1000.0, i / 23.0);
        if (fr < 0.48 * sr_) peakGain = std::max(peakGain, magnitude(hp, fr, sr_) * magnitude(lp, fr, sr_));
      }
      for (auto& ln : line_) {
        ln.fhp = hp;
        ln.flp = lp;
        ln.filterNorm = 1.0 / std::max(peakGain, 1.0);  // so the filter never lengthens the decay
      }
    }
    for (auto& ln : line_) {
      ln.tapeOn = v_[TAPEOO] > 0.5;
      ln.filterOn = v_[FOO] > 0.5;
    }

    // ---- routing and gains
    const bool link = v_[PANL] > 0.5;
    aIn_ = static_cast<int>(v_[AIM]);
    bIn_ = link ? aIn_ : static_cast<int>(v_[BIM]);  // both lists are mirrored, so equal indexes mirror
    const double panA = sm_[kPanA].y / 100.0, panB = link ? -panA : sm_[kPanB].y / 100.0;
    const double bin = sm_[kBin].y / 100.0, spread = sm_[kSpread].y / 100.0;
    line_[0].pan.set(panA, bin, spread);
    line_[1].pan.set(panB, bin, spread);
    ogA_ = dbToLin(v_[AOG]);
    ogB_ = link ? ogA_ : dbToLin(v_[BOG]);
    const double dp = sm_[kDryP].y / 100.0;
    dryGl_ = std::min(1.0, 1.0 - dp);
    dryGr_ = std::min(1.0, 1.0 + dp);

    const bool hold = v_[HOLD] > 0.5;
    hold_ = hold ? 1.0 : 0.0;
    gateA_ = (v_[AOO] > 0.5 && !hold) ? 1.0 : 0.0;
    gateB_ = (v_[BOO] > 0.5 && !hold) ? 1.0 : 0.0;
    pong_ = static_cast<int>(v_[PONG]);
    double fb = v_[KFB] > 0.5 ? 0.0 : v_[FB] / 100.0;
    fbA_ = fb;
    // With different times, B's gain is set so both lines die away over the same RT60.
    fbB_ = (pong_ == 0 && fb > 0 && fb < 1) ? std::pow(fb, line_[1].target / std::max(line_[0].target, kMinDelay)) : fb;
    mix_ = v_[MIX] / 100.0;
    out_ = dbToLin(v_[OG]);

    const bool killAll = v_[KALL] > 0.5;
    kill_ = killAll ? 0.0 : 1.0;
    if (!killAll) cleared_ = false;

    const bool springOn = v_[SPOO] > 0.5, sh = v_[SHOLD] > 0.5;
    const double sa = springOn ? v_[SA] / 100.0 : 0.0;
    springSend_ = sa;
    springHold_ = (sh && springOn) ? 1.0 : 0.0;
    addDry_ = v_[SPAD] > 0.5;
    const double decay = v_[SPDM] > 0.5 ? v_[SPD] / 100.0 : 0.3 + 0.5 * sa;
    springFb_ = 0.45 + 0.5 * decay;
    springRun_ = sa > 0 || sh || lag_[kSpring].y > 1e-5 || lag_[kSpringHold].y > 1e-5;

    // ---- wobble: a slow random drift with the occasional dip, less regular than wow and flutter
    const double depth = v_[TAPEOO] > 0.5 ? v_[TAPEW] / 200.0 : 0.0;
    const bool stereo = v_[TAPEWS] > 0.5;
    for (int k = 0; k < 2; ++k) {
      const double nz = rng_.uni(), ev = rng_.uni();
      wob1_[k] += wobA_ * (nz - wob1_[k]);
      wob2_[k] += wobA_ * (wob1_[k] - wob2_[k]);
      if (ev > 0.9996) dip_[k] = 1.0;
      dip_[k] *= 0.9985;
      wobTarget_[k] = depth * (0.012 * wob2_[k] + 0.0015 * dip_[k]);
    }
    if (!stereo) wobTarget_[1] = wobTarget_[0];
    if (snap_) {
      const double targets[kLags] = {gateA_, gateB_, fbA_, fbB_, hold_, ogA_, ogB_, springSend_, springHold_, kill_, mix_, out_};
      for (int i = 0; i < kLags; ++i) lag_[i].y = targets[i];
    }
    snap_ = false;
  }

  double sr_ = 48000;
  double v_[kNum] = {};
  HostInfo host_;
  Line line_[2];
  Spring spring_[2][2];
  Smooth sm_[kSm];
  Lag lag_[kLags], wobLag_[2];
  Rng rng_;
  int phase_ = 0, pong_ = 0, aIn_ = 0, bIn_ = 0;
  bool snap_ = true, cleared_ = false, addDry_ = false, springRun_ = false;
  double gateA_ = 1, gateB_ = 1, fbA_ = 0.5, fbB_ = 0.5, hold_ = 0, ogA_ = 1, ogB_ = 1, springSend_ = 0, springHold_ = 0, kill_ = 1, mix_ = 0.5, out_ = 1;
  double dryGl_ = 1, dryGr_ = 1, springFb_ = 0.7, xfStep_ = 0.001;
  double wob1_[2] = {0, 0}, wob2_[2] = {0, 0}, dip_[2] = {0, 0}, wobTarget_[2] = {0, 0}, wobA_ = 0.01;
};

}  // namespace pp
