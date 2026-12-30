#include "Processor.h"
#include "Editor.h"
using namespace juce;

namespace {
constexpr int timerHz = 20, tagParameter = 3;
String hertz(float v, int) { return v >= 1000 ? String(v / 1000, v >= 10000 ? 1 : 2) + " kHz" : (v < 100 ? String(v, 1) : String(roundToInt(v))) + " Hz"; }
float fromHertz(const String& s) { return s.getFloatValue() * (s.containsIgnoreCase("k") ? 1000.f : 1.f); }
String milliseconds(float v, int) { return v >= 1000 ? String(v / 1000, 2) + " s" : (v < 10 ? String(v, 1) : String(roundToInt(v))) + " ms"; }
String decibels(float v, int) { return (v > .04f ? "+" : "") + String(std::abs(v) < .05f ? 0.f : v, 1) + " dB"; }
NormalisableRange<float> skewed(float low, float high, float centre) { NormalisableRange<float> r(low, high); r.setSkewForCentre(centre); return r; }
NormalisableRange<float> octaves(float low, float high) { return { low, high, [](float a, float b, float v) { return a * std::pow(b / a, v); }, [](float a, float b, float v) { return std::log(v / a) / std::log(b / a); } }; }
std::vector<DynEqProcessor*>& instances() { static std::vector<DynEqProcessor*> all; return all; } // message thread only
}

DynEqProcessor::DynEqProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo(), true).withInput("Other track 1", AudioChannelSet::stereo(), true).withInput("Other track 2", AudioChannelSet::stereo(), true)
                                      .withInput("Other track 3", AudioChannelSet::stereo(), true).withInput("Other track 4", AudioChannelSet::stereo(), true).withOutput("Output", AudioChannelSet::stereo(), true)),
      link("DynEQ", Uuid().toString(), tagParameter) {
    // Projects save this order. Only ever add at the end.
    const auto number = [this](const String& id, const String& name, NormalisableRange<float> r, float start, String (*words)(float, int), float (*back)(const String&) = nullptr) {
        auto attributes = AudioParameterFloatAttributes().withStringFromValueFunction(words);
        if (back) attributes = attributes.withValueFromStringFunction(back);
        return keepParameter(new AudioParameterFloat(ParameterID { id, 1 }, name, std::move(r), start, attributes));
    };
    const auto choice = [this](const String& id, const String& name, const StringArray& c, int start) { return keepParameter(new AudioParameterChoice(ParameterID { id, 1 }, name, c, start)); };
    on = keepParameter(new AudioParameterBool(ParameterID { "on", 1 }, "On", true));
    output = number("output", "Output", { -24, 24 }, 0, decibels);
    lookAhead = choice("lookAhead", "Look-ahead", { "Off", "2 ms", "5 ms", "10 ms" }, 0);
    // Its text is how this instance recognises itself in REAPER's list of effects.
    addParameter(new AudioParameterFloat(ParameterID { "instance", 1 }, "Instance", NormalisableRange<float> { 0, 1 }, 0,
        AudioParameterFloatAttributes().withCategory(AudioProcessorParameter::outputMeter).withStringFromValueFunction([text = link.ownTag()](float, int) { return text; })));
    for (int n = 0; n < eq::maxBands; ++n) {
        const auto id = [n](const char* s) { return "b" + String(n + 1) + s; }; const auto name = [n](const char* s) { return String(n + 1) + " " + s; };
        auto& b = bands[size_t(n)];
        b.state = choice(id("state"), name("State"), { "Not used", "Off", "On" }, 0);
        b.type = choice(id("type"), name("Type"), { "Bell", "Low shelf", "High shelf", "Low cut", "High cut" }, 0);
        b.freq = number(id("freq"), name("Frequency"), octaves(20, 20000), 1000, hertz, fromHertz);
        b.gain = number(id("gain"), name("Gain"), { -24, 24 }, 0, decibels);
        b.q = number(id("q"), name("Q"), octaves(.1f, 20), 1, [](float v, int) { return String(v, 2); });
        b.slope = choice(id("slope"), name("Slope"), { "12 dB", "24 dB", "48 dB" }, 1);
        b.range = number(id("range"), name("Range"), { -24, 24 }, 0, decibels);
        b.threshold = number(id("threshold"), name("Threshold"), { -80, 0 }, -30, decibels);
        b.ratio = number(id("ratio"), name("Ratio"), skewed(1, 20, 4), 4, [](float v, int) { return String(v, 1) + " : 1"; });
        b.attack = number(id("attack"), name("Attack"), skewed(.1f, 200, 15), 10, milliseconds);
        b.release = number(id("release"), name("Release"), skewed(5, 2000, 150), 120, milliseconds);
        b.when = choice(id("when"), name("Moves when"), { "Louder", "Quieter" }, 0);
        b.hears = choice(id("hears"), name("Hears"), { "This track", "Other track 1", "Other track 2", "Other track 3", "Other track 4" }, 0);
        b.ears = choice(id("ears"), name("Hears what"), { "Its range", "Everything" }, 0);
        b.group = keepParameter(new AudioParameterInt(ParameterID { id("group"), 1 }, name("Link group"), 0, 16, 0, AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return v == 0 ? String("None") : String(v); })));
    }
    for (auto& l : levels) l = float(eq::silence);
    for (int n = 0; n < eq::maxInputs; ++n) names[size_t(n)] = "Other track " + String(n + 1);
    instances().push_back(this);
    startTimerHz(timerHz);
}
DynEqProcessor::~DynEqProcessor() { stopTimer(); std::erase(instances(), this); }

bool DynEqProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    // Stereo only. REAPER would widen the main input along with the track, which moves the others to other pins.
    if (layout.getMainInputChannelSet() != AudioChannelSet::stereo() || layout.getMainOutputChannelSet() != AudioChannelSet::stereo()) return false;
    for (int n = 1; n < layout.inputBuses.size(); ++n) if (const auto& side = layout.getChannelSet(true, n); !side.isDisabled() && side != AudioChannelSet::mono() && side != AudioChannelSet::stereo()) return false;
    return true;
}
void DynEqProcessor::updateLatency() {
    constexpr int ms[] { 0, 2, 5, 10 };
    const int wanted = roundToInt(ms[lookAhead->getIndex()] * .001 * rate());
    if (wanted != getLatencySamples()) setLatencySamples(wanted);
}
void DynEqProcessor::prepareToPlay(double sampleRate, int) { shownRate = sampleRate > 0 ? sampleRate : 44100; engine.prepare(rate()); updateLatency(); }

eq::Band DynEqProcessor::band(int n) const {
    const auto& p = bands[size_t(n)];
    eq::Band b;
    b.on = p.isOn(); b.type = eq::Type(p.type->getIndex()); b.freq = p.freq->get(); b.gain = p.gain->get(); b.q = p.q->get(); b.slope = p.slope->getIndex();
    b.range = p.range->get(); b.threshold = p.threshold->get(); b.ratio = p.ratio->get(); b.attack = p.attack->get(); b.release = p.release->get();
    b.below = p.when->getIndex() == 1; b.source = p.hears->getIndex(); b.wide = p.ears->getIndex() == 1;
    return b;
}
void DynEqProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) {
    ScopedNoDenormals quick;
    eq::Bands now;
    for (int n = 0; n < eq::maxBands; ++n) now[size_t(n)] = band(n);
    engine.set(now, on->get(), output->get(), getLatencySamples());
    engine.listen(isNonRealtime() ? -1 : listening.load(std::memory_order_relaxed)); // never in a render
    eq::Engine::Sides sides;
    for (int n = 0; n < eq::maxInputs && n + 1 < getBusCount(true); ++n) {
        const auto side = getBusBuffer(buffer, true, n + 1);
        if (side.getNumChannels() > 0) { sides.left[size_t(n)] = side.getReadPointer(0); sides.right[size_t(n)] = side.getReadPointer(jmin(1, side.getNumChannels() - 1)); }
    }
    if (buffer.getNumChannels() < 2) return;
    auto *left = buffer.getWritePointer(0), *right = buffer.getWritePointer(1);
    const int samples = buffer.getNumSamples(), wanted = otherInput.load(std::memory_order_relaxed);
    const auto tap = [samples](Tap& to, const float* l, const float* r) { for (int i = 0; i < samples; ++i) to.add((l[i] + r[i]) * .5f); };
    tap(before, left, right);
    if (isPositiveAndBelow(wanted, eq::maxInputs) && sides.left[size_t(wanted)]) tap(other, sides.left[size_t(wanted)], sides.right[size_t(wanted)]);
    engine.process(left, right, sides, samples);
    tap(after, left, right);
    for (int n = 0; n < eq::maxBands; ++n) { levels[size_t(n)].store(float(engine.level(n)), std::memory_order_relaxed); moves[size_t(n)].store(float(engine.moved(n)), std::memory_order_relaxed); }
}

// ---- Changes ----

void DynEqProcessor::put(RangedAudioParameter* p, float value) {
    const float next = p->convertTo0to1(p->getNormalisableRange().snapToLegalValue(value));
    if (std::abs(next - p->getValue()) < 1e-7f) return;
    p->beginChangeGesture(); p->setValueNotifyingHost(next); p->endChangeGesture();
}
void DynEqProcessor::write(int n, const eq::Band& b) {
    auto& p = bands[size_t(n)];
    put(p.type, float(b.type)); put(p.freq, float(b.freq)); put(p.gain, float(b.gain)); put(p.q, float(b.q)); put(p.slope, float(b.slope));
    put(p.range, float(b.range)); put(p.threshold, float(b.threshold)); put(p.ratio, float(b.ratio)); put(p.attack, float(b.attack)); put(p.release, float(b.release));
    put(p.when, b.below); put(p.hears, float(b.source)); put(p.ears, b.wide); put(p.group, 0);
    put(p.state, b.on ? 2 : 1); // last, so it starts with the rest in place
}
void DynEqProcessor::edit(const String& name, const std::function<void()>& change) {
    const bool host = link.scan();
    if (host) link.beginUndo();
    change();
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    if (host) link.endUndo("DynEQ: " + name, ReaperLink::anyChange);
}
int DynEqProcessor::freeBand() const { for (int n = 0; n < eq::maxBands; ++n) if (!bands[size_t(n)].used()) return n; return -1; }
int DynEqProcessor::add(const eq::Band& b) { const int n = freeBand(); if (n >= 0) { write(n, b); selected = n; } return n; }
void DynEqProcessor::remove(int n) {
    edit("Remove band", [&] { put(bands[size_t(n)].state, 0); put(bands[size_t(n)].group, 0); releaseUnused(); });
    if (listeningTo() == n) listen(-1);
    if (selected == n) { selected = -1; for (int i = 0; i < eq::maxBands; ++i) if (bands[size_t(i)].used()) { selected = i; break; } }
}

// ---- Other tracks ----

String DynEqProcessor::connect(const String& track, int& input) {
    input = -1;
    if (!link.scan()) return "This needs REAPER";
    for (int n = 0; n < eq::maxInputs; ++n) if (const auto now = link.listening(n); now.size() == 1 && now.front().guid == track) { input = n; return {}; }
    const auto inUse = [this](int n) { return n == kept || std::any_of(bands.begin(), bands.end(), [n](const auto& b) { return b.used() && b.hears->getIndex() == n + 1; }); };
    for (int pass = 0; pass < 2 && input < 0; ++pass) for (int n = 0; n < eq::maxInputs; ++n) if (!inUse(n) && (pass || link.listening(n).empty())) { input = n; break; }
    if (input < 0) return "It can hear four other tracks at most";
    bool made = false;
    auto problem = link.listenTo(track, {}, input, &made);
    if (problem.isNotEmpty()) { input = -1; return problem; }
    const ScopedLock lock(sendLock);
    ownSends[size_t(input)] = made ? track : String(); // one that was there already isn't ours to remove later
    return {};
}
void DynEqProcessor::releaseUnused() {
    if (!link.connected()) return;
    for (int n = 0; n < eq::maxInputs; ++n) {
        if (n == kept || ownSends[size_t(n)].isEmpty() || std::any_of(bands.begin(), bands.end(), [n](const auto& b) { return b.used() && b.hears->getIndex() == n + 1; })) continue;
        link.stopListening(ownSends[size_t(n)], n);
        const ScopedLock lock(sendLock); ownSends[size_t(n)].clear();
    }
}
String DynEqProcessor::hear(int n, const String& track) {
    String problem;
    edit("Hear " + (track.isEmpty() ? String("this track") : String("another track")), [&] {
        int input = -1;
        if (track.isNotEmpty()) problem = connect(track, input);
        if (problem.isNotEmpty()) return;
        put(bands[size_t(n)].hears, float(input + 1));
        releaseUnused();
    });
    refreshHost();
    return problem;
}
void DynEqProcessor::refreshHost() {
    ticksUntilScan = timerHz;
    if (!link.scan()) return;
    for (int n = 0; n < eq::maxInputs; ++n) {
        StringArray words;
        for (const auto& t : link.listening(n)) words.addIfNotAlreadyThere(t.name);
        names[size_t(n)] = words.isEmpty() ? "Nothing sent (input " + String(n + 1) + ")" : words.joinIntoString(" + ");
    }
}

// Bands with the same group number share their frequency and Q, on any track of the project. One that joins takes
// what the others have; after that a change to any of them reaches the rest.
void DynEqProcessor::matchGroups() {
    const auto* here = link.project();
    for (int n = 0; n < eq::maxBands; ++n) {
        auto& p = bands[size_t(n)]; auto& was = shared[size_t(n)];
        const int group = p.used() ? p.group->get() : 0;
        const bool joined = group != was.group, changed = p.freq->get() != was.freq || p.q->get() != was.q;
        was = { group, p.freq->get(), p.q->get() };
        if (group == 0 || (!joined && !changed)) continue;
        bool matched = false;
        for (auto* peer : instances()) if (peer->link.project() == here) for (int m = 0; m < eq::maxBands && !(joined && matched); ++m) {
            auto& q = peer->bands[size_t(m)]; auto& seen = peer->shared[size_t(m)];
            if ((peer == this && m == n) || !q.used() || q.group->get() != group || seen.group != group) continue;
            matched = true;
            if (joined) { put(p.freq, q.freq->get()); put(p.q, q.q->get()); was = { group, p.freq->get(), p.q->get() }; }
            else { put(q.freq, p.freq->get()); put(q.q, p.q->get()); seen = { group, q.freq->get(), q.q->get() }; }
        }
    }
}
void DynEqProcessor::follow() {
    updateLatency();
    const bool linked = std::any_of(bands.begin(), bands.end(), [](const auto& b) { return b.used() && b.group->get() > 0; });
    if (linked && !link.connected() && --ticksUntilScan <= 0) { ticksUntilScan = timerHz; link.scan(); } // to tell projects apart
    if (linked || std::any_of(shared.begin(), shared.end(), [](const auto& s) { return s.group > 0; })) matchGroups();
}

// ---- Saving ----

void DynEqProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement root("DynEQ");
    root.setAttribute("version", 1); root.setAttribute("selected", selected); root.setAttribute("spread", spread);
    for (auto* p : parameters) root.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    const ScopedLock lock(sendLock);
    for (int n = 0; n < eq::maxInputs; ++n) root.setAttribute("send" + String(n + 1), ownSends[size_t(n)]);
    copyXmlToBinary(root, data);
}
void DynEqProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("DynEQ")) return;
    // Set quietly: the host reads every value again after loading.
    for (auto* p : parameters) if (const auto v = float(xml->getDoubleAttribute(p->paramID, p->convertFrom0to1(p->getDefaultValue()))); std::isfinite(v)) p->setValue(p->convertTo0to1(p->getNormalisableRange().snapToLegalValue(v)));
    selected = jlimit(-1, eq::maxBands - 1, xml->getIntAttribute("selected", -1));
    spread = xml->getIntAttribute("spread", 12); if (spread != 6 && spread != 24) spread = 12;
    const ScopedLock lock(sendLock);
    for (int n = 0; n < eq::maxInputs; ++n) ownSends[size_t(n)] = xml->getStringAttribute("send" + String(n + 1));
    ticksUntilScan = 0;
}

AudioProcessorEditor* DynEqProcessor::createEditor() { return new DynEqEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DynEqProcessor(); }
