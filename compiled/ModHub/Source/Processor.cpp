#include "Processor.h"
#include "Editor.h"
#include "State.h"
using namespace juce;

namespace {
constexpr int timerHz = 20, scansPerSecond = 4;
constexpr int sceneChannel = 15, firstSceneNote = 36, sceneController = 20; // MIDI channel 16
}

HubProcessor::HubProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo(), true).withInput("Sidechain", AudioChannelSet::stereo(), true)
                                      .withOutput("Output", AudioChannelSet::stereo(), true)),
      link("ModHub", Uuid().toString(), hub::instanceParameter),
      links(link, hub::maxTargets, [this](int output, float value) { outputs[size_t(output)]->setValueNotifyingHost(value); }) {
    // Parameter order is saved in projects as link sources and automation: only ever add at the end.
    // The meter category makes the outputs read-only, so REAPER links to them but never records them.
    const auto hidden = AudioParameterFloatAttributes().withCategory(AudioProcessorParameter::outputMeter);
    for (int n = 0; n < hub::maxTargets; ++n)
        addParameter(outputs[size_t(n)] = new AudioParameterFloat(ParameterID { "output" + String(n + 1), 1 }, "Output " + String(n + 1), NormalisableRange<float> { 0, 1 }, 0, hidden));
    // Its text is how this instance recognises itself in REAPER's list of effects.
    addParameter(new AudioParameterFloat(ParameterID { "instance", 1 }, "Instance", NormalisableRange<float> { 0, 1 }, 0,
        AudioParameterFloatAttributes(hidden).withStringFromValueFunction([text = link.ownTag()](float, int) { return text; })));
    on = add(new AudioParameterBool(ParameterID { "on", 1 }, "On", true));
    scene = add(new AudioParameterFloat(ParameterID { "scene", 1 }, "Scene", NormalisableRange<float> { 1, float(hub::maxScenes) }, 1,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return std::abs(v - std::round(v)) < .005f ? String(roundToInt(v)) : String(v, 2); })));
    const auto percent = AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return String(roundToInt(v * 100)) + "%"; }).withValueFromStringFunction([](const String& s) { return s.getFloatValue() / 100; });
    for (int n = 0; n < hub::maxModulators; ++n) knobs[size_t(n)] = add(new AudioParameterFloat(ParameterID { "knob" + String(n + 1), 1 }, "Knob " + String(n + 1), NormalisableRange<float> { 0, 1 }, 0, percent));
    for (int n = 0; n < hub::maxModulators; ++n) seconds[size_t(n)] = add(new AudioParameterFloat(ParameterID { "second" + String(n + 1), 1 }, "Knob " + String(n + 1) + " up/down", NormalisableRange<float> { 0, 1 }, 0, percent));
    engine.publish(kept);
    startTimerHz(timerHz);
}

bool HubProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    // Stereo only. REAPER would widen the main input along with the track, which moves the sidechain to other pins.
    if (layout.getMainInputChannelSet() != AudioChannelSet::stereo() || layout.getMainOutputChannelSet() != AudioChannelSet::stereo()) return false;
    const auto side = layout.getChannelSet(true, 1);
    return side.isDisabled() || side == AudioChannelSet::mono() || side == AudioChannelSet::stereo();
}
void HubProcessor::prepareToPlay(double r, int) { rate = r; engine.prepare(r); sinceColumn = 0; }

// Audio and MIDI pass through untouched.
void HubProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    ScopedNoDenormals quick;
    hub::Input in;
    in.samples = buffer.getNumSamples();
    if (in.samples <= 0) return;
    if (auto* head_ = getPlayHead()) if (const auto p = head_->getPosition()) {
        in.beats = p->getPpqPosition().orFallback(0); in.bpm = p->getBpm().orFallback(120); in.playing = p->getIsPlaying();
        if (const auto meter = p->getTimeSignature()) { numerator = jmax(1, meter->numerator); denominator = jmax(1, meter->denominator); }
    }
    for (const auto m : midi) {
        if (m.numBytes < 1 || m.numBytes > 3) continue;
        const int status = m.data[0], a = m.numBytes > 1 ? m.data[1] : 0, b = m.numBytes > 2 ? m.data[2] : 0;
        if (scenesFromMidi.load(std::memory_order_relaxed)) {
            if (status == (0x90 | sceneChannel) && b > 0 && isPositiveAndBelow(a - firstSceneNote, hub::maxScenes)) scene->setValueNotifyingHost(scene->convertTo0to1(float(a - firstSceneNote + 1)));
            if (status == (0xb0 | sceneChannel) && a == sceneController) scene->setValueNotifyingHost(scene->convertTo0to1(float(b / 8 + 1)));
        }
        if (in.eventCount < int(events.size())) events[size_t(in.eventCount++)] = { m.samplePosition, status, a, b };
    }
    in.events = events.data();
    const auto main = getBusBuffer(buffer, true, 0), side = getBusBuffer(buffer, true, 1);
    in.left = main.getReadPointer(0); in.right = main.getReadPointer(1);
    if (side.getNumChannels() > 0) { in.sideLeft = side.getReadPointer(0); in.sideRight = side.getReadPointer(side.getNumChannels() > 1 ? 1 : 0); }
    for (size_t n = 0; n < knobs.size(); ++n) { in.knobs[n] = knobs[n]->get(); in.seconds[n] = seconds[n]->get(); }

    const auto& values = engine.process(in, double(scene->get()));
    // Undo also puts back an effect's own value, and REAPER only applies a link again when the output has changed. So
    // after one, every output is a hair off for a few blocks.
    float hair = 0;
    if (const int left = blocksToNudge.load(std::memory_order_relaxed); left > 0) { blocksToNudge = left - 1; if (left > 1) hair = 1e-4f; }
    if (on->get()) for (size_t n = 0; n < values.size(); ++n) if (used[n].load(std::memory_order_acquire)) {
        const float value = values[n] > .5f ? values[n] - hair : values[n] + hair;
        if (value != outputs[n]->get()) outputs[n]->setValueNotifyingHost(value);
    }

    songBeats = in.beats; songPlaying = in.playing; heardController = engine.lastController();
    for (size_t n = 0; n < shares.size(); ++n) shares[n].store(engine.playing()[n], std::memory_order_relaxed);
    sinceColumn += in.samples;
    if (const double size = rate / columnsPerSecond; sinceColumn >= size) {
        const int at = head.load(std::memory_order_relaxed), fill = jmin(8, int(sinceColumn / size)); // long blocks fill several
        sinceColumn -= fill * size;
        for (int slot = 0; slot < hub::maxModulators; ++slot) {
            const auto& s = engine.slot(shownScene.load(std::memory_order_relaxed), slot);
            const float five[] { float(s.value), float(s.second), float(s.weight), float(s.phase), float(s.level) };
            for (int k = 0; k < fill; ++k) for (size_t i = 0; i < 5; ++i) history[size_t(slot)][size_t((at + k) % columns)][i].store(five[i], std::memory_order_relaxed);
        }
        head.store(at + fill, std::memory_order_release);
    }
    lastProcessed.store(jmax(uint32(1), Time::getMillisecondCounter()), std::memory_order_relaxed);
}
HubProcessor::Moment HubProcessor::column(int slot, int n) const noexcept {
    if (n < 0) return {};
    const auto& c = history[size_t(slot)][size_t(n % columns)];
    const auto at = [&](size_t i) { return c[i].load(std::memory_order_relaxed); };
    return { at(0), at(1), at(2), at(3), at(4) };
}

void HubProcessor::rest() { for (const auto& t : kept.targets) if (std::abs(double(outputs[size_t(t.output)]->get()) - t.rest) > 1e-6) outputs[size_t(t.output)]->setValueNotifyingHost(float(t.rest)); }
void HubProcessor::timerCallback() {
    // REAPER stops running us when bypassed or offline, which would leave the parameters wherever they were.
    const auto last = lastProcessed.load(std::memory_order_relaxed);
    if (!on->get() || (!isNonRealtime() && (last == 0 || Time::getMillisecondCounter() - last > 300))) rest();
    shownScene = openScene(); noteTypes();
    if (--ticksUntilScan <= 0) refreshHost();
    links.letGo(linked(kept));
}

LinkSet::List HubProcessor::linked(const hub::Hub& h) {
    LinkSet::List result;
    for (const auto& t : h.targets) result.push_back({ t.output, t.guid, t.param, t.rest });
    return result;
}
void HubProcessor::noteTypes() { for (int n = 0; n < hub::maxModulators; ++n) { const auto* s = kept.scene(openScene()); const auto* m = s ? s->at(n) : nullptr; if (const int type = m ? int(m->type) + 1 : 0; std::exchange(types[size_t(n)], type) != type) began[size_t(n)] = written() + 1; } }
void HubProcessor::adopt(const hub::Hub& next) {
    if (&next != &kept) { const ScopedLock lock(modelLock); kept = next; }
    ++changes; noteTypes();
    scenesFromMidi = kept.scenesFromMidi;
    engine.publish(kept);
    for (int n = 0; n < hub::maxTargets; ++n) {
        const auto* t = kept.target(n);
        // An output needs its value before its link exists, or the parameter would jump.
        if (t && !used[size_t(n)]) outputs[size_t(n)]->setValueNotifyingHost(float(t->rest));
        used[size_t(n)].store(t != nullptr, std::memory_order_release);
    }
}
void HubProcessor::preview(const hub::Hub& next) { adopt(next); }
void HubProcessor::apply(const hub::Hub& changed, const String& name) {
    auto next = changed;
    next.tidy();
    const auto before = linked(kept);
    if (!link.scan()) { adopt(next); tellHost(); return; }
    link.beginUndo();
    links.move(before, linked(next), [&] { adopt(next); });
    tellHost();
    link.endUndo("ModHub: " + name);
    refreshHost();
}
bool HubProcessor::map(hub::Hub& next, int number, int slot, bool second, const std::string& guid, int parameter) {
    auto* s = next.scene(number);
    const auto* fx = link.find(guid);
    const double value = link.value(guid, parameter);
    if (!s || !s->at(slot) || !fx || fx->self || value < 0) return false;
    auto t = std::find_if(next.targets.begin(), next.targets.end(), [&](const auto& x) { return x.guid == guid && x.param == parameter; });
    if (t == next.targets.end()) {
        const int output = next.freeOutput();
        if (output < 0) return false;
        next.targets.push_back({ output, guid, fx->name.toStdString(), link.parameterName(guid, parameter).toStdString(), parameter, value });
        t = next.targets.end() - 1;
    }
    hub::Route r;
    r.slot = slot; r.second = second; r.output = t->output;
    if (std::any_of(s->routes.begin(), s->routes.end(), [&](const auto& o) { return o.sameEnds(r); })) return false;
    std::tie(r.from, r.to) = range::firstRange(t->rest, range::isLoud(t->name, link.describe(guid, parameter, t->rest).toStdString()));
    s->routes.push_back(r);
    return true;
}
void HubProcessor::reconnect(int output) {
    if (!link.scan()) return;
    link.beginUndo();
    for (const auto& t : kept.targets) if (t.output == output) link.attach(t.guid, t.param, t.output);
    link.endUndo("ModHub: Connect parameter");
    refreshHost();
}
void HubProcessor::refreshHost() {
    ticksUntilScan = timerHz / scansPerSecond;
    links.check({});
    if (!link.scan()) return;
    if (replaced) {
        const auto old = std::exchange(replaced, {});
        links.restored(linked(*old), linked(kept), timerHz / 2, [this] { adopt(kept); });
        blocksToNudge = 4;
    }
    auto next = kept;
    for (auto& t : next.targets) t.guid = links.whereabouts({ t.output, t.guid, t.param, t.rest });
    if (next != kept) adopt(next);
    links.check(linked(kept));
    StringArray names;
    for (const auto& t : link.listening()) names.add(t.name);
    source = names.joinIntoString(" + ");
}
void HubProcessor::playScene(double position) { scene->beginChangeGesture(); *scene = float(position); scene->endChangeGesture(); }

String HubProcessor::listenTo(int number, int slot, const String& guid) {
    auto next = kept;
    auto* m = next.scene(number) ? next.scene(number)->at(slot) : nullptr;
    if (!m) return {};
    m->sidechain = guid.isNotEmpty();
    if (!link.scan()) { if (guid.isEmpty()) apply(next, "Listen to this track"); return guid.isEmpty() ? String() : String("This needs REAPER"); }
    link.beginUndo();
    String problem;
    const auto keep = [this](const String& send) { const ScopedLock lock(modelLock); ownSend = send; };
    if (guid.isNotEmpty()) {
        const auto had = link.listening();
        problem = link.listenTo(guid, ownSend);
        // A send that was there already isn't ours to remove later.
        if (problem.isEmpty() && ownSend != guid) keep(std::any_of(had.begin(), had.end(), [&](const auto& t) { return t.guid == guid; }) ? String() : guid);
    } else {
        bool needed = false;
        for (const auto& s : next.scenes) for (const auto& x : s.modulators) needed = needed || x.sidechain;
        if (!needed) { if (ownSend.isNotEmpty()) link.stopListening(ownSend); keep({}); }
    }
    if (problem.isEmpty()) adopt(next);
    tellHost();
    link.endUndo("ModHub: Listen to " + (guid.isEmpty() ? String("this track") : String("another track")), ReaperLink::anyChange);
    refreshHost();
    return problem;
}

void HubProcessor::getStateInformation(MemoryBlock& data) {
    std::unique_ptr<XmlElement> root;
    { const ScopedLock lock(modelLock); root = state::save(kept); root->setAttribute("ownSend", ownSend); }
    for (auto* p : parameters) root->setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    copyXmlToBinary(*root, data);
}
void HubProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml) return;
    const auto loaded = state::load(*xml);
    if (!loaded) return;
    // Set quietly: the host reads every value again after loading.
    for (auto* p : parameters) if (const auto v = float(xml->getDoubleAttribute(p->paramID, p->convertFrom0to1(p->getDefaultValue()))); std::isfinite(v)) p->setValue(p->convertTo0to1(p->getNormalisableRange().snapToLegalValue(v)));
    if (!replaced && link.connected()) replaced = kept; // an undo or a preset, not a project opening
    { const ScopedLock lock(modelLock); ownSend = xml->getStringAttribute("ownSend"); }
    // The outputs have to be right straight away, because linked parameters follow them before the audio starts.
    for (const auto& t : loaded->targets) if (!kept.target(t.output)) static_cast<AudioProcessorParameter*>(outputs[size_t(t.output)])->setValue(float(t.rest));
    for (const auto& t : loaded->targets) if (!kept.target(t.output)) used[size_t(t.output)] = true; // so adopting them doesn't tell the host while it's loading
    adopt(*loaded);
    ticksUntilScan = 0;
}

AudioProcessorEditor* HubProcessor::createEditor() { return new HubEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HubProcessor(); }
