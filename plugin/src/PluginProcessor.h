#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "dsp/Booster.h"
#include "dsp/Presets.h"

/** Loop Lab's track effect as a plugin. All sound comes from dsp/Booster.h. */
class BoosterProcessor final : public juce::AudioProcessor {
 public:
  BoosterProcessor();

  void prepareToPlay(double sampleRate, int samplesPerBlock) override;
  void releaseResources() override {}
  bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

  juce::AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }

  const juce::String getName() const override { return "Loop Lab Booster"; }
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0.1; }

  // The 17 Loop Lab presets, offered to the host as programs too.
  int getNumPrograms() override { return looplab::kPresetCount; }
  int getCurrentProgram() override { return program_; }
  void setCurrentProgram(int index) override;
  const juce::String getProgramName(int index) override;
  void changeProgramName(int, const juce::String&) override {}

  void getStateInformation(juce::MemoryBlock& destData) override;
  void setStateInformation(const void* data, int sizeInBytes) override;

  juce::AudioProcessorValueTreeState state;

  /** Set every control to a Loop Lab preset. */
  void loadPreset(int index);
  /** The preset whose values the controls currently hold, or -1 once they have been moved. */
  int matchingPreset() const;

 private:
  static juce::AudioProcessorValueTreeState::ParameterLayout layout();
  looplab::BoostParams readParams() const;

  looplab::Booster booster_;
  looplab::BoostParams applied_{};
  bool first_ = true;
  int program_ = 0;

  std::atomic<float>* input_ = nullptr;
  std::atomic<float>* comp_ = nullptr;
  std::atomic<float>* attack_ = nullptr;
  std::atomic<float>* release_ = nullptr;
  std::atomic<float>* lofi_ = nullptr;
  std::atomic<float>* crunch_ = nullptr;
  std::atomic<float>* type_ = nullptr;
  std::atomic<float>* wow_ = nullptr;
  std::atomic<float>* wowMix_ = nullptr;
  std::atomic<float>* wowSpeed_ = nullptr;
  std::atomic<float>* output_ = nullptr;
  std::atomic<float>* mix_ = nullptr;
  std::atomic<float>* ref_ = nullptr;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BoosterProcessor)
};
