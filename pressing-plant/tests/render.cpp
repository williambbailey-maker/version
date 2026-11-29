// Runs raw audio through a plugin's DSP, for measurements.
//   pp_render <seesaw|iron|valve-reel|throw> "key=value&key=value" in.f32 out.f32 [sampleRate]
// Files are interleaved stereo 32-bit floats.
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "../dsp/Iron.h"
#include "../dsp/Seesaw.h"
#include "../dsp/Shell.h"
#include "../dsp/Throw.h"
#include "../dsp/ValveReel.h"

template <class D>
static void run(const char* settings, std::vector<float>& l, std::vector<float>& r, double sr) {
  auto shell = std::make_unique<pp::Shell<D>>();
  double v[pp::Shell<D>::kMaxParams];
  pp::parseSettings(D::info(), settings, v);
  shell->setParams(v);
  shell->prepare(sr);
  const int n = static_cast<int>(l.size());
  for (int i = 0; i < n; i += 512) {
    float* io[2] = {l.data() + i, r.data() + i};
    shell->process(io, 2, nullptr, 0, std::min(512, n - i), pp::HostInfo{});
  }
}

int main(int argc, char** argv) {
  if (argc < 5) {
    std::fprintf(stderr, "usage: pp_render <seesaw|iron|valve-reel|throw> settings in.f32 out.f32 [sampleRate]\n");
    return 2;
  }
  const std::string which = argv[1];
  const double sr = argc > 5 ? std::atof(argv[5]) : 48000.0;
  FILE* in = std::fopen(argv[3], "rb");
  if (!in) return 2;
  std::vector<float> l, r;
  float frame[2];
  while (std::fread(frame, sizeof(float), 2, in) == 2) {
    l.push_back(frame[0]);
    r.push_back(frame[1]);
  }
  std::fclose(in);
  if (which == "seesaw")
    run<pp::Seesaw>(argv[2], l, r, sr);
  else if (which == "iron")
    run<pp::Iron>(argv[2], l, r, sr);
  else if (which == "valve-reel")
    run<pp::ValveReel>(argv[2], l, r, sr);
  else if (which == "throw")
    run<pp::Throw>(argv[2], l, r, sr);
  else
    return 2;
  FILE* out = std::fopen(argv[4], "wb");
  if (!out) return 2;
  for (size_t i = 0; i < l.size(); ++i) {
    frame[0] = l[i];
    frame[1] = r[i];
    std::fwrite(frame, sizeof(float), 2, out);
  }
  std::fclose(out);
  return 0;
}
