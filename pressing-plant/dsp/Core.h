// Pressing Plant: shared building blocks. Plain C++17, no dependencies.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace pp {

constexpr double kPi = 3.14159265358979323846;
constexpr int kControlInterval = 16;  // frames between control-rate updates, counted across calls

inline double dbToLin(double db) { return std::pow(10.0, db / 20.0); }
inline double linToDb(double g) { return 20.0 * std::log10(std::max(g, 1e-12)); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }

// ---- parameter tables -----------------------------------------------------------------

enum ParamType { kFloat, kChoice, kBool };
enum ParamFlags {
  kPrimary = 1,   // drawn large, on the front row
  kLog = 2,       // frequency / time style control
  kTopology = 4,  // changes routing: the shell dips the output briefly while it switches
  kMomentary = 8  // performance button
};

struct ParamDef {
  const char* key;      // settings-string key and host parameter ID
  const char* name;
  const char* section;
  ParamType type;
  double min, max, def, step;
  const char* unit;
  const char* choices;  // "A|B|C" for kChoice
  int flags;
};

struct Preset {
  const char* name;
  const char* settings;  // "key=value&key=value"; anything not named is at its default
};

struct PluginInfo {
  const char* name;
  const ParamDef* params;
  int numParams;
  const Preset* presets;
  int numPresets;
  bool sidechain;
  const char* meterLabel;  // nullptr = no meter
  double meterMax;
};

struct HostInfo {
  double bpm = 120.0;
  bool hasBpm = false;
};

inline double snapParam(const ParamDef& d, double v) {
  v = clampd(v, d.min, d.max);
  if (d.type != kFloat) return std::round(v);
  if (d.step > 0) v = d.min + std::round((v - d.min) / d.step) * d.step;
  return clampd(v, d.min, d.max);
}

inline int findParam(const PluginInfo& info, const char* key, size_t len) {
  for (int i = 0; i < info.numParams; ++i)
    if (std::strlen(info.params[i].key) == len && std::strncmp(info.params[i].key, key, len) == 0) return i;
  return -1;
}

inline void defaults(const PluginInfo& info, double* values) {
  for (int i = 0; i < info.numParams; ++i) values[i] = info.params[i].def;
}

/** Reads "k=v&k=v", the older "k:v/k:v", or "k:v k:v". Unknown keys are skipped.
    Values start from the defaults. Returns the number of keys applied. */
inline int parseSettings(const PluginInfo& info, const char* s, double* values) {
  defaults(info, values);
  int applied = 0;
  const char* p = s;
  while (*p) {
    while (*p == '&' || *p == '/' || *p == ' ' || *p == '?' || *p == '\n' || *p == '\t') ++p;
    const char* k = p;
    while (*p && *p != '=' && *p != ':' && *p != '&' && *p != '/' && *p != ' ') ++p;
    if (*p != '=' && *p != ':') continue;
    const size_t klen = static_cast<size_t>(p - k);
    ++p;
    char* end = nullptr;
    const double v = std::strtod(p, &end);
    if (end == p) continue;
    p = end;
    const int i = findParam(info, k, klen);
    if (i >= 0) {
      values[i] = snapParam(info.params[i], v);
      ++applied;
    }
  }
  return applied;
}

/** Only the values that differ from the defaults, as "k=v&k=v". */
inline std::string formatSettings(const PluginInfo& info, const double* values) {
  std::string out;
  char buf[64];
  for (int i = 0; i < info.numParams; ++i) {
    const auto& d = info.params[i];
    if (d.flags & kMomentary) continue;
    if (std::abs(values[i] - d.def) < 1e-9) continue;
    std::snprintf(buf, sizeof buf, "%s%s=%.6g", out.empty() ? "" : "&", d.key, values[i]);
    out += buf;
  }
  return out;
}

// ---- small utilities -----------------------------------------------------------------

/** One-pole smoother run at control rate. step() returns true while the value is moving. */
struct Smooth {
  double y = 0, a = 1;
  void setTime(double controlRate, double ms) { a = 1.0 - std::exp(-1.0 / (0.001 * ms * controlRate)); }
  void snap(double v) { y = v; }
  bool step(double target) {
    const double d = target - y;
    if (d == 0) return false;
    if (std::abs(d) < 1e-7 * (1.0 + std::abs(target))) {
      y = target;
      return true;
    }
    y += a * d;
    return true;
  }
};

/** Per-sample one-pole, for gains. */
struct Lag {
  double y = 0, a = 1;
  void setTime(double sr, double ms) { a = 1.0 - std::exp(-1.0 / (0.001 * ms * sr)); }
  inline double tick(double target) { return y += a * (target - y); }
};

struct Rng {
  uint32_t s = 0x9E3779B9u;
  void seed(uint32_t v) { s = v ? v : 1u; }
  inline double uni() {  // -1 .. 1
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<double>(static_cast<int32_t>(s)) * (1.0 / 2147483648.0);
  }
};

// ---- filters -----------------------------------------------------------------------

struct BiCoef {
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

struct BiState {
  double z1 = 0, z2 = 0;
  inline double tick(const BiCoef& c, double x) {
    const double y = c.b0 * x + z1;
    z1 = c.b1 * x - c.a1 * y + z2;
    z2 = c.b2 * x - c.a2 * y;
    return y;
  }
  void reset() { z1 = z2 = 0; }
};

inline double safeFreq(double f, double sr) { return clampd(f, 1.0, 0.49 * sr); }

inline BiCoef norm(double b0, double b1, double b2, double a0, double a1, double a2) {
  BiCoef c;
  c.b0 = b0 / a0;
  c.b1 = b1 / a0;
  c.b2 = b2 / a0;
  c.a1 = a1 / a0;
  c.a2 = a2 / a0;
  return c;
}

inline BiCoef lowpass2(double f, double q, double sr) {
  const double w = 2 * kPi * safeFreq(f, sr) / sr, cs = std::cos(w), al = std::sin(w) / (2 * q);
  return norm((1 - cs) / 2, 1 - cs, (1 - cs) / 2, 1 + al, -2 * cs, 1 - al);
}
inline BiCoef highpass2(double f, double q, double sr) {
  const double w = 2 * kPi * safeFreq(f, sr) / sr, cs = std::cos(w), al = std::sin(w) / (2 * q);
  return norm((1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + al, -2 * cs, 1 - al);
}
inline BiCoef lowpass1(double f, double sr) {
  const double k = std::tan(kPi * safeFreq(f, sr) / sr);
  return norm(k, k, 0, 1 + k, k - 1, 0);
}
inline BiCoef highpass1(double f, double sr) {
  const double k = std::tan(kPi * safeFreq(f, sr) / sr);
  return norm(1, -1, 0, 1 + k, k - 1, 0);
}
/** Bell. The response for -gainDb is the exact inverse when q is the same. */
inline BiCoef peak(double f, double q, double gainDb, double sr) {
  const double A = std::pow(10.0, gainDb / 40.0);
  const double w = 2 * kPi * safeFreq(f, sr) / sr, cs = std::cos(w), al = std::sin(w) / (2 * q);
  return norm(1 + al * A, -2 * cs, 1 - al * A, 1 + al / A, -2 * cs, 1 - al / A);
}
/** First-order shelf: 0 dB at DC, gainDb at the top, sqrt of that at f. Negating gainDb inverts it exactly. */
inline BiCoef shelf1(double f, double gainDb, double sr) {
  const double rA = std::pow(10.0, gainDb / 40.0);
  const double k = 1.0 / std::tan(kPi * clampd(f, 1.0, 0.45 * sr) / sr);
  return norm(rA * k + 1, 1 - rA * k, 0, k / rA + 1, 1 - k / rA, 0);
}
/** Tilt around f: -gainDb at DC, +gainDb at the top. */
inline BiCoef tilt1(double f, double gainDb, double sr) {
  BiCoef c = shelf1(f, 2 * gainDb, sr);
  const double g = dbToLin(-gainDb);
  c.b0 *= g;
  c.b1 *= g;
  return c;
}

/** Second-order shelf built from separate zero and pole corner frequencies (Butterworth pairs).
    low = true:  gain is (fz/fp)^2 at DC and 1 at the top. fz -> 0 gives a true 12 dB/oct low cut.
    low = false: gain is 1 at DC and (fp/fz)^2 at the top. fz -> Nyquist gives a true high cut. */
inline BiCoef shelf2zp(double fz, double fp, bool low, double sr) {
  const double r2 = std::sqrt(2.0);
  const double kp = std::tan(kPi * clampd(fp, 0.5, 0.49 * sr) / sr);
  if (low) {
    const double kz = std::tan(kPi * clampd(fz, 1e-4, 0.49 * sr) / sr);
    return norm(1 + r2 * kz + kz * kz, -2 + 2 * kz * kz, 1 - r2 * kz + kz * kz, 1 + r2 * kp + kp * kp, -2 + 2 * kp * kp, 1 - r2 * kp + kp * kp);
  }
  const double fzc = clampd(fz, 0.5, 0.49999 * sr);
  const double ikz = 1.0 / std::tan(kPi * fzc / sr);  // -> 0 at Nyquist
  const double s = kp * kp;
  return norm(s * (ikz * ikz + r2 * ikz + 1), s * (-2 * ikz * ikz + 2), s * (ikz * ikz - r2 * ikz + 1), 1 + r2 * kp + kp * kp, -2 + 2 * kp * kp,
              1 - r2 * kp + kp * kp);
}

/** Shelf of gainDb at corner f. anchorKnee keeps the knee of a cut at f, so a deep cut becomes a
    cut filter at f; otherwise the midpoint sits at f and negating gainDb gives the exact inverse. */
inline BiCoef shelf2(double f, double gainDb, bool low, bool anchorKnee, double sr) {
  const double r = std::pow(10.0, std::abs(gainDb) / 40.0);  // frequency ratio between zeros and poles
  double fz, fp;
  const bool cut = gainDb < 0;
  if (anchorKnee && cut) {
    fp = f;
    fz = low ? f / r : f * r;
  } else {
    const double h = std::sqrt(r);
    // low boost: fz > fp. low cut: fz < fp. high boost: fz < fp. high cut: fz > fp.
    const bool zAbove = (low != cut);
    fz = zAbove ? f * h : f / h;
    fp = zAbove ? f / h : f * h;
  }
  return shelf2zp(fz, fp, low, sr);
}

/** |H| of a biquad at frequency f. */
inline double magnitude(const BiCoef& c, double f, double sr) {
  const double w = 2 * kPi * f / sr;
  const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
  const double nr = c.b0 + c.b1 * c1 + c.b2 * c2, ni = -(c.b1 * s1 + c.b2 * s2);
  const double dr = 1 + c.a1 * c1 + c.a2 * c2, di = -(c.a1 * s1 + c.a2 * s2);
  return std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
}

/** Butterworth low or high cut of any whole order up to 16; -3 dB at f for every order. */
struct Butter {
  static constexpr int kMaxSections = 8;
  BiCoef c[kMaxSections];
  BiState s[2][kMaxSections];
  int sections = 0, order = 0;

  void design(int n, double f, bool highpass, double sr) {
    order = n;
    sections = 0;
    for (int k = 0; k < n / 2; ++k) {
      const double angle = (n & 1) ? kPi * (k + 1) / n : kPi * (2 * k + 1) / (2.0 * n);
      const double q = 1.0 / (2.0 * std::cos(angle));
      c[sections++] = highpass ? highpass2(f, q, sr) : lowpass2(f, q, sr);
    }
    if (n & 1) c[sections++] = highpass ? highpass1(f, sr) : lowpass1(f, sr);
  }
  inline double tick(int ch, double x) {
    for (int i = 0; i < sections; ++i) x = s[ch][i].tick(c[i], x);
    return x;
  }
  void reset() {
    for (auto& ch : s)
      for (auto& st : ch) st.reset();
  }
};

/** Cut filter with a continuous slope in dB/oct. Two Butterworth cascades of neighbouring order run
    side by side and are blended. They sit 45 degrees apart at the corner and 90 in the stop band, so
    the blend never notches (worst case about 0.7 dB at the corner). An optional bell adds resonance. */
struct VarSlope {
  Butter bank[2];  // an order lives in slot (order % 2), so crossing a whole order never moves state
  double w[2] = {1, 0};
  BiCoef res;
  BiState resState[2];
  bool hasRes = false, highpass = false;

  void design(double slopeDbOct, double f, double resDb, bool hp, double sr) {
    highpass = hp;
    const double n = clampd(slopeDbOct / 6.0, 1.0, 16.0);
    int m = static_cast<int>(std::floor(n));
    double frac = n - m;
    if (m >= 16) {
      m = 16;
      frac = 0;
    }
    const int a = m % 2, b = 1 - a;
    if (bank[a].order != m) bank[a].reset();
    bank[a].design(m, f, hp, sr);
    w[a] = 1.0 - frac;
    if (frac > 0) {
      if (bank[b].order != m + 1 || w[b] == 0) bank[b].reset();
      bank[b].design(m + 1, f, hp, sr);
      w[b] = frac;
    } else {
      w[b] = 0;
    }
    hasRes = std::abs(resDb) > 1e-4;
    if (hasRes) res = peak(f, 2.0, resDb, sr);
  }
  inline double tick(int ch, double x) {
    double y = 0;
    if (w[0] != 0) y += w[0] * bank[0].tick(ch, x);
    if (w[1] != 0) y += w[1] * bank[1].tick(ch, x);
    if (hasRes) y = resState[ch].tick(res, y);
    return y;
  }
  void reset() {
    bank[0].reset();
    bank[1].reset();
    bank[0].order = bank[1].order = 0;
    resState[0].reset();
    resState[1].reset();
  }
};

/** Low band + high band + tilt + trim, used as a tone filter and as an emphasis / de-emphasis pair.
    Slopes are -1..+1. In filter mode a negative slope deepens into a full cut; in emphasis mode it
    stays a shelf, and design(..., invert = true) gives the exact inverse response. */
struct LadderShelf {
  struct Settings {
    double tilt = 0, fLow = 125, resLow = 0, slopeLow = 0, fHigh = 4000, resHigh = 0, slopeHigh = 0, trim = 0;
  };
  BiCoef c[5];
  BiState s[2][5];
  double gain = 1;
  bool active[5] = {false, false, false, false, false};

  static double slopeToDb(double slope, bool emphasis) {
    if (emphasis || slope >= 0) return 18.0 * slope;
    const double t = std::min(-slope, 0.999);
    return std::max(-18.0 * t / (1.0 - t), -160.0);
  }

  void design(const Settings& p, bool emphasis, bool invert, double sr) {
    const double sign = invert ? -1.0 : 1.0;
    const double gl = sign * slopeToDb(p.slopeLow, emphasis), gh = sign * slopeToDb(p.slopeHigh, emphasis);
    active[0] = std::abs(p.tilt) > 1e-4;
    if (active[0]) c[0] = tilt1(700.0, sign * p.tilt, sr);
    active[1] = std::abs(gl) > 1e-4;
    if (active[1]) c[1] = shelf2(p.fLow, gl, true, !emphasis, sr);
    active[2] = std::abs(p.resLow) > 1e-4;
    if (active[2]) c[2] = peak(p.fLow, 2.5, sign * p.resLow, sr);
    active[3] = std::abs(gh) > 1e-4;
    if (active[3]) c[3] = shelf2(p.fHigh, gh, false, !emphasis, sr);
    active[4] = std::abs(p.resHigh) > 1e-4;
    if (active[4]) c[4] = peak(p.fHigh, 2.5, sign * p.resHigh, sr);
    gain = dbToLin(sign * p.trim);
  }
  inline double tick(int ch, double x) {
    for (int i = 0; i < 5; ++i)
      if (active[i]) x = s[ch][i].tick(c[i], x);
    return x * gain;
  }
  void reset() {
    for (auto& ch : s)
      for (auto& st : ch) st.reset();
  }
};

/** Envelope follower on |x| with separate attack and release. */
struct Env {
  double y = 0, aA = 1, aR = 1;
  void set(double sr, double attackMs, double releaseMs) {
    aA = 1.0 - std::exp(-1.0 / (0.001 * std::max(attackMs, 0.01) * sr));
    aR = 1.0 - std::exp(-1.0 / (0.001 * std::max(releaseMs, 0.01) * sr));
  }
  inline double tick(double x) {
    const double v = std::abs(x);
    y += (v > y ? aA : aR) * (v - y);
    return y;
  }
};

/** Soft limiter for feedback loops: linear below 0.7, bounded at 1.4. */
inline double loopLimit(double x) {
  const double a = std::abs(x);
  if (a <= 0.7) return x;
  const double y = 0.7 + 0.7 * std::tanh((a - 0.7) / 0.7);
  return x < 0 ? -y : y;
}

/** 4-point Hermite read from a circular float buffer whose size is a power of two. */
inline double hermiteRead(const float* buf, size_t mask, double pos) {
  const double fl = std::floor(pos);
  const double t = pos - fl;
  const size_t i = static_cast<size_t>(static_cast<int64_t>(fl)) & mask;
  const double xm = buf[(i - 1) & mask], x0 = buf[i], x1 = buf[(i + 1) & mask], x2 = buf[(i + 2) & mask];
  const double c = 0.5 * (x1 - xm), v = x0 - x1, w = c + v, a = w + v + 0.5 * (x2 - x0), b = w + a;
  return ((a * t - b) * t + c) * t + x0;
}

}  // namespace pp
