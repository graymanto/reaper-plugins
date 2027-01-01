#include "Processor.h"
#include "Editor.h"
using namespace juce;

namespace {
NormalisableRange<float> octaves(float low, float high) { return { low, high, [](float a, float b, float v) { return a * std::pow(b / a, v); }, [](float a, float b, float v) { return std::log(v / a) / std::log(b / a); } }; }
String decibels(float v, int) { return v <= -47.95f ? String("-inf dB") : (v > .04f ? "+" : "") + String(std::abs(v) < .05f ? 0.f : v, 1) + " dB"; }
}
AudioProcessor::BusesProperties SplitterProcessor::buses() {
    auto b = BusesProperties().withInput("Input", AudioChannelSet::stereo(), true);
    for (int n = 1; n <= bands::maxBands; ++n) b = b.withOutput("Band " + String(n), AudioChannelSet::stereo(), true);
    return b.withOutput("Levels 1 and 2", AudioChannelSet::stereo(), true).withOutput("Levels 3 and 4", AudioChannelSet::stereo(), true);
}
String SplitterProcessor::hertz(double v) { return v >= 1000 ? String(v / 1000, v >= 10000 ? 1 : 2) + " kHz" : (v < 100 ? String(v, 1) : String(roundToInt(v))) + " Hz"; }
String SplitterProcessor::bandName(int n, int of) {
    static const char* const names[3][4] { { "Low", "High", "", "" }, { "Low", "Mid", "High", "" }, { "Low", "Low mid", "High mid", "High" } };
    return names[jlimit(0, 2, of - 2)][jlimit(0, 3, n)];
}

SplitterProcessor::SplitterProcessor() : AudioProcessor(buses()) {
    // Projects save this order, and the Chain Editor finds parameters by name. Only ever add at the end.
    count = keep(new AudioParameterChoice(ParameterID { "count", 1 }, "Bands", { "2", "3", "4" }, 1));
    const float starts[] { 150, 1500, 6000 };
    for (int n = 0; n < bands::maxSplits; ++n)
        splits[size_t(n)] = keep(new AudioParameterFloat(ParameterID { "split" + String(n + 1), 1 }, "Split " + String(n + 1), octaves(20, 20000), starts[n],
            AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return hertz(v); }).withValueFromStringFunction([](const String& s) { return s.getFloatValue() * (s.containsIgnoreCase("k") ? 1000.f : 1.f); })));
    for (int n = 0; n < bands::maxBands; ++n) {
        const String id = "b" + String(n + 1), name = "Band " + String(n + 1);
        band[size_t(n)].level = keep(new AudioParameterFloat(ParameterID { id + "level", 1 }, name + " level", NormalisableRange<float>(-48, 12), 0, AudioParameterFloatAttributes().withStringFromValueFunction(decibels)));
        band[size_t(n)].mute = keep(new AudioParameterBool(ParameterID { id + "mute", 1 }, name + " mute", false));
        band[size_t(n)].solo = keep(new AudioParameterBool(ParameterID { id + "solo", 1 }, name + " solo", false));
    }
    phase = keep(new AudioParameterChoice(ParameterID { "phase", 1 }, "Phase", { "No delay", "Linear" }, 0, AudioParameterChoiceAttributes().withAutomatable(false)));
    connected = keep(new AudioParameterBool(ParameterID { "connected", 1 }, "Connected", false, AudioParameterBoolAttributes().withAutomatable(false)));
    startTimerHz(20);
}
bool SplitterProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    // Always the same channels. The Chain Editor counts on where each band comes out.
    if (layout.getMainInputChannelSet() != AudioChannelSet::stereo()) return false;
    for (const auto& b : layout.outputBuses) if (b != AudioChannelSet::stereo() && !b.isDisabled()) return false;
    return layout.getMainOutputChannelSet() == AudioChannelSet::stereo();
}
void SplitterProcessor::updateLatency() {
    const int wanted = connected->get() && phase->getIndex() == 1 ? linearDelay.load() : 0;
    if (wanted != getLatencySamples()) setLatencySamples(wanted);
}
void SplitterProcessor::prepareToPlay(double r, int) { r = r > 0 ? r : 44100; shownRate = r; engine.prepare(r); linearDelay = engine.delay(); updateLatency(); }

std::array<bands::Mix, bands::maxBands> SplitterProcessor::mix() const {
    std::array<bands::Mix, bands::maxBands> m;
    for (size_t n = 0; n < m.size(); ++n) m[n] = { band[n].level->get() <= -47.95f ? -200.f : band[n].level->get(), band[n].mute->get(), band[n].solo->get() };
    return m;
}
void SplitterProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) {
    ScopedNoDenormals quick;
    const int samples = buffer.getNumSamples(), outs = getTotalNumOutputChannels();
    if (buffer.getNumChannels() < 2) return;
    for (int i = 0; i < samples; ++i) heard.add((buffer.getSample(0, i) + buffer.getSample(1, i)) * .5f);
    if (!connected->get() || buffer.getNumChannels() < 12) { for (int c = 2; c < jmin(outs, buffer.getNumChannels()); ++c) buffer.clear(c, 0, samples); return; } // on its own it changes nothing
    engine.set(splitsNow(), bandCount(), phase->getIndex() == 1, bands::gains(mix(), bandCount()));
    auto* const* out = buffer.getArrayOfWritePointers();
    engine.process(out[0], out[1], samples, [out](int i, const bands::Frame& f, const std::array<float, bands::maxBands>& g) {
        for (int b = 0; b < bands::maxBands; ++b) { out[b * 2][i] = f.left[size_t(b)]; out[b * 2 + 1][i] = f.right[size_t(b)]; out[8 + b][i] = bands::encode(g[size_t(b)]); }
    });
}

void SplitterProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement root("BandSplitter");
    root.setAttribute("version", 1);
    for (auto* p : parameters) root.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    copyXmlToBinary(root, data);
}
void SplitterProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("BandSplitter")) return;
    for (auto* p : parameters) if (const auto v = float(xml->getDoubleAttribute(p->paramID, p->convertFrom0to1(p->getDefaultValue()))); std::isfinite(v)) p->setValue(p->convertTo0to1(p->getNormalisableRange().snapToLegalValue(v)));
}
AudioProcessorEditor* SplitterProcessor::createEditor() { return new SplitterEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SplitterProcessor(); }
