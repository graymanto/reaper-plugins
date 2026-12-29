#include "Processor.h"
#include "Editor.h"
using namespace juce;

namespace {
constexpr int timerHz = 20, scansPerSecond = 4;
String hertz(float v, int) { return v >= 1000 ? String(v / 1000, v >= 10000 ? 1 : 2) + " kHz" : String(roundToInt(v)) + " Hz"; }
float fromHertz(const String& s) { return s.getFloatValue() * (s.containsIgnoreCase("k") ? 1000.f : 1.f); }
String milliseconds(float v, int) { return v >= 1000 ? String(v / 1000, 2) + " s" : String(v, v < 10 ? 1 : 0) + " ms"; }
String decibels(float v, int) { return String(v, 1) + " dB"; }
NormalisableRange<float> skewed(float low, float high, float centre) { NormalisableRange<float> r(low, high); r.setSkewForCentre(centre); return r; }
}

EnvelopeProcessor::EnvelopeProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo(), true).withInput("Sidechain", AudioChannelSet::stereo(), true)
                                      .withOutput("Output", AudioChannelSet::stereo(), true)),
      link("Envelope Follower", Uuid().toString(), tagParameter) {
    // The meter category makes these read-only outputs, which REAPER links to but never records.
    const auto hidden = AudioParameterFloatAttributes().withCategory(AudioProcessorParameter::outputMeter);
    for (int n = 0; n < env::maxTargets; ++n)
        addParameter(outputs[size_t(n)] = new AudioParameterFloat(ParameterID { "output" + String(n + 1), 1 }, "Output " + String(n + 1), NormalisableRange<float> { 0, 1 }, 0, hidden));
    // Its text is how this instance recognises itself in REAPER's list of effects.
    addParameter(new AudioParameterFloat(ParameterID { "instance", 1 }, "Instance", NormalisableRange<float> { 0, 1 }, 0,
        AudioParameterFloatAttributes(hidden).withStringFromValueFunction([text = link.ownTag()](float, int) { return text; })));
    on = add(new AudioParameterBool(ParameterID { "on", 1 }, "On", true));
    input = add(new AudioParameterChoice(ParameterID { "input", 1 }, "Listen to", { "This track", "Sidechain" }, 0));
    mode = add(new AudioParameterChoice(ParameterID { "mode", 1 }, "Detect", { "Peak", "RMS" }, 0));
    const auto number = [this](const char* id, const char* name, NormalisableRange<float> r, float start, String (*words)(float, int), float (*back)(const String&) = nullptr) {
        auto attributes = AudioParameterFloatAttributes().withStringFromValueFunction(words);
        if (back) attributes = attributes.withValueFromStringFunction(back);
        return add(new AudioParameterFloat(ParameterID { id, 1 }, name, r, start, attributes));
    };
    lowCut = number("lowCut", "Low cut", skewed(20, 20000, 640), 20, [](float v, int n) { return v <= 20.5f ? String("Off") : hertz(v, n); }, fromHertz);
    highCut = number("highCut", "High cut", skewed(20, 20000, 640), 20000, [](float v, int n) { return v >= 19900 ? String("Off") : hertz(v, n); }, fromHertz);
    attack = number("attack", "Attack", skewed(0, 500, 40), 5, milliseconds);
    hold = number("hold", "Hold", skewed(0, 1000, 100), 0, milliseconds);
    release = number("release", "Release", skewed(5, 4000, 250), 200, milliseconds);
    floor = number("floor", "Floor", { -72, -3 }, -40, decibels);
    ceiling = number("ceiling", "Ceiling", { -69, 0 }, -6, decibels);
    for (auto& c : history) for (auto& v : c) v.store(float(env::silence));
    startTimerHz(timerHz);
}

bool EnvelopeProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    // Stereo only. REAPER would widen the main input along with the track, which moves the sidechain to other pins.
    // Any further channels of the track pass the plugin by.
    if (layout.getMainInputChannelSet() != AudioChannelSet::stereo() || layout.getMainOutputChannelSet() != AudioChannelSet::stereo()) return false;
    const auto side = layout.getChannelSet(true, 1);
    return side.isDisabled() || side == AudioChannelSet::mono() || side == AudioChannelSet::stereo();
}
void EnvelopeProcessor::prepareToPlay(double rate, int) { follower.prepare(rate); columnSize = jmax(1, int(rate / columnsPerSecond)); inColumn = 0; columnPeak = 0; }

// Audio passes through untouched.
void EnvelopeProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) {
    ScopedNoDenormals quick;
    env::Settings s;
    s.rms = mode->getIndex() == 1; s.lowCut = lowCut->get(); s.highCut = highCut->get(); s.attack = attack->get(); s.hold = hold->get(); s.release = release->get();
    s.floor = floor->get(); s.ceiling = ceiling->get();
    follower.set(s);
    const auto heard = getBusBuffer(buffer, true, input->getIndex() == 1 ? 1 : 0);
    const float* left = heard.getNumChannels() > 0 ? heard.getReadPointer(0) : nullptr;
    const float* right = heard.getNumChannels() > 1 ? heard.getReadPointer(1) : left;
    for (int i = 0; i < buffer.getNumSamples(); ++i) {
        follower.tick(left ? left[i] : 0, right ? right[i] : 0);
        columnPeak = jmax(columnPeak, follower.heard());
        if (++inColumn < columnSize) continue;
        const int at = head.load(std::memory_order_relaxed);
        auto& c = history[size_t(at % columns)];
        c[0].store(float(env::toDb(columnPeak)), std::memory_order_relaxed); c[1].store(float(env::toDb(follower.envelope())), std::memory_order_relaxed);
        head.store(at + 1, std::memory_order_release);
        inColumn = 0; columnPeak = 0;
    }
    if (buffer.getNumSamples() > 0) setOutputs(on->get() ? follower.value() : 0);
    lastProcessed.store(jmax(uint32(1), Time::getMillisecondCounter()), std::memory_order_relaxed);
}
void EnvelopeProcessor::setOutputs(double value) {
    shown.store(float(value), std::memory_order_relaxed);
    for (size_t n = 0; n < moves.size(); ++n) {
        const auto& m = moves[n];
        if (!m.used.load(std::memory_order_acquire)) continue;
        const float next = float(range::valueAt(m.from.load(std::memory_order_relaxed), m.to.load(std::memory_order_relaxed), m.curve.load(std::memory_order_relaxed), value));
        if (next != outputs[n]->get()) outputs[n]->setValueNotifyingHost(next);
    }
}

void EnvelopeProcessor::timerCallback() {
    // REAPER stops running us when bypassed or offline, which would leave the parameters wherever they were.
    const auto last = lastProcessed.load(std::memory_order_relaxed);
    if (!isNonRealtime() && (last == 0 || Time::getMillisecondCounter() - last > 300)) setOutputs(0);
    if (--ticksUntilScan <= 0) refreshHost();
    letGo();
}

void EnvelopeProcessor::letGo() {
    if (leaving.empty()) return;
    const bool late = --leavingTicks <= 0;
    if (!link.scan()) return;
    std::erase_if(leaving, [&](const auto& t) {
        if (std::any_of(model.begin(), model.end(), [&](const auto& o) { return o.output == t.output; })) return true; // back in use
        if (!late && std::abs(link.value(t.guid, t.param) - t.from) > 1e-4) return false;
        link.release(t.guid, t.param, t.output, t.from);
        return true;
    });
}
void EnvelopeProcessor::adopt(const env::Targets& next) {
    { const ScopedLock lock(modelLock); model = next; }
    ++changes;
    std::array<const env::Target*, env::maxTargets> by {};
    for (const auto& t : model) by[size_t(t.output)] = &t;
    for (size_t n = 0; n < by.size(); ++n) {
        if (by[n]) { moves[n].from = float(by[n]->from); moves[n].to = float(by[n]->to); moves[n].curve = float(by[n]->curve); }
        moves[n].used.store(by[n] != nullptr, std::memory_order_release);
    }
}
void EnvelopeProcessor::preview(const env::Targets& next) { adopt(next); }

// Releases the links only `from` has, then makes the ones only `to` has. Needs a recent scan.
void EnvelopeProcessor::moveLinks(const env::Targets& from, const env::Targets& to) {
    const auto within = [](const env::Targets& list, const env::Target& t) { return std::any_of(list.begin(), list.end(), [&](const auto& o) { return o.output == t.output && o.guid == t.guid && o.param == t.param; }); };
    for (const auto& t : from) if (!within(to, t)) link.release(t.guid, t.param, t.output, t.from);
    adopt(to);
    setOutputs(now()); // the outputs need their values before the links exist, or the parameters would jump
    for (const auto& t : to) if (!within(from, t)) link.attach(t.guid, t.param, t.output);
}
// REAPER only asks for our state again, to undo or save it, once it hears that it changed.
void EnvelopeProcessor::tellHost() { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); }
void EnvelopeProcessor::apply(const env::Targets& next, const String& name) {
    const auto before = model;
    if (!link.scan()) { adopt(next); tellHost(); return; }
    link.beginUndo();
    moveLinks(before, next);
    tellHost();
    link.endUndo("Envelope Follower: " + name);
    refreshHost();
}
bool EnvelopeProcessor::map(env::Targets& next, const std::string& guid, int parameter) {
    const auto* fx = link.find(guid);
    const int output = env::freeOutput(next);
    const double value = link.value(guid, parameter);
    if (!fx || fx->self || output < 0 || value < 0 || std::any_of(next.begin(), next.end(), [&](const auto& t) { return t.guid == guid && t.param == parameter; })) return false;
    const auto name = link.parameterName(guid, parameter).toStdString();
    const auto [from, to] = env::firstRange(value, env::isLoud(name, link.describe(guid, parameter, value).toStdString()));
    next.push_back({ output, guid, fx->name.toStdString(), name, parameter, from, to, 0 });
    return true;
}
void EnvelopeProcessor::reconnect(int output) {
    if (!link.scan()) return;
    link.beginUndo();
    setOutputs(now());
    for (const auto& t : model) if (t.output == output) link.attach(t.guid, t.param, t.output);
    link.endUndo("Envelope Follower: Connect parameter");
    refreshHost();
}

void EnvelopeProcessor::refreshHost() {
    ticksUntilScan = timerHz / scansPerSecond;
    states.fill(ReaperLink::State::lost);
    if (!link.scan()) return;
    if (replaced) {
        // On a normal chain REAPER's undo restores the links along with our state. In a container it restores
        // only our state, so remove the links that no longer belong and add the missing ones.
        const auto old = std::exchange(replaced, {});
        // Changing a parameter here would add an undo step and lose the redo ones. So a link that has to go first
        // carries its parameter back to rest, and is released by letGo() once it's there.
        leaving.clear(); leavingTicks = timerHz / 2;
        for (const auto& t : *old) {
            if (std::any_of(model.begin(), model.end(), [&](const auto& o) { return o.output == t.output; })) continue;
            leaving.push_back(t); outputs[size_t(t.output)]->setValueNotifyingHost(float(t.from));
        }
        auto kept = *old;
        std::erase_if(kept, [this](const auto& t) { return std::any_of(leaving.begin(), leaving.end(), [&](const auto& l) { return l.output == t.output; }); });
        moveLinks(kept, env::Targets(model));
    }
    auto next = model;
    for (auto& t : next) if (!link.find(t.guid)) if (const auto id = link.linkedTo(t.param, t.output); !id.empty()) t.guid = id; // a copied track
    if (next != model) adopt(next);
    for (const auto& t : model) states[size_t(t.output)] = link.stateOf(t.guid, t.param, t.output);
    StringArray names;
    if (input->getIndex() == 1) for (const auto& t : link.listening()) names.add(t.name);
    source = input->getIndex() == 0 ? String("This track") : names.isEmpty() ? String("Sidechain, nothing sent") : names.joinIntoString(" + ");
}

String EnvelopeProcessor::listenTo(const String& guid) {
    const auto choose = [this](int index) { if (input->getIndex() == index) return; input->beginChangeGesture(); *input = index; input->endChangeGesture(); };
    if (!link.scan()) { if (guid.isEmpty()) choose(0); return guid.isEmpty() ? String() : String("This needs REAPER"); }
    link.beginUndo();
    String problem;
    const auto keep = [this](const String& send) { const ScopedLock lock(modelLock); ownSend = send; };
    if (guid.isEmpty()) { if (ownSend.isNotEmpty()) link.stopListening(ownSend); keep({}); }
    else {
        const auto had = link.listening();
        problem = link.listenTo(guid, ownSend);
        // A send that was there already isn't ours to remove later.
        if (problem.isEmpty() && ownSend != guid) keep(std::any_of(had.begin(), had.end(), [&](const auto& t) { return t.guid == guid; }) ? String() : guid);
    }
    if (problem.isEmpty()) choose(guid.isEmpty() ? 0 : 1);
    tellHost();
    link.endUndo("Envelope Follower: Listen to " + (guid.isEmpty() ? String("this track") : String("another track")), ReaperLink::anyChange);
    refreshHost();
    return problem;
}

void EnvelopeProcessor::fitRange() {
    std::vector<double> levels;
    const int end = written();
    for (int n = jmax(0, end - columns + 8); n < end; ++n) levels.push_back(column(n).level);
    double low = 0, high = 0;
    if (!env::fitRange(std::move(levels), low, high)) return;
    for (auto [p, v] : { std::pair { floor, low }, std::pair { ceiling, high } }) { p->beginChangeGesture(); *p = float(v); p->endChangeGesture(); }
}

void EnvelopeProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement root("EnvelopeFollower");
    root.setAttribute("version", 1);
    for (auto* p : parameters) root.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    const ScopedLock lock(modelLock);
    root.setAttribute("ownSend", ownSend);
    for (const auto& t : model) {
        auto* e = root.createNewChildElement("Target");
        e->setAttribute("output", t.output); e->setAttribute("guid", String::fromUTF8(t.guid.c_str())); e->setAttribute("fx", String::fromUTF8(t.fx.c_str())); e->setAttribute("name", String::fromUTF8(t.name.c_str()));
        e->setAttribute("param", t.param); e->setAttribute("from", t.from); e->setAttribute("to", t.to); e->setAttribute("curve", t.curve);
    }
    copyXmlToBinary(root, data);
}
void EnvelopeProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("EnvelopeFollower")) return;
    // Set quietly: the host reads every value again after loading.
    for (auto* p : parameters) if (const auto v = float(xml->getDoubleAttribute(p->paramID, p->convertFrom0to1(p->getDefaultValue()))); std::isfinite(v)) p->setValue(p->convertTo0to1(p->getNormalisableRange().snapToLegalValue(v)));
    env::Targets loaded;
    std::array<bool, env::maxTargets> seen {};
    const auto share = [](const XmlElement& e, const char* key, double low, double other) { const double v = e.getDoubleAttribute(key, other); return std::isfinite(v) ? jlimit(low, 1.0, v) : other; };
    for (auto* e : xml->getChildWithTagNameIterator("Target")) {
        const int output = e->getIntAttribute("output", -1);
        if (!isPositiveAndBelow(output, env::maxTargets) || seen[size_t(output)]) continue;
        seen[size_t(output)] = true;
        loaded.push_back({ output, e->getStringAttribute("guid").toStdString(), e->getStringAttribute("fx").toStdString(), e->getStringAttribute("name").toStdString(),
            e->getIntAttribute("param", -1), share(*e, "from", 0, 0), share(*e, "to", 0, 1), share(*e, "curve", -1, 0) });
    }
    if (!replaced && !model.empty()) replaced = model; // an undo or a preset, not a project opening
    { const ScopedLock lock(modelLock); ownSend = xml->getStringAttribute("ownSend"); }
    adopt(loaded);
    // The outputs have to be right straight away, because linked parameters follow them before the audio starts.
    for (const auto& t : loaded) static_cast<AudioProcessorParameter*>(outputs[size_t(t.output)])->setValue(float(range::valueAt(t.from, t.to, t.curve, now())));
    ticksUntilScan = 0;
}

AudioProcessorEditor* EnvelopeProcessor::createEditor() { return new EnvelopeEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EnvelopeProcessor(); }
