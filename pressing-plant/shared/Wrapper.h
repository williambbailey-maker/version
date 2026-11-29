// Pressing Plant: the JUCE shell shared by every plugin. All sound lives in dsp/.
// A plugin is one line:  PP_DEFINE_PLUGIN(pp::Seesaw)
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "../dsp/Shell.h"

namespace ppj {

inline juce::String formatValue(const pp::ParamDef& d, float v) {
  const juce::String unit(d.unit);
  if (unit == "Hz") return v >= 1000.0f ? juce::String(v / 1000.0f, 2) + " kHz" : juce::String(v, v < 100.0f ? 1 : 0) + " Hz";
  if (unit == "ms" && v >= 1000.0f) return juce::String(v / 1000.0f, 2) + " s";
  int decimals = 0;
  if (d.step <= 0)
    decimals = 2;
  else if (d.step < 0.1)
    decimals = 2;
  else if (d.step < 1.0)
    decimals = 1;
  return juce::String(v, decimals) + (unit.isEmpty() ? "" : " " + unit);
}

template <class Dsp>
class Processor : public juce::AudioProcessor {
 public:
  using Apvts = juce::AudioProcessorValueTreeState;

  Processor() : juce::AudioProcessor(buses()), state(*this, nullptr, "PressingPlant", layout()) {
    const auto& inf = info();
    for (int i = 0; i < inf.numParams; ++i) raw_.push_back(state.getRawParameterValue(inf.params[i].key));
    on_ = state.getRawParameterValue("on");
    inTrim_ = state.getRawParameterValue("ppig");
    outTrim_ = state.getRawParameterValue("ppog");
  }

  static const pp::PluginInfo& info() { return Dsp::info(); }

  static BusesProperties buses() {
    auto b = BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true);
    if (info().sidechain) b = b.withInput("Sidechain", juce::AudioChannelSet::stereo(), false);
    return b;
  }

  static Apvts::ParameterLayout layout() {
    Apvts::ParameterLayout l;
    const auto& inf = info();
    for (int i = 0; i < inf.numParams; ++i) {
      const pp::ParamDef& d = inf.params[i];
      const juce::ParameterID id{d.key, 1};
      const juce::String section(d.section);
      const juce::String name = section == "Main" ? juce::String(d.name) : section + ": " + d.name;
      if (d.type == pp::kFloat) {
        juce::NormalisableRange<float> range(static_cast<float>(d.min), static_cast<float>(d.max), static_cast<float>(d.step));
        if ((d.flags & pp::kLog) && d.min > 0) range.setSkewForCentre(static_cast<float>(std::sqrt(d.min * d.max)));
        const pp::ParamDef* dp = &d;
        auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([dp](float v, int) { return formatValue(*dp, v); });
        l.add(std::make_unique<juce::AudioParameterFloat>(id, name, range, static_cast<float>(d.def), attrs));
      } else if (d.type == pp::kChoice) {
        l.add(std::make_unique<juce::AudioParameterChoice>(id, name, juce::StringArray::fromTokens(d.choices, "|", ""), static_cast<int>(d.def)));
      } else {
        l.add(std::make_unique<juce::AudioParameterBool>(id, name, d.def > 0.5));
      }
    }
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"on", 1}, "On", true));
    l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"ppig", 1}, "Input Trim", juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f));
    l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"ppog", 1}, "Output Trim", juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f));
    return l;
  }

  /** Current values in table order, snapped to their steps (stepped ranges do not read back exactly). */
  void readValues(double* v) const {
    const auto& inf = info();
    for (int i = 0; i < inf.numParams; ++i) v[i] = pp::snapParam(inf.params[i], static_cast<double>(raw_[static_cast<size_t>(i)]->load()));
  }

  void applyValues(const double* v) {
    const auto& inf = info();
    for (int i = 0; i < inf.numParams; ++i)
      if (auto* p = state.getParameter(inf.params[i].key)) p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v[i])));
  }

  juce::String settingsString() const {
    double v[pp::Shell<Dsp>::kMaxParams];
    readValues(v);
    return juce::String(pp::formatSettings(info(), v));
  }

  void loadSettingsString(const juce::String& s) {
    double v[pp::Shell<Dsp>::kMaxParams];
    pp::parseSettings(info(), s.toRawUTF8(), v);
    applyValues(v);
  }

  /** Index of the preset matching the current values, or -1. */
  int matchingPreset() const {
    double v[pp::Shell<Dsp>::kMaxParams], w[pp::Shell<Dsp>::kMaxParams];
    readValues(v);
    const auto& inf = info();
    for (int p = 0; p < inf.numPresets; ++p) {
      pp::parseSettings(inf, inf.presets[p].settings, w);
      bool same = true;
      for (int i = 0; i < inf.numParams && same; ++i)
        if (!(inf.params[i].flags & pp::kMomentary)) same = std::abs(v[i] - w[i]) <= 1e-4 * std::max(1.0, std::abs(w[i]));  // skewed ranges read back within float error
      if (same) return p;
    }
    return -1;
  }

  float meter() const { return shell_.meter(); }

  // ---- juce::AudioProcessor
  const juce::String getName() const override { return info().name; }
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0.0; }
  bool hasEditor() const override { return true; }
  juce::AudioProcessorEditor* createEditor() override;

  bool isBusesLayoutSupported(const BusesLayout& layouts) const override {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    if (in != out && !(in == mono && out == stereo)) return false;
    if (layouts.inputBuses.size() > 1) {
      const auto sc = layouts.inputBuses.getReference(1);
      if (!sc.isDisabled() && sc != mono && sc != stereo) return false;
    }
    return true;
  }

  void prepareToPlay(double sampleRate, int samplesPerBlock) override {
    double v[pp::Shell<Dsp>::kMaxParams];
    readValues(v);
    shell_.setParams(v);
    shell_.setOn(on_->load() > 0.5f);
    shell_.setTrims(inTrim_->load(), outTrim_->load());
    shell_.prepare(sampleRate);
    sidechain_.setSize(2, juce::jmax(16, samplesPerBlock));
    setLatencySamples(shell_.latency());
  }
  void releaseResources() override {}

  void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
    juce::ScopedNoDenormals noDenormals;
    const int frames = buffer.getNumSamples();
    if (frames == 0) return;

    double v[pp::Shell<Dsp>::kMaxParams];
    readValues(v);
    shell_.setParams(v);
    shell_.setOn(on_->load() > 0.5f);
    shell_.setTrims(inTrim_->load(), outTrim_->load());

    pp::HostInfo host;
    if (auto* head = getPlayHead())
      if (auto pos = head->getPosition())
        if (auto bpm = pos->getBpm()) {
          host.bpm = *bpm;
          host.hasBpm = true;
        }

    // The sidechain shares buffer channels with the outputs, so it is copied aside first.
    const float* sc[2] = {nullptr, nullptr};
    int scChannels = 0;
    if (info().sidechain && getBusCount(true) > 1) {
      auto scBus = getBusBuffer(buffer, true, 1);
      if (scBus.getNumChannels() > 0 && frames <= sidechain_.getNumSamples()) {
        scChannels = juce::jmin(2, scBus.getNumChannels());
        for (int c = 0; c < scChannels; ++c) {
          sidechain_.copyFrom(c, 0, scBus, c, 0, frames);
          sc[c] = sidechain_.getReadPointer(c);
        }
      }
    }

    const int inChannels = getMainBusNumInputChannels(), outChannels = getMainBusNumOutputChannels();
    if (outChannels >= 2 && buffer.getNumChannels() >= 2) {
      if (inChannels < 2) buffer.copyFrom(1, 0, buffer, 0, 0, frames);  // mono in, stereo out
      float* io[2] = {buffer.getWritePointer(0), buffer.getWritePointer(1)};
      shell_.process(io, 2, scChannels ? sc : nullptr, scChannels, frames, host);
    } else {
      float* io[2] = {buffer.getWritePointer(0), nullptr};
      shell_.process(io, 1, scChannels ? sc : nullptr, scChannels, frames, host);
    }
  }

  int getNumPrograms() override { return info().numPresets; }
  int getCurrentProgram() override { return program_; }
  void setCurrentProgram(int index) override {
    if (index < 0 || index >= info().numPresets) return;
    program_ = index;
    loadSettingsString(info().presets[index].settings);
  }
  const juce::String getProgramName(int index) override { return index >= 0 && index < info().numPresets ? juce::String(info().presets[index].name) : juce::String(); }
  void changeProgramName(int, const juce::String&) override {}

  void getStateInformation(juce::MemoryBlock& dest) override {
    if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, dest);
  }
  void setStateInformation(const void* data, int size) override {
    if (auto xml = getXmlFromBinary(data, size))
      if (xml->hasTagName(state.state.getType())) state.replaceState(juce::ValueTree::fromXml(*xml));
  }

  Apvts state;

 private:
  pp::Shell<Dsp> shell_;
  std::vector<std::atomic<float>*> raw_;
  std::atomic<float>* on_ = nullptr;
  std::atomic<float>* inTrim_ = nullptr;
  std::atomic<float>* outTrim_ = nullptr;
  juce::AudioBuffer<float> sidechain_;
  int program_ = 0;
};

// ---- the window -------------------------------------------------------------------------

struct Palette {
  juce::Colour paper{0xfff2ede3}, panel{0xffe9e2d5}, ink{0xff1f1b16}, soft{0xff7a7166}, line{0xffcfc6b6}, accent{0xffc4502b};
};

class Look : public juce::LookAndFeel_V4 {
 public:
  Look() {
    setColour(juce::ResizableWindow::backgroundColourId, pal.paper);
    setColour(juce::Slider::textBoxTextColourId, pal.ink);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxHighlightColourId, pal.accent.withAlpha(0.3f));
    setColour(juce::Label::textColourId, pal.ink);
    setColour(juce::ComboBox::backgroundColourId, pal.paper);
    setColour(juce::ComboBox::textColourId, pal.ink);
    setColour(juce::ComboBox::outlineColourId, pal.line);
    setColour(juce::ComboBox::arrowColourId, pal.soft);
    setColour(juce::PopupMenu::backgroundColourId, pal.paper);
    setColour(juce::PopupMenu::textColourId, pal.ink);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, pal.accent);
    setColour(juce::PopupMenu::highlightedTextColourId, pal.paper);
    setColour(juce::TextButton::buttonColourId, pal.paper);
    setColour(juce::TextButton::buttonOnColourId, pal.accent);
    setColour(juce::TextButton::textColourOffId, pal.ink);
    setColour(juce::TextButton::textColourOnId, pal.paper);
    setColour(juce::ComboBox::buttonColourId, pal.paper);
    setColour(juce::TextEditor::textColourId, pal.ink);
    setColour(juce::TextEditor::backgroundColourId, pal.paper);
    setColour(juce::ScrollBar::thumbColourId, pal.line);
  }

  void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider&) override {
    const auto area = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(4.0f);
    const float size = juce::jmin(area.getWidth(), area.getHeight());
    const auto centre = area.getCentre();
    const float radius = size * 0.5f - 3.0f;
    const float angle = startAngle + pos * (endAngle - startAngle);
    juce::Path track, value;
    track.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    value.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);
    g.setColour(pal.line);
    g.strokePath(track, juce::PathStrokeType(2.0f));
    g.setColour(pal.accent);
    g.strokePath(value, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float inner = radius - 6.0f;
    g.setColour(pal.ink);
    g.fillEllipse(centre.x - inner, centre.y - inner, inner * 2.0f, inner * 2.0f);
    const juce::Point<float> tip(centre.x + std::sin(angle) * (inner - 3.0f), centre.y - std::cos(angle) * (inner - 3.0f));
    const juce::Point<float> base(centre.x + std::sin(angle) * (inner * 0.35f), centre.y - std::cos(angle) * (inner * 0.35f));
    g.setColour(pal.paper);
    g.drawLine({base, tip}, 2.0f);
  }

  void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool lit = b.getToggleState() || down;
    g.setColour(lit ? pal.accent : (over ? pal.panel : pal.paper));
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(lit ? pal.accent : pal.line);
    g.drawRoundedRectangle(r, 3.0f, 1.0f);
  }

  juce::Font getTextButtonFont(juce::TextButton&, int) override { return juce::Font(juce::FontOptions(12.0f)); }
  juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::Font(juce::FontOptions(13.0f)); }
  juce::Font getLabelFont(juce::Label& l) override { return l.getFont(); }

  Palette pal;
};

class MeterBar : public juce::Component {
 public:
  void set(float v) {
    if (std::abs(v - value_) > 0.002f) {
      value_ = v;
      repaint();
    }
  }
  void paint(juce::Graphics& g) override {
    Palette pal;
    auto r = getLocalBounds().toFloat();
    g.setColour(pal.line);
    g.fillRoundedRectangle(r, 2.0f);
    g.setColour(pal.accent);
    g.fillRoundedRectangle(r.withWidth(r.getWidth() * juce::jlimit(0.0f, 1.0f, value_)), 2.0f);
  }

 private:
  float value_ = 0;
};

template <class Dsp>
class Editor : public juce::AudioProcessorEditor, private juce::Timer {
 public:
  using Apvts = juce::AudioProcessorValueTreeState;
  static constexpr int kWidth = 944, kHeader = 56, kPad = 14;

  explicit Editor(Processor<Dsp>& p) : juce::AudioProcessorEditor(p), proc_(p) {
    setLookAndFeel(&look_);
    const auto& inf = Processor<Dsp>::info();

    title_.setText(inf.name, juce::dontSendNotification);
    title_.setFont(juce::Font(juce::FontOptions(26.0f, juce::Font::bold)));
    addAndMakeVisible(title_);
    maker_.setText("PRESSING PLANT", juce::dontSendNotification);
    maker_.setFont(juce::Font(juce::FontOptions(10.5f)));
    maker_.setColour(juce::Label::textColourId, look_.pal.soft);
    addAndMakeVisible(maker_);

    for (int i = 0; i < inf.numPresets; ++i) presets_.addItem(inf.presets[i].name, i + 1);
    presets_.setTextWhenNothingSelected("Custom");
    presets_.onChange = [this] {
      const int id = presets_.getSelectedId();
      if (id > 0 && id - 1 != proc_.matchingPreset()) proc_.setCurrentProgram(id - 1);
    };
    addAndMakeVisible(presets_);

    copy_.setButtonText("Copy settings");
    copy_.onClick = [this] { juce::SystemClipboard::copyTextToClipboard(proc_.settingsString()); };
    addAndMakeVisible(copy_);
    paste_.setButtonText("Paste settings");
    paste_.onClick = [this] {
      const auto text = juce::SystemClipboard::getTextFromClipboard().trim();
      if (text.isNotEmpty() && text.length() < 4000) proc_.loadSettingsString(text);
    };
    addAndMakeVisible(paste_);

    on_.setButtonText("On");
    on_.setClickingTogglesState(true);
    addAndMakeVisible(on_);
    onAttach_ = std::make_unique<Apvts::ButtonAttachment>(proc_.state, "on", on_);

    hasMeter_ = inf.meterLabel != nullptr;
    if (hasMeter_) {
      meterLabel_.setText(inf.meterLabel, juce::dontSendNotification);
      meterLabel_.setFont(juce::Font(juce::FontOptions(10.5f)));
      meterLabel_.setColour(juce::Label::textColourId, look_.pal.soft);
      addAndMakeVisible(meterLabel_);
      addAndMakeVisible(meter_);
    }

    // one box per section, in the order sections first appear in the table
    for (int i = 0; i < inf.numParams; ++i) {
      const pp::ParamDef& d = inf.params[i];
      Section* sec = nullptr;
      for (auto& s : sections_)
        if (s->name == d.section) sec = s.get();
      if (!sec) {
        sections_.push_back(std::make_unique<Section>());
        sec = sections_.back().get();
        sec->name = d.section;
        sec->title.setText(juce::String(d.section).toUpperCase(), juce::dontSendNotification);
        sec->title.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        sec->title.setColour(juce::Label::textColourId, look_.pal.soft);
        content_.addAndMakeVisible(sec->title);
      }
      auto c = std::make_unique<Control>();
      if (d.type == pp::kFloat) {
        const bool big = d.flags & pp::kPrimary;
        c->w = big ? 108 : 84;
        c->h = big ? 122 : 98;
        c->slider = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
        c->slider->setTextBoxStyle(juce::Slider::TextBoxBelow, false, c->w - 4, 18);
        content_.addAndMakeVisible(*c->slider);
        c->sliderAttach = std::make_unique<Apvts::SliderAttachment>(proc_.state, d.key, *c->slider);
        c->label.setText(d.name, juce::dontSendNotification);
      } else if (d.type == pp::kChoice) {
        c->w = 132;
        c->h = 58;
        c->combo = std::make_unique<juce::ComboBox>();
        c->combo->addItemList(juce::StringArray::fromTokens(d.choices, "|", ""), 1);
        content_.addAndMakeVisible(*c->combo);
        c->comboAttach = std::make_unique<Apvts::ComboBoxAttachment>(proc_.state, d.key, *c->combo);
        c->label.setText(d.name, juce::dontSendNotification);
      } else {
        c->w = 84;
        c->h = 36;
        c->button = std::make_unique<juce::TextButton>(d.name);
        c->button->setClickingTogglesState(true);
        content_.addAndMakeVisible(*c->button);
        c->buttonAttach = std::make_unique<Apvts::ButtonAttachment>(proc_.state, d.key, *c->button);
      }
      c->label.setFont(juce::Font(juce::FontOptions(11.5f)));
      c->label.setJustificationType(juce::Justification::centred);
      if (!c->button) content_.addAndMakeVisible(c->label);
      sec->controls.push_back(std::move(c));
    }

    const int contentHeight = layoutContent();
    view_.setViewedComponent(&content_, false);
    view_.setScrollBarsShown(true, false);
    addAndMakeVisible(view_);
    content_.setSize(kWidth, contentHeight);
    setSize(kWidth, juce::jmin(kHeader + contentHeight, 760));
    startTimerHz(15);
    timerCallback();
    sendLookAndFeelChange();  // sliders built above picked their colours up before the look was set
  }

  ~Editor() override {
    stopTimer();
    setLookAndFeel(nullptr);
  }

  void paint(juce::Graphics& g) override {
    g.fillAll(look_.pal.paper);
    g.setColour(look_.pal.ink);
    g.fillRect(0, kHeader - 2, getWidth(), 2);
  }

  void resized() override {
    auto top = getLocalBounds().removeFromTop(kHeader - 2).reduced(kPad, 8);
    auto left = top.removeFromLeft(230);
    maker_.setBounds(left.removeFromTop(12));
    title_.setBounds(left);
    on_.setBounds(top.removeFromRight(52).reduced(0, 6));
    top.removeFromRight(8);
    paste_.setBounds(top.removeFromRight(104).reduced(0, 6));
    top.removeFromRight(6);
    copy_.setBounds(top.removeFromRight(104).reduced(0, 6));
    top.removeFromRight(10);
    presets_.setBounds(top.removeFromRight(190).reduced(0, 6));
    if (hasMeter_) {
      top.removeFromRight(14);
      auto m = top.removeFromRight(150).reduced(0, 6);
      meterLabel_.setBounds(m.removeFromTop(12));
      meter_.setBounds(m.withTrimmedTop(4).withHeight(8));
    }
    view_.setBounds(0, kHeader, getWidth(), getHeight() - kHeader);
  }

 private:
  struct Control {
    int w = 84, h = 98, x = 0, y = 0;
    juce::Label label;
    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::TextButton> button;
    std::unique_ptr<Apvts::SliderAttachment> sliderAttach;
    std::unique_ptr<Apvts::ComboBoxAttachment> comboAttach;
    std::unique_ptr<Apvts::ButtonAttachment> buttonAttach;
  };
  struct Section {
    juce::String name;
    juce::Label title;
    std::vector<std::unique_ptr<Control>> controls;
    int w = 0, h = 0;
  };
  struct Content : juce::Component {
    std::vector<juce::Rectangle<int>> boxes;
    void paint(juce::Graphics& g) override {
      Palette pal;
      g.setColour(pal.panel);
      for (auto& b : boxes) g.fillRoundedRectangle(b.toFloat(), 4.0f);
    }
  };

  /** Flows controls inside each section, then flows the sections across the window. Returns the height. */
  int layoutContent() {
    const int maxSection = 452, inner = 8, titleH = 18;
    for (auto& s : sections_) {
      int x = 0, y = 0, lineH = 0, widest = 0;
      bool lastWasButton = true;
      for (auto& c : s->controls) {
        const bool isButton = c->button != nullptr;
        const bool startRow = isButton && !lastWasButton;  // a run of switches gets its own rows
        lastWasButton = isButton;
        if (x > 0 && (startRow || x + c->w > maxSection - 2 * inner)) {
          x = 0;
          y += lineH + 4;
          lineH = 0;
        }
        c->x = x;
        c->y = y;
        x += c->w + 4;
        lineH = juce::jmax(lineH, c->h);
        widest = juce::jmax(widest, x - 4);
      }
      s->w = juce::jmax(widest, 96) + 2 * inner;
      s->h = y + lineH + titleH + 2 * inner;
    }
    content_.boxes.clear();
    int x = kPad, y = kPad, lineH = 0;
    for (auto& s : sections_) {
      if (x > kPad && x + s->w > kWidth - kPad) {
        x = kPad;
        y += lineH + 10;
        lineH = 0;
      }
      const juce::Rectangle<int> box(x, y, s->w, s->h);
      content_.boxes.push_back(box);
      s->title.setBounds(box.getX() + inner, box.getY() + 5, box.getWidth() - 2 * inner, 14);
      for (auto& c : s->controls) {
        juce::Rectangle<int> r(box.getX() + inner + c->x, box.getY() + inner + titleH + c->y, c->w, c->h);
        if (c->slider) {
          c->label.setBounds(r.removeFromTop(15));
          c->slider->setBounds(r);
        } else if (c->combo) {
          c->label.setBounds(r.removeFromTop(15));
          c->combo->setBounds(r.reduced(2, 8).withHeight(26));
        } else {
          c->button->setBounds(r.reduced(2, 4));
        }
      }
      x += s->w + 10;
      lineH = juce::jmax(lineH, s->h);
    }
    return y + lineH + kPad;
  }

  void timerCallback() override {
    if (hasMeter_) meter_.set(proc_.meter() / static_cast<float>(Processor<Dsp>::info().meterMax));
    if (++tick_ % 2 == 0) {
      const int match = proc_.matchingPreset();
      if (match + 1 != presets_.getSelectedId()) presets_.setSelectedId(match + 1, juce::dontSendNotification);
    }
  }

  Processor<Dsp>& proc_;
  Look look_;
  juce::Label title_, maker_, meterLabel_;
  juce::ComboBox presets_;
  juce::TextButton copy_, paste_, on_;
  std::unique_ptr<Apvts::ButtonAttachment> onAttach_;
  MeterBar meter_;
  bool hasMeter_ = false;
  std::vector<std::unique_ptr<Section>> sections_;
  Content content_;
  juce::Viewport view_;
  int tick_ = 0;
};

template <class Dsp>
juce::AudioProcessorEditor* Processor<Dsp>::createEditor() {
  return new Editor<Dsp>(*this);
}

}  // namespace ppj

#define PP_DEFINE_PLUGIN(DspClass) \
  juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ppj::Processor<DspClass>(); }
