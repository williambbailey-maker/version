// Valve & Reel: tube and tape saturation with scalable amounts, an opto compressor / limiter,
// a two-band tone filter and an emphasis filter that only shapes what the saturators react to.
#pragma once

#include <atomic>

#include "Core.h"

namespace pp {

class ValveReel {
 public:
  enum {
    DRV, TB, TBM, TBBI, TBN, TTO, TP, TPM, TPBI, TPN, OG, OM, OA, OP, MIX, TBOO, TPOO, OPOO, FLOO, EMOO, VUMM,
    FLP, FTL, FFL, FRSL, FSL, FFH, FRSH, FSH, FTRM, CAL, OGP, ACPF,
    ETL, EFL, ERSL, ESL, EFH, ERSH, ESH, ETRM, kNum
  };

  static const PluginInfo& info() {
    static const char* tubes = "Line Lo|Line Med|Line Hi|Power Lo|Power Med|Power Hi|Pentode Lo|Pentode Hi|Preamp";
    static const char* tapes = "2 Track Hi|2 Track Lo|Chrome Hi|Chrome Lo|Ferric Hi|Ferric Lo|Chrome Toy|8 Track Hi|8 Track Med|8 Track Lo";
    static const ParamDef p[] = {
        {"drv", "Drive", "Main", kFloat, -100, 100, 0, 1, "%", nullptr, kPrimary},
        {"tb", "Tube", "Tube", kFloat, 0, 200, 100, 1, "%", nullptr, kPrimary},
        {"tbm", "Tube Model", "Tube", kChoice, 0, 8, 0, 1, "", tubes, kTopology},
        {"tbbi", "Tube Bias", "Tube", kFloat, 0, 100, 0, 1, "%", nullptr, 0},
        {"tbn", "Tube Noise", "Tube", kFloat, 0, 100, 0, 1, "%", nullptr, 0},
        {"tto", "Order", "Main", kChoice, 0, 1, 0, 1, "", "Tube > Tape|Tape > Tube", kTopology},
        {"tp", "Tape", "Tape", kFloat, 0, 200, 100, 1, "%", nullptr, kPrimary},
        {"tpm", "Tape Model", "Tape", kChoice, 0, 9, 0, 1, "", tapes, kTopology},
        {"tpbi", "Tape Bias", "Tape", kFloat, 0, 100, 0, 1, "%", nullptr, 0},
        {"tpn", "Tape Noise", "Tape", kFloat, 0, 100, 0, 1, "%", nullptr, 0},
        {"og", "Output", "Main", kFloat, -24, 24, 0, 0.1, "dB", nullptr, kPrimary},
        {"om", "Opto Mode", "Opto", kChoice, 0, 1, 0, 1, "", "COMP|LIMIT", kTopology},
        {"oa", "Opto", "Opto", kFloat, 0, 200, 0, 1, "%", nullptr, kPrimary},
        {"op", "Opto Position", "Opto", kChoice, 0, 3, 2, 1, "", "PRE|BTW|POST|SAT", kTopology},
        {"mix", "Mix", "Main", kFloat, 0, 100, 100, 1, "%", nullptr, kPrimary},
        {"tboo", "Tube On", "Tube", kBool, 0, 1, 1, 1, "", nullptr, kTopology},
        {"tpoo", "Tape On", "Tape", kBool, 0, 1, 1, 1, "", nullptr, kTopology},
        {"opoo", "Opto On", "Opto", kBool, 0, 1, 1, 1, "", nullptr, kTopology},
        {"floo", "Filter On", "Filter", kBool, 0, 1, 1, 1, "", nullptr, kTopology},
        {"emoo", "Emphasis On", "Emphasis", kBool, 0, 1, 1, 1, "", nullptr, kTopology},
        {"vumm", "Meter", "Main", kChoice, 0, 2, 0, 1, "", "DRIVE|GR|OUT", 0},
        {"flp", "Filter Position", "Filter", kChoice, 0, 2, 0, 1, "", "PRE|BTW|POST", kTopology},
        {"ftl", "Tilt", "Filter", kFloat, -18, 18, 0, 0.1, "dB", nullptr, 0},
        {"ffl", "Freq Low", "Filter", kFloat, 20, 4000, 125, 0, "Hz", nullptr, kLog},
        {"frsl", "Res Low", "Filter", kFloat, -24, 24, 0, 0.1, "dB", nullptr, 0},
        {"fsl", "Slope Low", "Filter", kFloat, -100, 100, 0, 1, "%", nullptr, 0},
        {"ffh", "Freq High", "Filter", kFloat, 160, 20000, 4000, 0, "Hz", nullptr, kLog},
        {"frsh", "Res High", "Filter", kFloat, -24, 24, 0, 0.1, "dB", nullptr, 0},
        {"fsh", "Slope High", "Filter", kFloat, -100, 100, 0, 1, "%", nullptr, 0},
        {"ftrm", "Trim", "Filter", kFloat, -18, 18, 0, 0.1, "dB", nullptr, 0},
        {"cal", "Calibration", "Main", kFloat, -18, 18, -6, 0.1, "dB", nullptr, 0},
        {"ogp", "Output Position", "Main", kChoice, 0, 1, 0, 1, "", "POST|PRE", 0},
        {"acpf", "AC Power", "Tape", kChoice, 0, 2, 0, 1, "", "Auto|60 Hz|50 Hz", 0},
        {"etl", "Tilt", "Emphasis", kFloat, -18, 18, 0, 0.1, "dB", nullptr, 0},
        {"efl", "Freq Low", "Emphasis", kFloat, 20, 4000, 125, 0, "Hz", nullptr, kLog},
        {"ersl", "Res Low", "Emphasis", kFloat, -24, 24, 0, 0.1, "dB", nullptr, 0},
        {"esl", "Slope Low", "Emphasis", kFloat, -100, 100, 0, 1, "%", nullptr, 0},
        {"efh", "Freq High", "Emphasis", kFloat, 160, 20000, 4000, 0, "Hz", nullptr, kLog},
        {"ersh", "Res High", "Emphasis", kFloat, -24, 24, 0, 0.1, "dB", nullptr, 0},
        {"esh", "Slope High", "Emphasis", kFloat, -100, 100, 0, 1, "%", nullptr, 0},
        {"etrm", "Trim", "Emphasis", kFloat, -18, 18, 0, 0.1, "dB", nullptr, 0},
    };
    static const Preset presets[] = {
        {"Default", ""},
        {"Clean Cartridge", "tbm=2&tpm=7&esl=-50"},
        {"Half Inch", "tbm=2&tpn=50"},
        {"Warm Cartridge", "drv=25&tpm=9&oa=100&op=0&etl=12&etrm=3"},
        {"Bigger Picture", "tbm=1&tpm=7&tpbi=50&oa=150&op=1&flp=2&ffh=10500&frsh=1.5&efl=160&ersl=4.8&esl=-80&efh=1000&ersh=-6&etrm=4.5"},
        {"Bus Reel", "tpm=7&tboo=0"},
        {"Shoebox Deck", "tbm=3&tbbi=50&tp=150&tpm=5&tpn=70"},
    };
    static const PluginInfo i = {"Valve & Reel", p, kNum, presets, static_cast<int>(sizeof presets / sizeof presets[0]), false, "VU", 1.0};
    return i;
  }

  void prepare(double sampleRate) {
    sr_ = sampleRate;
    const double cr = sr_ / kControlInterval;
    for (auto& s : sm_) s.setTime(cr, 20.0);
    for (int c = 0; c < 2; ++c) {
      tubeEnv_[c].set(sr_, 5.0, 120.0);
      tapeEnv_[c].set(sr_, 2.0, 80.0);
    }
    dcA_ = 1.0 - std::exp(-2 * kPi * 8.0 / sr_);
    hfA_ = 1.0 - std::exp(-2 * kPi * 2500.0 / sr_);
    pinkA_ = 1.0 - std::exp(-2 * kPi * 900.0 / sr_);
    hissCoef_ = shelf1(3000.0, 10.0, sr_);
    memA_ = 1.0 - std::exp(-1.0 / (1.5 * sr_));
    vuA_ = 1.0 - std::exp(-1.0 / (0.3 * sr_));
    rng_[0].seed(0x1234567u);
    rng_[1].seed(0x89ABCDEu);
    rng_[2].seed(0x2468ACEu);
    rng_[3].seed(0x13579BDu);
  }

  void reset() {
    filter_.reset();
    emph_.reset();
    deemph_.reset();
    for (int c = 0; c < 2; ++c) {
      for (auto& s : tubeS_[c]) s.reset();
      for (auto& s : tapeS_[c]) s.reset();
      tubeEnv_[c].y = tapeEnv_[c].y = 0;
      tubeDc_[c] = tapeHf_[c] = pink_[c] = 0;
      hissS_[c].reset();
    }
    optoEnv_ = optoMem_ = optoGr_ = 0;
    humPhase_ = 0;
    pRes_ = pSig_ = pOut_ = 0;
    phase_ = 0;
    snap_ = true;
    rng_[0].seed(0x1234567u);
    rng_[1].seed(0x89ABCDEu);
    rng_[2].seed(0x2468ACEu);
    rng_[3].seed(0x13579BDu);
    meter_.store(0);
  }

  void setParams(const double* v) { std::memcpy(v_, v, sizeof v_); }
  void topologyChanged() {}
  int latency() const { return 0; }
  float meter() const { return meter_.load(std::memory_order_relaxed); }

  void process(double* l, double* r, const double*, const double*, int n, const HostInfo&) {
    int i = 0;
    while (i < n) {
      if (phase_ == 0) control();
      const int m = std::min(n - i, kControlInterval - phase_);
      for (int k = i; k < i + m; ++k) {
        const double dry[2] = {l[k], r[k]};
        double x[2] = {dry[0] * inGain_, dry[1] * inGain_};
        if (filterOn_ && filterPos_ == 0) both(x, filter_);
        double satGain = 1.0;
        if (optoOn_ && optoPos_ == 0) scale(x, opto(std::max(std::abs(x[0]), std::abs(x[1]))));
        if (optoOn_ && optoPos_ == 3) {
          satGain = opto(std::max(std::abs(x[0]), std::abs(x[1])));
          scale(x, satGain);
        }
        if (emphOn_) both(x, emph_);
        stage(x, tubeFirst_);
        if (filterOn_ && filterPos_ == 1) both(x, filter_);
        if (optoOn_ && optoPos_ == 1) scale(x, opto(std::max(std::abs(x[0]), std::abs(x[1]))));
        stage(x, !tubeFirst_);
        if (emphOn_) both(x, deemph_);
        scale(x, 1.0 / (satGain * inGain_));
        // noise is added at a fixed level, whatever the drive
        if (tubeOn_ && tubeNoise_ > 0)
          for (int c = 0; c < 2; ++c) {
            pink_[c] += pinkA_ * (rng_[c].uni() - pink_[c]);
            x[c] += tubeNoise_ * pink_[c] * (0.7 + 0.3 * std::min(1.0, tubeEnv_[c].y * 3.0));
          }
        if (tapeOn_ && tapeNoise_ > 0) {
          humPhase_ += humInc_;
          if (humPhase_ > 2 * kPi) humPhase_ -= 2 * kPi;
          const double hum = 0.25 * (std::sin(humPhase_) + 0.5 * std::sin(2 * humPhase_) + 0.25 * std::sin(3 * humPhase_));
          for (int c = 0; c < 2; ++c) {
            const double hiss = hissS_[c].tick(hissCoef_, rng_[2 + c].uni()) * 0.35;
            x[c] += tapeNoise_ * (hiss + hum) * (0.6 + 0.4 * std::min(1.0, tapeEnv_[c].y * 4.0));
          }
        }
        if (filterOn_ && filterPos_ == 2) both(x, filter_);
        if (optoOn_ && optoPos_ == 2) scale(x, opto(std::max(std::abs(x[0]), std::abs(x[1])) * inGain_));
        if (outPre_) scale(x, outGain_);
        double y0 = dry[0] + mix_ * (x[0] - dry[0]), y1 = dry[1] + mix_ * (x[1] - dry[1]);
        if (!outPre_) {
          y0 *= outGain_;
          y1 *= outGain_;
        }
        l[k] = y0;
        r[k] = y1;
        pOut_ += vuA_ * (0.5 * (y0 * y0 + y1 * y1) - pOut_);
      }
      i += m;
      phase_ = (phase_ + m) % kControlInterval;
    }
    float mv;
    const int mode = static_cast<int>(v_[VUMM]);
    if (mode == 0)
      mv = static_cast<float>(clampd(std::sqrt(pRes_ / std::max(pSig_, 1e-12)) / 0.2, 0, 1));  // full scale = 20 % distortion
    else if (mode == 1)
      mv = static_cast<float>(clampd(optoGr_ / 20.0, 0, 1));
    else
      mv = static_cast<float>(clampd((10.0 * std::log10(std::max(pOut_, 1e-12)) + 40.0) / 40.0, 0, 1));
    meter_.store(pSig_ > 1e-10 || mode != 0 ? mv : 0.f, std::memory_order_relaxed);
  }

 private:
  struct TubeModel {
    double drive, kp, kn, bias, bassDb, tiltDb, sag;
  };
  struct TapeModel {
    double lo, hi, bumpHz, bumpDb, drive, hfSat, noiseDb, tiltDb, hum;
  };
  static const TubeModel& tube(int i) {
    static const TubeModel t[] = {
        {0.70, 1.6, 0.90, 0.10, 0, 0.0, 0.00},   // line amp, neutral
        {1.00, 1.6, 0.75, 0.18, 0, 0.0, 0.00},   // more second harmonic
        {1.60, 1.3, 0.70, 0.20, 0, 1.5, 0.05},   // breaks up sooner, brighter
        {1.00, 1.0, 0.90, 0.08, 3, 0.0, 0.40},   // power amp: compression, big lows, 2nd + 3rd
        {1.50, 1.0, 0.85, 0.10, 5, 0.0, 0.50},
        {2.20, 0.95, 0.8, 0.12, 7, 0.0, 0.60},
        {2.00, 0.8, 0.70, 0.10, 0, 1.0, 0.10},   // earlier, steadier distortion; crisp
        {2.20, 0.7, 0.60, 0.12, -3, 3.0, 0.10},  // exciter
        {1.20, 0.9, 0.90, 0.02, 0, 0.0, 0.00},   // preamp: third harmonic, flat until pushed
    };
    return t[static_cast<int>(clampd(i, 0, 8))];
  }
  static const TapeModel& tape(int i) {
    static const TapeModel t[] = {
        {18, 16000, 55, 1.5, 1.0, 0.8, -67, 0.0, 60},   // 2 track, 15 ips
        {14, 13000, 35, 2.0, 1.2, 1.1, -66, 0.0, 60},   // 2 track, 7.5 ips
        {23, 13000, 70, 2.5, 1.6, 1.4, -60, 0.0, 60},   // chrome cassette, 3.75 ips
        {30, 10000, 90, 3.0, 1.9, 1.8, -58, 0.0, 60},   // chrome cassette, 1.875 ips
        {23, 11500, 75, 2.0, 2.0, 1.8, -58, -1.0, 50},  // ferric, 3.75 ips
        {30, 9000, 95, 2.5, 2.3, 2.2, -56, -1.5, 50},   // ferric, 1.875 ips
        {150, 4500, 220, 3.0, 2.6, 2.5, -52, 0.0, 50},  // toy recorder
        {18, 18000, 60, 1.0, 0.9, 0.6, -66, 2.0, 60},   // 8 track 15 ips: top-end lift
        {16, 14000, 45, 1.5, 1.1, 0.9, -65, 0.0, 60},   // 8 track 7.5 ips
        {16, 12000, 40, 2.0, 1.3, 1.1, -64, -2.5, 60},  // 8 track 7.5 ips: mid / bass tilt
    };
    return t[static_cast<int>(clampd(i, 0, 9))];
  }

  static inline void scale(double* x, double g) {
    x[0] *= g;
    x[1] *= g;
  }
  static inline void both(double* x, LadderShelf& f) {
    x[0] = f.tick(0, x[0]);
    x[1] = f.tick(1, x[1]);
  }
  inline void stage(double* x, bool isTube) {
    if (isTube) {
      if (!tubeOn_) return;
      x[0] = tubeTick(0, x[0]);
      x[1] = tubeTick(1, x[1]);
    } else {
      if (!tapeOn_) return;
      x[0] = tapeTick(0, x[0]);
      x[1] = tapeTick(1, x[1]);
    }
  }

  inline double tubeTick(int c, double x) {
    const TubeModel& M = *tubeM_;
    BiState* s = tubeS_[c];
    const double u = s[0].tick(tubePre_, x) * tubeLift_;
    const double e = tubeEnv_[c].tick(u);
    const double g = M.drive * tubePush_;
    const double b = tubeBias_ - tubeBiasAmt_ * 0.6 * std::min(e * g, 1.5);  // the operating point moves with level
    const double v = g * u + b;
    const double fv = v >= 0 ? M.kp * std::tanh(v / M.kp) : tubeKn_ * std::tanh(v / tubeKn_);
    const double fb = b >= 0 ? M.kp * std::tanh(b / M.kp) : tubeKn_ * std::tanh(b / tubeKn_);
    const double nl = (fv - fb) * tubeNorm_ / (1.0 + M.sag * e * g);
    pRes_ += vuA_ * ((nl - u) * (nl - u) * tubeAmt_ * tubeAmt_ - pRes_ * 0.5);
    pSig_ += vuA_ * (u * u - pSig_ * 0.5);
    double y = nl;
    tubeDc_[c] += dcA_ * (y - tubeDc_[c]);
    y -= tubeDc_[c];
    y = s[1].tick(tubePost_, y / tubeLift_);
    y = s[2].tick(tubeTilt_, y);
    return x + tubeAmt_ * (y - x);
  }

  inline double tapeTick(int c, double x) {
    const TapeModel& M = *tapeM_;
    BiState* s = tapeS_[c];
    double u = s[0].tick(tapeHp_, x);
    u = s[1].tick(tapeBump_, u);
    const double e = tapeEnv_[c].tick(u);
    const double g = M.drive * tapePush_;
    double v = g * u;
    if (tapeBiasAmt_ > 0) {
      const double q = v / 0.08;
      v -= tapeBiasAmt_ * 0.35 * v / (1.0 + q * q);  // under-biased: crossover distortion on quiet signal
    }
    double y = std::tanh(v) / g;
    pRes_ += vuA_ * ((y - u) * (y - u) * tapeAmt_ * tapeAmt_ - pRes_ * 0.5);
    pSig_ += vuA_ * (u * u - pSig_ * 0.5);
    tapeHf_[c] += hfA_ * (y - tapeHf_[c]);
    y -= std::min(0.85, M.hfSat * e * g * 0.5) * (y - tapeHf_[c]);  // highs fold away as level rises
    y = s[2].tick(tapeLp_, y);
    y = s[3].tick(tapeTilt_, y);
    return x + tapeAmt_ * (y - x);
  }

  /** Returns the gain to apply. level is linear, at the model's calibrated level. */
  inline double opto(double level) {
    const double lv = level * optoPre_;
    optoEnv_ += (lv > optoEnv_ ? optoAtt_ : lerp(optoRelFast_, optoRelSlow_, optoMem_)) * (lv - optoEnv_);
    const double db = optoEnv_ > 1e-7 ? 8.685889638065035 * std::log(optoEnv_) : -140.0;
    const double over = db - optoThr_;
    const double knee = 10.0;
    double amt = over <= -knee / 2 ? 0 : (over >= knee / 2 ? over : (over + knee / 2) * (over + knee / 2) / (2 * knee));
    double gr = amt * optoSlope_;
    if (optoCap_ > 0) gr = optoCap_ * (1.0 - std::exp(-gr / optoCap_));  // the cell runs out of reduction
    optoMem_ += memA_ * (std::min(gr / 12.0, 1.0) - optoMem_);
    optoGr_ = gr * optoBlend_;
    const double wet = optoPre_ * std::exp(-gr * 0.115129254649702) * optoMakeup_;
    return 1.0 + optoBlend_ * (wet - 1.0);
  }

  enum { kDrv, kCal, kTb, kTp, kTbbi, kTpbi, kTbn, kTpn, kOg, kOa, kMix, kF0, kE0 = kF0 + 8, kSm = kE0 + 8 };

  void control() {
    static const int src[kSm] = {DRV, CAL, TB, TP, TBBI, TPBI, TBN, TPN, OG, OA, MIX, FTL, FFL, FRSL, FSL, FFH, FRSH, FSH, FTRM, ETL, EFL, ERSL, ESL, EFH, ERSH, ESH, ETRM};
    bool fMoved = false, eMoved = false;
    for (int i = 0; i < kSm; ++i) {
      const bool isLog = info().params[src[i]].flags & kLog;
      const double t = isLog ? std::log(v_[src[i]]) : v_[src[i]];
      bool moved = true;
      if (snap_)
        sm_[i].snap(t);
      else
        moved = sm_[i].step(t);
      if (moved && i >= kF0 && i < kE0) fMoved = true;
      if (moved && i >= kE0) eMoved = true;
    }
    if (fMoved) filter_.design(settings(kF0), false, false, sr_);
    if (eMoved) {
      const auto s = settings(kE0);
      emph_.design(s, true, false, sr_);
      deemph_.design(s, true, true, sr_);
    }

    inGain_ = dbToLin(sm_[kDrv].y * 0.18 + sm_[kCal].y + 6.0);  // drive: +/-18 dB into the model, taken back out after
    // 0..100 % blends the stage in; above that the stage is driven harder (up to 2.5x at 200 %)
    const double ta = sm_[kTb].y / 100.0, pa = sm_[kTp].y / 100.0;
    tubeAmt_ = std::min(ta, 1.0);
    tapeAmt_ = std::min(pa, 1.0);
    tubePush_ = ta > 1.0 ? 1.0 + 1.5 * (ta - 1.0) : 1.0;
    tapePush_ = pa > 1.0 ? 1.0 + 1.5 * (pa - 1.0) : 1.0;
    tubeBiasAmt_ = sm_[kTbbi].y / 100.0;
    tapeBiasAmt_ = sm_[kTpbi].y / 100.0;
    outGain_ = dbToLin(sm_[kOg].y);
    mix_ = sm_[kMix].y / 100.0;

    const int tm = static_cast<int>(v_[TBM]), pm = static_cast<int>(v_[TPM]);
    if (snap_ || tm != tubeIdx_) {
      tubeIdx_ = tm;
      tubeM_ = &tube(tm);
      tubePre_ = shelf1(160.0, -tubeM_->bassDb, sr_);
      tubePost_ = shelf1(160.0, tubeM_->bassDb, sr_);
      tubeLift_ = dbToLin(tubeM_->bassDb);
      tubeTilt_ = shelf1(3000.0, tubeM_->tiltDb, sr_);
    }
    if (snap_ || pm != tapeIdx_ || tapeBiasAmt_ != tapeBiasDesigned_) {
      tapeIdx_ = pm;
      tapeBiasDesigned_ = tapeBiasAmt_;
      tapeM_ = &tape(pm);
      tapeHp_ = highpass2(tapeM_->lo, 0.7071, sr_);
      tapeBump_ = peak(tapeM_->bumpHz, 1.2, tapeM_->bumpDb, sr_);
      tapeLp_ = lowpass2(tapeM_->hi, 0.62, sr_);
      tapeTilt_ = shelf1(2500.0, tapeM_->tiltDb + 3.0 * tapeBiasAmt_, sr_);
    }
    const TubeModel& T = *tubeM_;
    tubeBias_ = T.bias + 0.35 * tubeBiasAmt_;
    tubeKn_ = T.kn * (1.0 - 0.6 * tubeBiasAmt_);
    const double ch = std::cosh(tubeBias_ / T.kp);
    tubeNorm_ = ch * ch / (T.drive * tubePush_);  // unity small-signal gain at the resting bias

    const double tn = sm_[kTbn].y / 100.0, pn = sm_[kTpn].y / 100.0;
    tubeNoise_ = tn > 0 ? dbToLin(-84.0 + 40.0 * tn) * 6.0 : 0.0;
    tapeNoise_ = pn > 0 ? dbToLin(tapeM_->noiseDb + (pn * 100.0 - 70.0) * 0.6) * 4.0 : 0.0;
    const int ac = static_cast<int>(v_[ACPF]);
    humInc_ = 2 * kPi * (ac == 1 ? 60.0 : (ac == 2 ? 50.0 : tapeM_->hum)) / sr_;

    // opto cell
    const bool limit = v_[OM] > 0.5;
    const double oa = sm_[kOa].y / 100.0;
    optoBlend_ = std::min(oa, 1.0);
    const double extraDb = std::max(oa - 1.0, 0.0) * 12.0;
    const double ratio = limit ? 12.0 : 3.0;
    optoPre_ = dbToLin(extraDb);
    optoThr_ = limit ? -14.0 : -24.0;
    optoSlope_ = 1.0 - 1.0 / ratio;
    optoCap_ = limit ? 0.0 : 14.0;
    optoMakeup_ = dbToLin((limit ? 2.0 : 4.0) - extraDb / ratio);  // extra drive is level-matched
    optoAtt_ = 1.0 - std::exp(-1.0 / ((limit ? 0.0004 : 0.012) * sr_));
    optoRelFast_ = 1.0 - std::exp(-1.0 / ((limit ? 0.012 : 0.08) * sr_));
    optoRelSlow_ = 1.0 - std::exp(-1.0 / ((limit ? 0.09 : 0.8) * sr_));

    tubeOn_ = v_[TBOO] > 0.5;
    tapeOn_ = v_[TPOO] > 0.5;
    optoOn_ = v_[OPOO] > 0.5 && oa > 0;
    filterOn_ = v_[FLOO] > 0.5;
    emphOn_ = v_[EMOO] > 0.5;
    tubeFirst_ = v_[TTO] < 0.5;
    filterPos_ = static_cast<int>(v_[FLP]);
    optoPos_ = static_cast<int>(v_[OP]);
    outPre_ = v_[OGP] > 0.5;
    snap_ = false;
  }

  LadderShelf::Settings settings(int base) const {
    LadderShelf::Settings s;
    s.tilt = sm_[base].y;
    s.fLow = std::exp(sm_[base + 1].y);
    s.resLow = sm_[base + 2].y;
    s.slopeLow = sm_[base + 3].y / 100.0;
    s.fHigh = std::exp(sm_[base + 4].y);
    s.resHigh = sm_[base + 5].y;
    s.slopeHigh = sm_[base + 6].y / 100.0;
    s.trim = sm_[base + 7].y;
    return s;
  }

  double sr_ = 48000;
  double v_[kNum] = {};
  Smooth sm_[kSm];
  int phase_ = 0;
  bool snap_ = true;
  LadderShelf filter_, emph_, deemph_;

  const TubeModel* tubeM_ = &tube(0);
  const TapeModel* tapeM_ = &tape(0);
  int tubeIdx_ = -1, tapeIdx_ = -1;
  BiCoef tubePre_, tubePost_, tubeTilt_, tapeHp_, tapeBump_, tapeLp_, tapeTilt_, hissCoef_;
  BiState tubeS_[2][3], tapeS_[2][4], hissS_[2];
  Env tubeEnv_[2], tapeEnv_[2];
  double tubeDc_[2] = {0, 0}, tapeHf_[2] = {0, 0}, pink_[2] = {0, 0};
  double tubePush_ = 1, tapePush_ = 1, tubeLift_ = 1, tubeBias_ = 0, tubeKn_ = 1, tubeNorm_ = 1, tubeAmt_ = 1, tapeAmt_ = 1, tubeBiasAmt_ = 0, tapeBiasAmt_ = 0, tapeBiasDesigned_ = -1;
  double tubeNoise_ = 0, tapeNoise_ = 0, humPhase_ = 0, humInc_ = 0;
  double dcA_ = 0, hfA_ = 0, pinkA_ = 0, memA_ = 0, vuA_ = 0;
  Rng rng_[4];

  double optoEnv_ = 0, optoMem_ = 0, optoGr_ = 0, optoBlend_ = 0, optoPre_ = 1, optoThr_ = -24, optoSlope_ = 0.667, optoCap_ = 14, optoMakeup_ = 1;
  double optoAtt_ = 0, optoRelFast_ = 0, optoRelSlow_ = 0;

  double inGain_ = 1, outGain_ = 1, mix_ = 1;
  bool tubeOn_ = true, tapeOn_ = true, optoOn_ = false, filterOn_ = true, emphOn_ = true, tubeFirst_ = true, outPre_ = false;
  int filterPos_ = 0, optoPos_ = 2;
  double pRes_ = 0, pSig_ = 0, pOut_ = 0;
  std::atomic<float> meter_{0};
};

}  // namespace pp
