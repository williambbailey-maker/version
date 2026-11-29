// The Loop Lab effect's controls and how they map onto the processing
// stages. This mirrors src/engine/booster.ts function for function; the
// generated golden values in tests/Golden.h hold the two together.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace looplab {

enum class LoFiType { analog = 0, digital90 = 1, digital80 = 2 };

struct BoostParams {
  float input = 0;        // dB, before compression
  float comp = 50;        // 0..100 compression amount
  float attack = 1;       // time constant multiplier
  float release = 1;      // time constant multiplier
  float lofi = 50;        // 0..100 lo-fi amount
  float crunch = 0;       // 0..100 harmonic distortion
  LoFiType type = LoFiType::analog;
  float wow = 15;         // 0..100 wow and flutter depth
  float wowMix = 100;     // 0..100 wet share of the wow stage
  float wowSpeed = 33.3f; // 33.3, 45 or 78 rpm
  float output = 0;       // dB, after compression
  float mix = 100;        // 0..100 master mix
  float ref = -18;        // digital reference level, dB
};

inline double clampd(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }

struct CompressorSettings { double threshold, ratio, knee, attack, release; };

inline CompressorSettings compressorSettings(const BoostParams& p) {
  const double c = clampd(p.comp, 0, 100) / 100;
  return {
      -6 - 42 * c,
      2 + 18 * c,
      12 - 8 * c,
      clampd(0.003 * p.attack, 0.0005, 0.1),
      clampd(0.12 * p.release, 0.02, 1),
  };
}

/** The waveshaper transfer curve (odd symmetric), 1024 points across -1..1. */
inline std::vector<float> shaperCurve(const BoostParams& p, int n = 1024) {
  const double amount = clampd(p.lofi, 0, 100) / 100;
  const double crunch = clampd(p.crunch, 0, 100) / 100;
  const double drive = 1 + amount * 7;
  const double hard = p.type == LoFiType::digital80 ? 0.8 : p.type == LoFiType::digital90 ? 0.5 : crunch * 0.6;
  std::vector<float> curve(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const double x = (static_cast<double>(i) / (n - 1)) * 2 - 1;
    const double soft = std::tanh(drive * x) / std::tanh(drive);
    const double clipped = clampd(x * drive * 0.7, -1, 1);
    curve[static_cast<size_t>(i)] = static_cast<float>(soft * (1 - hard) + clipped * hard);
  }
  return curve;
}

inline double lowpassHz(const BoostParams& p) {
  const double amount = clampd(p.lofi, 0, 100) / 100;
  const double ceiling = p.type == LoFiType::digital80 ? 7000 : p.type == LoFiType::digital90 ? 11000 : 18000;
  return ceiling - (ceiling - 3500) * amount * 0.75;
}

struct WowSettings { double wowHz, flutterHz, wowDepth, flutterDepth, base, wet; };

inline WowSettings wowSettings(const BoostParams& p) {
  const double depth = clampd(p.wow, 0, 100) / 100;
  return {p.wowSpeed / 60.0, 6.5, depth * 0.0025, depth * 0.00025, 0.008, depth == 0 ? 0 : clampd(p.wowMix, 0, 100) / 100};
}

struct IoGains { double pre, post; };

inline IoGains ioGains(const BoostParams& p) {
  const double shift = -18 - p.ref;
  return {dbToGain(p.input + shift), dbToGain(p.output - shift)};
}

}  // namespace looplab
