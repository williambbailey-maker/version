// Pressing Plant: what every plugin shares around its DSP. Plain C++17.
//   - master on/off as a crossfade (bit-transparent once fully off)
//   - hidden input and output trims
//   - a short output dip when a routing switch changes, so switches never click
//   - mono handled by running the stereo chain on two identical channels
#pragma once

#include <atomic>

#include "Core.h"

namespace pp {

template <class Dsp>
class Shell {
 public:
  static constexpr int kMaxParams = 96;
  static constexpr int kChunk = 256;

  static const PluginInfo& info() { return Dsp::info(); }

  Shell() { defaults(info(), wanted_); }

  void prepare(double sampleRate) {
    sr_ = sampleRate;
    dsp_.prepare(sampleRate);
    std::memcpy(applied_, wanted_, sizeof applied_);
    dsp_.setParams(applied_);
    dsp_.reset();
    fadeLen_ = std::max(8, static_cast<int>(0.004 * sr_));
    onStep_ = 1.0 / std::max(1.0, 0.015 * sr_);
    onGain_ = on_ ? 1.0 : 0.0;
    duck_ = 1.0;
    duckDir_ = 0;
    inLag_.setTime(sr_, 10.0);
    outLag_.setTime(sr_, 10.0);
    inLag_.y = inGain_;
    outLag_.y = outGain_;
  }

  void reset() {
    dsp_.reset();
    duck_ = 1.0;
    duckDir_ = 0;
    std::memcpy(applied_, wanted_, sizeof applied_);
    dsp_.setParams(applied_);
  }

  int latency() const { return dsp_.latency(); }
  float meter() const { return dsp_.meter(); }
  Dsp& dsp() { return dsp_; }

  void setOn(bool on) { on_ = on; }
  void setTrims(double inDb, double outDb) {
    inGain_ = dbToLin(inDb);
    outGain_ = dbToLin(outDb);
  }

  /** Values are in table order and already snapped to their steps. */
  void setParams(const double* v) {
    const auto& inf = info();
    bool topology = false, any = false;
    for (int i = 0; i < inf.numParams; ++i) {
      if (v[i] == wanted_[i]) continue;
      any = true;
      wanted_[i] = v[i];
      if (inf.params[i].flags & kTopology)
        topology = true;
      else
        applied_[i] = v[i];
    }
    if (!any) return;
    dsp_.setParams(applied_);
    if (topology && duckDir_ == 0) {
      duckDir_ = -1;
    }
  }

  /** In place. channels is 1 or 2. sidechain may be null. */
  void process(float* const* io, int channels, const float* const* sidechain, int sidechainChannels, int frames, const HostInfo& host) {
    double l[kChunk], r[kChunk], sl[kChunk], sr[kChunk];
    int done = 0;
    while (done < frames) {
      int m = std::min(frames - done, static_cast<int>(kChunk));
      float* a = io[0] + done;
      float* b = channels > 1 ? io[1] + done : nullptr;

      if (!on_ && onGain_ <= 0.0) {  // fully off: the audio is not touched at all
        wasOff_ = true;
        done += m;
        continue;
      }
      if (wasOff_) {
        reset();
        wasOff_ = false;
      }
      if (duckDir_ != 0) {  // stop exactly where the dip reaches silence, to switch there
        const int left = duckDir_ < 0 ? static_cast<int>(std::ceil(duck_ * fadeLen_)) : static_cast<int>(std::ceil((1.0 - duck_) * fadeLen_));
        m = std::max(1, std::min(m, left));
      }

      for (int i = 0; i < m; ++i) {
        const double gi = settled(inLag_, inGain_) ? inGain_ : inLag_.tick(inGain_);
        l[i] = a[i] * gi;
        r[i] = (b ? b[i] : a[i]) * gi;
      }
      const bool hasSc = sidechain != nullptr && sidechainChannels > 0;
      if (hasSc) {
        const float* sa = sidechain[0] + done;
        const float* sb = sidechainChannels > 1 ? sidechain[1] + done : sa;
        for (int i = 0; i < m; ++i) {
          sl[i] = sa[i];
          sr[i] = sb[i];
        }
      }
      dsp_.process(l, r, hasSc ? sl : nullptr, hasSc ? sr : nullptr, m, host);

      const double duckStep = 1.0 / fadeLen_;
      for (int i = 0; i < m; ++i) {
        const double go = settled(outLag_, outGain_) ? outGain_ : outLag_.tick(outGain_);
        if (duckDir_ < 0)
          duck_ = std::max(0.0, duck_ - duckStep);
        else if (duckDir_ > 0)
          duck_ = std::min(1.0, duck_ + duckStep);
        if (on_)
          onGain_ = std::min(1.0, onGain_ + onStep_);
        else
          onGain_ = std::max(0.0, onGain_ - onStep_);
        const double g = go * duck_;
        const double wl = l[i] * g, wr = r[i] * g;
        if (onGain_ >= 1.0) {
          a[i] = static_cast<float>(wl);
          if (b) b[i] = static_cast<float>(wr);
        } else {
          a[i] = static_cast<float>(a[i] + onGain_ * (wl - a[i]));
          if (b) b[i] = static_cast<float>(b[i] + onGain_ * (wr - b[i]));
        }
      }
      if (duckDir_ < 0 && duck_ <= 0.0) {
        std::memcpy(applied_, wanted_, sizeof applied_);
        dsp_.setParams(applied_);
        dsp_.topologyChanged();
        duckDir_ = 1;
      } else if (duckDir_ > 0 && duck_ >= 1.0) {
        duckDir_ = 0;
        bool pending = false;
        for (int i = 0; i < info().numParams; ++i) pending = pending || applied_[i] != wanted_[i];
        if (pending) duckDir_ = -1;
      }
      done += m;
    }
  }

 private:
  static bool settled(const Lag& lag, double target) { return std::abs(lag.y - target) < 1e-9; }

  Dsp dsp_;
  double sr_ = 48000;
  double wanted_[kMaxParams] = {};
  double applied_[kMaxParams] = {};
  bool on_ = true, wasOff_ = false;
  double onGain_ = 1, onStep_ = 0.001;
  double duck_ = 1;
  int duckDir_ = 0, fadeLen_ = 192;
  double inGain_ = 1, outGain_ = 1;
  Lag inLag_, outLag_;
};

}  // namespace pp
