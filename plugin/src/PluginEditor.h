#pragma once

#include "PluginProcessor.h"

/** A plain panel in Loop Lab's colours: a preset menu, then one knob per control. */
class BoosterEditor final : public juce::AudioProcessorEditor, private juce::Timer {
 public:
  explicit BoosterEditor(BoosterProcessor&);
  ~BoosterEditor() override;

  void paint(juce::Graphics&) override;
  void resized() override;

 private:
  using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
  using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

  struct Knob {
    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<SliderAttachment> attachment;
  };

  void timerCallback() override;
  void addKnob(Knob& knob, const char* id, const juce::String& name);
  void addCombo(juce::ComboBox& box, juce::Label& label, std::unique_ptr<ComboAttachment>& attachment, const char* id, const juce::String& name);

  BoosterProcessor& processor_;
  juce::LookAndFeel_V4 look_;
  juce::ComboBox presets_;
  juce::Label title_, presetLabel_, note_;
  std::array<Knob, 11> knobs_;
  juce::ComboBox type_, speed_;
  juce::Label typeLabel_, speedLabel_;
  std::unique_ptr<ComboAttachment> typeAttachment_, speedAttachment_;
  int shownPreset_ = -2;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BoosterEditor)
};
