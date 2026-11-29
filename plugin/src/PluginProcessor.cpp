#include "PluginProcessor.h"

#include "PluginEditor.h"

namespace {
const float kSpeeds[] = {33.3f, 45.0f, 78.0f};

int speedIndex(float rpm) {
  int best = 0;
  for (int i = 1; i < 3; ++i)
    if (std::abs(kSpeeds[i] - rpm) < std::abs(kSpeeds[best] - rpm)) best = i;
  return best;
}

/** Snap a control to its step, so 1.0 reads back as exactly 1.0 and matches the web app's value. */
float stepped(float v, double step) { return static_cast<float>(std::round(static_cast<double>(v) / step) * step); }

bool same(const looplab::BoostParams& a, const looplab::BoostParams& b) {
  return a.input == b.input && a.comp == b.comp && a.attack == b.attack && a.release == b.release && a.lofi == b.lofi && a.crunch == b.crunch && a.type == b.type && a.wow == b.wow &&
         a.wowMix == b.wowMix && a.wowSpeed == b.wowSpeed && a.output == b.output && a.mix == b.mix && a.ref == b.ref;
}
}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout BoosterProcessor::layout() {
  using Float = juce::AudioParameterFloat;
  using Choice = juce::AudioParameterChoice;
  using Range = juce::NormalisableRange<float>;
  const auto d = looplab::BoostParams{};
  auto db = juce::AudioParameterFloatAttributes().withLabel("dB");
  auto pct = juce::AudioParameterFloatAttributes().withLabel("%");
  auto times = juce::AudioParameterFloatAttributes().withLabel("x");

  juce::AudioProcessorValueTreeState::ParameterLayout l;
  l.add(std::make_unique<Float>(juce::ParameterID{"input", 1}, "Input", Range(-24.0f, 24.0f, 0.1f), d.input, db));
  l.add(std::make_unique<Float>(juce::ParameterID{"comp", 1}, "Comp", Range(0.0f, 100.0f, 1.0f), d.comp, pct));
  l.add(std::make_unique<Float>(juce::ParameterID{"attack", 1}, "Attack", Range(0.1f, 5.0f, 0.1f), d.attack, times));
  l.add(std::make_unique<Float>(juce::ParameterID{"release", 1}, "Release", Range(0.1f, 5.0f, 0.1f), d.release, times));
  l.add(std::make_unique<Float>(juce::ParameterID{"lofi", 1}, "Lo-Fi", Range(0.0f, 100.0f, 1.0f), d.lofi, pct));
  l.add(std::make_unique<Float>(juce::ParameterID{"crunch", 1}, "Crunch", Range(0.0f, 100.0f, 1.0f), d.crunch, pct));
  l.add(std::make_unique<Choice>(juce::ParameterID{"type", 1}, "Type", juce::StringArray{"Analog", "1990s Digital", "1980s Digital"}, 0));
  l.add(std::make_unique<Float>(juce::ParameterID{"wow", 1}, "Wow", Range(0.0f, 100.0f, 1.0f), d.wow, pct));
  l.add(std::make_unique<Float>(juce::ParameterID{"wowMix", 1}, "Wow Mix", Range(0.0f, 100.0f, 1.0f), d.wowMix, pct));
  l.add(std::make_unique<Choice>(juce::ParameterID{"wowSpeed", 1}, "Wow Speed", juce::StringArray{"33", "45", "78"}, 0));
  l.add(std::make_unique<Float>(juce::ParameterID{"output", 1}, "Output", Range(-24.0f, 24.0f, 0.1f), d.output, db));
  l.add(std::make_unique<Float>(juce::ParameterID{"mix", 1}, "Mix", Range(0.0f, 100.0f, 1.0f), d.mix, pct));
  l.add(std::make_unique<Float>(juce::ParameterID{"ref", 1}, "Ref Level", Range(-36.0f, 0.0f, 1.0f), d.ref, db));
  return l;
}

BoosterProcessor::BoosterProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "LoopLabBooster", layout()) {
  input_ = state.getRawParameterValue("input");
  comp_ = state.getRawParameterValue("comp");
  attack_ = state.getRawParameterValue("attack");
  release_ = state.getRawParameterValue("release");
  lofi_ = state.getRawParameterValue("lofi");
  crunch_ = state.getRawParameterValue("crunch");
  type_ = state.getRawParameterValue("type");
  wow_ = state.getRawParameterValue("wow");
  wowMix_ = state.getRawParameterValue("wowMix");
  wowSpeed_ = state.getRawParameterValue("wowSpeed");
  output_ = state.getRawParameterValue("output");
  mix_ = state.getRawParameterValue("mix");
  ref_ = state.getRawParameterValue("ref");
}

looplab::BoostParams BoosterProcessor::readParams() const {
  looplab::BoostParams p;
  p.input = stepped(input_->load(), 0.1);
  p.comp = stepped(comp_->load(), 1.0);
  p.attack = stepped(attack_->load(), 0.1);
  p.release = stepped(release_->load(), 0.1);
  p.lofi = stepped(lofi_->load(), 1.0);
  p.crunch = stepped(crunch_->load(), 1.0);
  p.type = static_cast<looplab::LoFiType>(juce::jlimit(0, 2, juce::roundToInt(type_->load())));
  p.wow = stepped(wow_->load(), 1.0);
  p.wowMix = stepped(wowMix_->load(), 1.0);
  p.wowSpeed = kSpeeds[juce::jlimit(0, 2, juce::roundToInt(wowSpeed_->load()))];
  p.output = stepped(output_->load(), 0.1);
  p.mix = stepped(mix_->load(), 1.0);
  p.ref = stepped(ref_->load(), 1.0);
  return p;
}

bool BoosterProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
  const auto in = layouts.getMainInputChannelSet();
  const auto out = layouts.getMainOutputChannelSet();
  if (in != out) return false;
  return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void BoosterProcessor::prepareToPlay(double sampleRate, int) {
  booster_.prepare(sampleRate);
  applied_ = readParams();
  booster_.apply(applied_, true);
  booster_.setOn(true, true);
  first_ = false;
  // The wet path's lookahead and oversampling, so the host can line the track up.
  setLatencySamples(booster_.latencyFrames());
}

void BoosterProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
  juce::ScopedNoDenormals noDenormals;
  const int frames = buffer.getNumSamples();
  if (frames == 0) return;

  const auto wanted = readParams();
  if (first_ || !same(wanted, applied_)) {
    applied_ = wanted;
    booster_.apply(applied_);
    first_ = false;
  }

  if (buffer.getNumChannels() >= 2) {
    booster_.process(buffer.getWritePointer(0), buffer.getWritePointer(1), frames);
  } else {
    // Mono: run it as two identical channels, as the web app does, and keep one.
    juce::HeapBlock<float> right(static_cast<size_t>(frames));
    juce::FloatVectorOperations::copy(right.get(), buffer.getReadPointer(0), frames);
    booster_.process(buffer.getWritePointer(0), right.get(), frames);
  }
}

void BoosterProcessor::loadPreset(int index) {
  if (index < 0 || index >= looplab::kPresetCount) return;
  const auto& p = looplab::kPresets[index].params;
  const auto set = [this](const char* id, float value) {
    if (auto* param = state.getParameter(id)) param->setValueNotifyingHost(param->convertTo0to1(value));
  };
  set("input", p.input);
  set("comp", p.comp);
  set("attack", p.attack);
  set("release", p.release);
  set("lofi", p.lofi);
  set("crunch", p.crunch);
  set("type", static_cast<float>(static_cast<int>(p.type)));
  set("wow", p.wow);
  set("wowMix", p.wowMix);
  set("wowSpeed", static_cast<float>(speedIndex(p.wowSpeed)));
  set("output", p.output);
  set("mix", p.mix);
  set("ref", p.ref);
  program_ = index;
}

int BoosterProcessor::matchingPreset() const {
  const auto now = readParams();
  for (int i = 0; i < looplab::kPresetCount; ++i)
    if (same(now, looplab::kPresets[i].params)) return i;
  return -1;
}

void BoosterProcessor::setCurrentProgram(int index) { loadPreset(index); }

const juce::String BoosterProcessor::getProgramName(int index) {
  return index >= 0 && index < looplab::kPresetCount ? juce::String(juce::CharPointer_UTF8(looplab::kPresets[index].name)) : juce::String();
}

void BoosterProcessor::getStateInformation(juce::MemoryBlock& destData) {
  if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, destData);
}

void BoosterProcessor::setStateInformation(const void* data, int sizeInBytes) {
  if (auto xml = getXmlFromBinary(data, sizeInBytes))
    if (xml->hasTagName(state.state.getType())) state.replaceState(juce::ValueTree::fromXml(*xml));
  const int match = matchingPreset();
  if (match >= 0) program_ = match;
}

juce::AudioProcessorEditor* BoosterProcessor::createEditor() { return new BoosterEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BoosterProcessor(); }
