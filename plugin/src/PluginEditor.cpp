#include "PluginEditor.h"

namespace {
const juce::Colour kCream(0xfffbf6ec), kInk(0xff3a1c22), kAccent(0xffe8453c), kMuted(0xff8a7a72), kLine(0xffdccfc0);

struct KnobSpec { const char* id; const char* name; };
const KnobSpec kKnobs[] = {
    {"input", "INPUT"}, {"comp", "COMP"}, {"attack", "ATTACK"}, {"release", "RELEASE"}, {"lofi", "LO-FI"}, {"crunch", "CRUNCH"},
    {"wow", "WOW"}, {"wowMix", "WOW MIX"}, {"ref", "REF"}, {"output", "OUTPUT"}, {"mix", "MIX"},
};

juce::Font mono(float size, bool bold = false) {
  return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain));
}
}  // namespace

BoosterEditor::BoosterEditor(BoosterProcessor& p) : AudioProcessorEditor(&p), processor_(p) {
  look_.setColour(juce::Slider::rotarySliderFillColourId, kInk);
  look_.setColour(juce::Slider::rotarySliderOutlineColourId, kLine);
  look_.setColour(juce::Slider::thumbColourId, kAccent);
  look_.setColour(juce::Slider::textBoxTextColourId, kInk);
  look_.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
  look_.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
  look_.setColour(juce::ComboBox::backgroundColourId, kCream);
  look_.setColour(juce::ComboBox::textColourId, kInk);
  look_.setColour(juce::ComboBox::outlineColourId, kInk);
  look_.setColour(juce::ComboBox::arrowColourId, kInk);
  look_.setColour(juce::PopupMenu::backgroundColourId, kCream);
  look_.setColour(juce::PopupMenu::textColourId, kInk);
  look_.setColour(juce::PopupMenu::highlightedBackgroundColourId, kInk);
  look_.setColour(juce::PopupMenu::highlightedTextColourId, kCream);
  look_.setColour(juce::Label::textColourId, kInk);
  setLookAndFeel(&look_);

  title_.setText("LOOP LAB BOOSTER", juce::dontSendNotification);
  title_.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
  addAndMakeVisible(title_);

  presetLabel_.setText("PRESET", juce::dontSendNotification);
  presetLabel_.setFont(mono(11.0f));
  presetLabel_.setColour(juce::Label::textColourId, kMuted);
  addAndMakeVisible(presetLabel_);

  note_.setFont(mono(11.0f));
  note_.setColour(juce::Label::textColourId, kMuted);
  addAndMakeVisible(note_);

  // The presets, grouped as they are in Loop Lab.
  const char* groups[][2] = {{"general", "General"}, {"vulfmon", "Vulfmon"}, {"comp", "Comp"}, {"fx", "FX"}};
  for (const auto& g : groups) {
    presets_.addSectionHeading(g[1]);
    for (int i = 0; i < looplab::kPresetCount; ++i)
      if (juce::String(looplab::kPresets[i].group) == g[0]) presets_.addItem(juce::String(juce::CharPointer_UTF8(looplab::kPresets[i].name)), i + 1);
  }
  presets_.setTextWhenNothingSelected("Custom");
  presets_.onChange = [this] {
    const int id = presets_.getSelectedId();
    if (id > 0 && id - 1 != processor_.matchingPreset()) processor_.loadPreset(id - 1);
  };
  addAndMakeVisible(presets_);

  for (size_t i = 0; i < knobs_.size(); ++i) addKnob(knobs_[i], kKnobs[i].id, kKnobs[i].name);
  addCombo(type_, typeLabel_, typeAttachment_, "type", "TYPE");
  addCombo(speed_, speedLabel_, speedAttachment_, "wowSpeed", "WOW SPEED");

  // The knobs were built before the colours above were set: make them pick the colours up.
  sendLookAndFeelChange();

  setSize(640, 400);
  startTimerHz(10);
  timerCallback();
}

BoosterEditor::~BoosterEditor() {
  stopTimer();
  setLookAndFeel(nullptr);
}

void BoosterEditor::addKnob(Knob& knob, const char* id, const juce::String& name) {
  knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 18);
  addAndMakeVisible(knob.slider);
  knob.attachment = std::make_unique<SliderAttachment>(processor_.state, id, knob.slider);
  knob.label.setText(name, juce::dontSendNotification);
  knob.label.setFont(mono(10.5f));
  knob.label.setColour(juce::Label::textColourId, kMuted);
  knob.label.setJustificationType(juce::Justification::centred);
  addAndMakeVisible(knob.label);
}

void BoosterEditor::addCombo(juce::ComboBox& box, juce::Label& label, std::unique_ptr<ComboAttachment>& attachment, const char* id, const juce::String& name) {
  if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(processor_.state.getParameter(id))) box.addItemList(choice->choices, 1);
  addAndMakeVisible(box);
  attachment = std::make_unique<ComboAttachment>(processor_.state, id, box);
  label.setText(name, juce::dontSendNotification);
  label.setFont(mono(10.5f));
  label.setColour(juce::Label::textColourId, kMuted);
  addAndMakeVisible(label);
}

/** Keeps the preset menu honest: it shows a preset only while every control still holds its values. */
void BoosterEditor::timerCallback() {
  const int match = processor_.matchingPreset();
  if (match == shownPreset_) return;
  shownPreset_ = match;
  presets_.setSelectedId(match >= 0 ? match + 1 : 0, juce::dontSendNotification);
  note_.setText(match >= 0 ? juce::String(juce::CharPointer_UTF8(looplab::kPresets[match].note)) : juce::String("your own settings"), juce::dontSendNotification);
}

void BoosterEditor::paint(juce::Graphics& g) {
  g.fillAll(kCream);
  g.setColour(kLine);
  g.fillRect(20, 96, getWidth() - 40, 1);
  g.setColour(kAccent);
  g.fillEllipse(static_cast<float>(getWidth() - 36), 26.0f, 12.0f, 12.0f);
}

void BoosterEditor::resized() {
  auto area = getLocalBounds().reduced(20);
  title_.setBounds(area.removeFromTop(30));
  auto top = area.removeFromTop(40);
  presetLabel_.setBounds(top.removeFromLeft(60));
  presets_.setBounds(top.removeFromLeft(260).reduced(0, 6));
  top.removeFromLeft(12);
  note_.setBounds(top);
  area.removeFromTop(18);

  // Two rows of six cells: eleven knobs and a cell holding the two menus.
  const int cellW = area.getWidth() / 6, cellH = area.getHeight() / 2;
  for (int i = 0; i < 12; ++i) {
    juce::Rectangle<int> cell(area.getX() + (i % 6) * cellW, area.getY() + (i / 6) * cellH, cellW, cellH);
    cell = cell.reduced(4);
    if (i < 11) {
      knobs_[static_cast<size_t>(i)].label.setBounds(cell.removeFromTop(16));
      knobs_[static_cast<size_t>(i)].slider.setBounds(cell);
    } else {
      typeLabel_.setBounds(cell.removeFromTop(16));
      type_.setBounds(cell.removeFromTop(26));
      cell.removeFromTop(10);
      speedLabel_.setBounds(cell.removeFromTop(16));
      speed_.setBounds(cell.removeFromTop(26));
    }
  }
}
