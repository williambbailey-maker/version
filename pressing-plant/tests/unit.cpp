// Pressing Plant DSP tests. Plain C++, no JUCE. Returns non-zero on failure.
#include <cstdio>
#include <memory>
#include <vector>

#include "../dsp/Iron.h"
#include "../dsp/Seesaw.h"
#include "../dsp/Shell.h"
#include "../dsp/Throw.h"
#include "../dsp/ValveReel.h"

static int failures = 0;
#define CHECK(cond, ...)                 \
  do {                                   \
    if (!(cond)) {                       \
      ++failures;                        \
      std::printf("FAIL  " __VA_ARGS__); \
      std::printf("\n");                 \
    }                                    \
  } while (0)

static void signal(std::vector<float>& l, std::vector<float>& r, double sr) {
  pp::Rng rng;
  rng.seed(77);
  for (size_t i = 0; i < l.size(); ++i) {
    const double t = i / sr;
    const double burst = std::fmod(t, 0.25) < 0.08 ? 1.0 : 0.2;
    l[i] = static_cast<float>(burst * (0.45 * std::sin(2 * pp::kPi * 97.0 * t) + 0.2 * std::sin(2 * pp::kPi * 1730.0 * t)) + 0.05 * rng.uni());
    r[i] = static_cast<float>(burst * (0.4 * std::sin(2 * pp::kPi * 131.0 * t) + 0.15 * std::sin(2 * pp::kPi * 3100.0 * t)) + 0.05 * rng.uni());
  }
}

static uint64_t hashOf(const std::vector<float>& a, const std::vector<float>& b) {
  uint64_t h = 1469598103934665603ull;
  auto mixIn = [&](const std::vector<float>& v) {
    for (float f : v) {
      uint32_t u;
      std::memcpy(&u, &f, 4);
      h = (h ^ u) * 1099511628211ull;
    }
  };
  mixIn(a);
  mixIn(b);
  return h;
}

template <class D>
static uint64_t render(const char* settings, double sr, int block, int frames, double* rmsOut = nullptr, bool* finite = nullptr, int channels = 2) {
  auto shell = std::make_unique<pp::Shell<D>>();
  double v[pp::Shell<D>::kMaxParams];
  pp::parseSettings(D::info(), settings, v);
  shell->setParams(v);
  shell->prepare(sr);
  std::vector<float> l(frames), r(frames);
  signal(l, r, sr);
  pp::HostInfo host;
  for (int i = 0; i < frames; i += block) {
    float* io[2] = {l.data() + i, r.data() + i};
    shell->process(io, channels, nullptr, 0, std::min(block, frames - i), host);
  }
  double p = 0;
  bool ok = true;
  for (int i = 0; i < frames; ++i) {
    p += l[i] * l[i];
    ok = ok && std::isfinite(l[i]) && std::isfinite(r[i]) && std::abs(l[i]) < 16.f;
  }
  if (rmsOut) *rmsOut = std::sqrt(p / frames);
  if (finite) *finite = ok;
  return hashOf(l, r);
}

template <class D>
static void common(const char* const* extra, int numExtra) {
  const auto& info = D::info();
  const char* name = info.name;

  // every preset key is known, and settings survive a round trip
  for (int i = 0; i < info.numPresets; ++i) {
    int keys = 0;
    for (const char* p = info.presets[i].settings; *p; ++p) keys += (*p == '=');
    double v[96], w[96];
    const int applied = pp::parseSettings(info, info.presets[i].settings, v);
    CHECK(applied == keys, "%s preset '%s': %d of %d keys recognised", name, info.presets[i].name, applied, keys);
    const std::string s = pp::formatSettings(info, v);
    pp::parseSettings(info, s.c_str(), w);
    bool same = true;
    for (int k = 0; k < info.numParams; ++k) same = same && std::abs(v[k] - w[k]) < 1e-6;
    CHECK(same, "%s preset '%s' does not round-trip: %s", name, info.presets[i].name, s.c_str());
  }
  // unique keys
  for (int a = 0; a < info.numParams; ++a)
    for (int b = a + 1; b < info.numParams; ++b) CHECK(std::strcmp(info.params[a].key, info.params[b].key) != 0, "%s duplicate key %s", name, info.params[a].key);

  std::vector<const char*> sets;
  for (int i = 0; i < info.numPresets; ++i) sets.push_back(info.presets[i].settings);
  for (int i = 0; i < numExtra; ++i) sets.push_back(extra[i]);

  for (const char* s : sets) {
    // any block size gives identical output
    const int frames = 30000;
    const uint64_t ref = render<D>(s, 48000, 512, frames);
    for (int block : {1, 37, 128, 4096}) CHECK(render<D>(s, 48000, block, frames) == ref, "%s [%s] block size %d differs", name, s, block);
    // every sample rate a host may ask for: finite, bounded, not silent
    for (double sr : {22050.0, 44100.0, 96000.0, 192000.0}) {
      double rms = 0;
      bool finite = false;
      render<D>(s, sr, 256, static_cast<int>(sr * 1.2), &rms, &finite);
      CHECK(finite, "%s [%s] not finite or unbounded at %.0f Hz", name, s, sr);
      CHECK(rms > 1e-4, "%s [%s] silent at %.0f Hz", name, s, sr);
    }
    // mono runs
    bool finite = false;
    render<D>(s, 48000, 256, 8000, nullptr, &finite, 1);
    CHECK(finite, "%s [%s] mono not finite", name, s);
  }

  // master off is bit-transparent
  {
    auto shell = std::make_unique<pp::Shell<D>>();
    double v[96];
    pp::parseSettings(info, sets.size() > 1 ? sets[1] : "", v);
    shell->setParams(v);
    shell->setOn(false);
    shell->prepare(48000);
    std::vector<float> l(4000), r(4000), l0, r0;
    signal(l, r, 48000);
    l0 = l;
    r0 = r;
    float* io[2] = {l.data(), r.data()};
    shell->process(io, 2, nullptr, 0, 4000, pp::HostInfo{});
    CHECK(std::memcmp(l.data(), l0.data(), 4000 * 4) == 0 && std::memcmp(r.data(), r0.data(), 4000 * 4) == 0, "%s off is not bit-transparent", name);
    // turning it on and back off returns to transparent, with no jump at the switch
    shell->setOn(true);
    shell->process(io, 2, nullptr, 0, 4000, pp::HostInfo{});
    shell->setOn(false);
    signal(l, r, 48000);
    shell->process(io, 2, nullptr, 0, 4000, pp::HostInfo{});
    signal(l, r, 48000);
    l0 = l;
    shell->process(io, 2, nullptr, 0, 4000, pp::HostInfo{});
    CHECK(std::memcmp(l.data(), l0.data(), 4000 * 4) == 0, "%s does not return to transparent", name);
  }
  // silence in, silence out at the defaults
  {
    auto shell = std::make_unique<pp::Shell<D>>();
    shell->prepare(48000);
    std::vector<float> l(8000, 0.f), r(8000, 0.f);
    float* io[2] = {l.data(), r.data()};
    shell->process(io, 2, nullptr, 0, 8000, pp::HostInfo{});
    float peak = 0;
    for (float f : l) peak = std::max(peak, std::abs(f));
    CHECK(peak < 1e-6f, "%s makes sound from silence at defaults (%g)", name, peak);
  }
  CHECK(std::make_unique<pp::Shell<D>>()->latency() == 0, "%s reports latency", name);
  std::printf("ok    %s: %d settings checked\n", name, static_cast<int>(sets.size()));
}

/** Steady-state gain in dB of a sine through a plugin. */
template <class D>
static double gainAt(const char* settings, double f, double dbfs = -20.0, double sr = 48000) {
  auto shell = std::make_unique<pp::Shell<D>>();
  double v[96];
  pp::parseSettings(D::info(), settings, v);
  shell->setParams(v);
  shell->prepare(sr);
  const int n = static_cast<int>(sr);
  std::vector<float> l(n), r(n);
  const double a = pp::dbToLin(dbfs);
  for (int i = 0; i < n; ++i) l[i] = r[i] = static_cast<float>(a * std::sin(2 * pp::kPi * f * i / sr));
  float* io[2] = {l.data(), r.data()};
  shell->process(io, 2, nullptr, 0, n, pp::HostInfo{});
  double re = 0, im = 0;
  for (int i = n / 2; i < n; ++i) {
    re += l[i] * std::cos(2 * pp::kPi * f * i / sr);
    im += l[i] * std::sin(2 * pp::kPi * f * i / sr);
  }
  return pp::linToDb(2 * std::sqrt(re * re + im * im) / (n / 2) / a);
}

int main() {
  {
    const char* extra[] = {"tg=12&tlm=1&frl=120&fsl=21&frsl=6&frh=6000&fsh=45&frsh=9", "tg=-9&tlm=3&fll=1&frl=200", "tg=5&tlm=2&flh=1&frh=3000"};
    common<pp::Seesaw>(extra, 3);
    // slope law: 2 x 16.5 dB spread over 10 Hz .. 24 kHz is about -3 dB per octave
    const double a = gainAt<pp::Seesaw>("tg=-16.5&trl=10&trh=24000&tlm=2", 100), b = gainAt<pp::Seesaw>("tg=-16.5&trl=10&trh=24000&tlm=2", 3200);
    CHECK(std::abs((b - a) / 5.0 + 2.94) < 0.25, "Seesaw slope is %.2f dB/oct, expected about -2.94", (b - a) / 5.0);
    // Standard mode: equal and opposite
    CHECK(std::abs(gainAt<pp::Seesaw>("tg=6&tlm=1", 20000, -20, 96000) - 5.6) < 0.8, "Seesaw standard treble %.2f", gainAt<pp::Seesaw>("tg=6&tlm=1", 20000, -20, 96000));
    CHECK(std::abs(gainAt<pp::Seesaw>("tg=6&tlm=1", 20) + 5.0) < 1.2, "Seesaw standard bass %.2f", gainAt<pp::Seesaw>("tg=6&tlm=1", 20));
    // Treble mode leaves the bass alone; Bass mode leaves the treble alone
    CHECK(std::abs(gainAt<pp::Seesaw>("tg=6&trl=200&trh=2000&tlm=2", 20)) < 0.6, "Seesaw treble mode moved the bass");
    CHECK(std::abs(gainAt<pp::Seesaw>("tg=6&trl=200&trh=2000&tlm=3", 18000)) < 0.6, "Seesaw bass mode moved the treble");
    // cuts: -3 dB at the corner whatever the slope, and the slope asked for
    for (double slope : {6.0, 12.0, 24.0, 48.0}) {
      char s[64];
      std::snprintf(s, sizeof s, "frl=500&fsl=%g", slope);
      CHECK(std::abs(gainAt<pp::Seesaw>(s, 500) + 3.01) < 0.1, "Seesaw low cut corner at %g dB/oct: %.2f", slope, gainAt<pp::Seesaw>(s, 500));
      const double oct = gainAt<pp::Seesaw>(s, 125) - gainAt<pp::Seesaw>(s, 62.5);
      CHECK(std::abs(oct - slope) < 0.5, "Seesaw low cut slope %.2f, expected %g", oct, slope);
    }
    CHECK(std::abs(gainAt<pp::Seesaw>("frl=500&frsl=6", 500) - 2.99) < 0.2, "Seesaw resonance");
    CHECK(std::abs(gainAt<pp::Seesaw>("", 1000)) < 1e-6, "Seesaw default is not flat");
  }
  {
    const char* extra[] = {"th=-24&rt=0&co=200&wm=-100&cat=0.125&cre=0.125&mix=50&out=-3", "th=-12&scl=1&scf=200&sct=6", "th=-30&lm=1&lsg=-18&la=0"};
    common<pp::Iron>(extra, 3);
    CHECK(std::abs(pp::Iron::autoGainDb(-20, 20, 0) - 19.0) < 1e-9, "Iron auto gain");
    CHECK(pp::Iron::autoGainDb(-20, 20, -20) == 0.0, "Iron auto gain off at -20");
    // static curve: 12 dB over a -18 dB threshold at 20:1 is about 11.4 dB of reduction
    const double g = gainAt<pp::Iron>("th=-18&co=0&auto=-20", 1000, -6);
    CHECK(std::abs(g + 11.2) < 0.8, "Iron reduction %.2f dB, expected about -11.2", g);
    const double g2 = gainAt<pp::Iron>("th=-18&co=0&auto=-20&rt=0", 1000, -6);
    CHECK(std::abs(g2 + 5.9) < 0.6, "Iron 2:1 reduction %.2f dB, expected about -5.9", g2);
    CHECK(std::abs(gainAt<pp::Iron>("co=0", 1000, -20)) < 0.01, "Iron is not clean at color 0 below threshold");
    CHECK(std::abs(gainAt<pp::Iron>("th=-18&mix=0", 1000, -6)) < 1e-6, "Iron mix 0 is not dry");
  }
  {
    const char* extra[] = {"drv=100&tb=200&tp=200&tbm=5&tpm=6&tbbi=100&tpbi=100&tbn=100&tpn=100", "oa=200&om=1&op=3&tto=1&flp=1&fsl=-100&fsh=-100&frsl=12&ogp=1&mix=60",
                           "etl=18&esl=100&esh=-100&ersl=12&ersh=-12&etrm=-6&oa=100&op=0&acpf=2&tpn=70"};
    common<pp::ValveReel>(extra, 3);
    // the emphasis pair cancels: with the saturators off, the most extreme emphasis is still flat
    for (double f : {40.0, 125.0, 1000.0, 4000.0, 15000.0})
      CHECK(std::abs(gainAt<pp::ValveReel>("tboo=0&tpoo=0&etl=18&esl=100&esh=-100&ersl=20&ersh=-20&etrm=9", f)) < 1e-4, "Valve & Reel emphasis is not flat at %.0f Hz", f);
    // amounts at zero are clean, small signals pass at unity, drive is level-compensated
    CHECK(std::abs(gainAt<pp::ValveReel>("tb=0&tp=0", 1000)) < 1e-6, "Valve & Reel amounts 0 not clean");
    CHECK(std::abs(gainAt<pp::ValveReel>("", 1000, -40)) < 0.1, "Valve & Reel small-signal gain %.3f", gainAt<pp::ValveReel>("", 1000, -40));
    CHECK(std::abs(gainAt<pp::ValveReel>("drv=-100", 1000, -30)) < 0.1, "Valve & Reel drive not compensated");
    // tone filter: full low cut is 12 dB/oct below the corner
    const double oct = gainAt<pp::ValveReel>("tboo=0&tpoo=0&fsl=-100", 31.25) - gainAt<pp::ValveReel>("tboo=0&tpoo=0&fsl=-100", 15.625);
    CHECK(std::abs(oct - 12.0) < 0.7, "Valve & Reel low cut slope %.2f", oct);
    CHECK(std::abs(gainAt<pp::ValveReel>("tboo=0&tpoo=0&fsl=100", 20) - 18.0) < 0.7, "Valve & Reel low shelf boost");
  }
  {
    const char* extra[] = {"fb=120&mix=100&pong=2&tapew=200&tapelf=200&fa=100&ff=20", "sa=100&sp-ad=1&shold=1&panbi=100&pansp=100&dryp=-50", "hold=1&g-oo=0&t-mo=2&t-ms=40&aq=0&bq=0&panl=0&bim=2",
                           "kall=1", "kfb=1&t-mul-m=1&t-mul-c=0.25&t-mo=1&t-bpm=174&g-mo=1"};
    common<pp::Throw>(extra, 5);
    // times: 900 with the dotted-eighth button snaps to 750; at 120 bpm that is 375 ms
    pp::Throw t;
    double v[96];
    pp::parseSettings(pp::Throw::info(), "t-mo=1&aqd8=1&bq=0", v);
    t.prepare(48000);
    t.setParams(v);
    t.reset();
    double l[64] = {0}, r[64] = {0};
    t.process(l, r, nullptr, nullptr, 64, pp::HostInfo{});
    CHECK(std::abs(t.targetSeconds(0) - 0.375) < 1e-9, "Throw A time %.4f s, expected 0.375", t.targetSeconds(0));
    CHECK(std::abs(t.targetSeconds(1) - 0.25) < 1e-9, "Throw B time %.4f s, expected 0.25", t.targetSeconds(1));
    // host tempo is followed in BPM Sync
    pp::HostInfo host;
    host.bpm = 60;
    host.hasBpm = true;
    pp::parseSettings(pp::Throw::info(), "aq=0&at=500", v);
    t.setParams(v);
    t.reset();
    t.process(l, r, nullptr, nullptr, 64, host);
    CHECK(std::abs(t.targetSeconds(0) - 0.5) < 1e-9, "Throw host tempo: %.4f s", t.targetSeconds(0));
    // an impulse comes back after the delay time, on the panned side
    pp::parseSettings(pp::Throw::info(), "t-mo=2&t-ms=100&at=500&aq=0&bq=0&boo=0&fb=0&mix=100&tapeoo=0&foo=0", v);
    t.setParams(v);
    t.reset();
    std::vector<double> a(6000, 0.0), b(6000, 0.0);
    a[0] = 1.0;
    t.process(a.data(), b.data(), nullptr, nullptr, 6000, pp::HostInfo{});
    int peakAt = 0;
    for (int i = 0; i < 6000; ++i)
      if (std::abs(a[i]) > std::abs(a[peakAt])) peakAt = i;
    CHECK(std::abs(peakAt - 2400) <= 1, "Throw echo at %d samples, expected 2400", peakAt);
    CHECK(std::abs(a[peakAt]) > 0.9, "Throw echo level %.3f", a[peakAt]);
    // feedback above 100 % stays bounded by the loop limiter
    double rms = 0;
    bool finite = false;
    render<pp::Throw>("fb=120&mix=100&t-mo=2&t-ms=50&aq=0&bq=0", 48000, 256, 480000, &rms, &finite);
    CHECK(finite && rms < 2.0, "Throw runaway feedback is not bounded (rms %.2f)", rms);
  }
  if (failures) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all tests passed\n");
  return 0;
}
