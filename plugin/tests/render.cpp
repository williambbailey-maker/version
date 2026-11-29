// Measurement harness: runs raw float audio through the effect so its
// output can be compared with the web app's.
//   render <preset-id> <sampleRate> <in.f32> <out.f32> [blockSize] [wowPhase] [flutterPhase]
// Files are interleaved stereo 32-bit float.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../dsp/Booster.h"
#include "../dsp/Presets.h"

int main(int argc, char** argv) {
  if (argc < 5) {
    std::fprintf(stderr, "usage: render <preset> <sampleRate> <in.f32> <out.f32> [block] [wowPhase] [flutterPhase]\n");
    return 2;
  }
  const looplab::Preset* preset = nullptr;
  for (const auto& p : looplab::kPresets) if (std::strcmp(p.id, argv[1]) == 0) preset = &p;
  if (!preset) { std::fprintf(stderr, "unknown preset %s\n", argv[1]); return 2; }
  const double sampleRate = std::atof(argv[2]);
  const int block = argc > 5 ? std::atoi(argv[5]) : 128;

  std::FILE* in = std::fopen(argv[3], "rb");
  if (!in) { std::perror(argv[3]); return 1; }
  std::fseek(in, 0, SEEK_END);
  const long bytes = std::ftell(in);
  std::fseek(in, 0, SEEK_SET);
  std::vector<float> data(static_cast<size_t>(bytes) / sizeof(float));
  if (std::fread(data.data(), sizeof(float), data.size(), in) != data.size()) return 1;
  std::fclose(in);
  const int frames = static_cast<int>(data.size() / 2);
  std::vector<float> left(static_cast<size_t>(frames)), right(static_cast<size_t>(frames));
  for (int i = 0; i < frames; ++i) { left[static_cast<size_t>(i)] = data[static_cast<size_t>(2 * i)]; right[static_cast<size_t>(i)] = data[static_cast<size_t>(2 * i + 1)]; }

  looplab::Booster fx;
  if (argc > 7) fx.setLfoStartPhase(std::atof(argv[6]), std::atof(argv[7]));
  fx.prepare(sampleRate);
  fx.apply(preset->params, true);
  fx.setOn(true, true);
  for (int at = 0; at < frames; at += block) {
    const int n = frames - at < block ? frames - at : block;
    fx.process(left.data() + at, right.data() + at, n);
  }

  for (int i = 0; i < frames; ++i) { data[static_cast<size_t>(2 * i)] = left[static_cast<size_t>(i)]; data[static_cast<size_t>(2 * i + 1)] = right[static_cast<size_t>(i)]; }
  std::FILE* out = std::fopen(argv[4], "wb");
  if (!out) { std::perror(argv[4]); return 1; }
  std::fwrite(data.data(), sizeof(float), data.size(), out);
  std::fclose(out);
  std::fprintf(stderr, "%s: %d frames, latency %d\n", preset->name, frames, fx.latencyFrames());
  return 0;
}
