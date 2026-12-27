#include "Processor.h"
#include "Editor.h"
#include "State.h"
using namespace juce;

namespace {
constexpr int timerHz = 20, scansPerSecond = 4;
constexpr uint32 idleAfterMs = 300;
}

RackProcessor::RackProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo(), true)
                                      .withOutput("Output", AudioChannelSet::stereo(), true)) {
    // The meter category makes these read-only outputs, which REAPER links to but never records.
    const auto hidden = AudioParameterFloatAttributes().withCategory(AudioProcessorParameter::outputMeter);
    for (int n = 0; n < rack::maxLanes; ++n)
        addParameter(outputs[size_t(n)] = new AudioParameterFloat(ParameterID { "lane" + String(n + 1), 1 },
            "Lane " + String(n + 1) + " off", NormalisableRange<float> { 0, 1 }, 0, hidden));
    addParameter(enabled = new AudioParameterBool(ParameterID { "enabled", 1 }, "Enabled", true));
    // Its text is how this instance recognises itself in REAPER's list of effects.
    addParameter(new AudioParameterFloat(ParameterID { "instance", 1 }, "Instance", NormalisableRange<float> { 0, 1 }, 0,
        AudioParameterFloatAttributes(hidden).withStringFromValueFunction([text = tag](float, int) { return text; })));
    publish();
    startTimerHz(timerHz);
}

bool RackProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    return !layout.getMainInputChannelSet().isDisabled() && layout.getMainInputChannelSet() == layout.getMainOutputChannelSet();
}

void RackProcessor::prepareToPlay(double sampleRate, int) { engine.prepare(sampleRate); }

// Audio and MIDI pass through untouched.
void RackProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) {
    exchange->tryRead(*playing, playingRevision);
    double quarters = 0;
    bool running = false;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto ppq = position->getPpqPosition()) { quarters = *ppq; running = position->getIsPlaying(); }
    const auto& values = engine.process(*playing, quarters, running && enabled->get(), buffer.getNumSamples());
    // Compared with the parameter, not our last value, because the message thread also writes it when we're idle.
    for (size_t n = 0; n < outputs.size(); ++n)
        if (values[n] != outputs[n]->get()) outputs[n]->setValueNotifyingHost(values[n]);
    lastProcessed.store(jmax(uint32(1), Time::getMillisecondCounter()), std::memory_order_relaxed);
}

void RackProcessor::timerCallback() {
    // REAPER stops running us when paused, bypassed or offline, which would leave effects as they were.
    const auto last = lastProcessed.load(std::memory_order_relaxed);
    if (!isNonRealtime() && (last == 0 || Time::getMillisecondCounter() - last > idleAfterMs)) restOutputs();
    if (--ticksUntilScan <= 0) refreshHost();
}

void RackProcessor::restOutputs() {
    std::array<float, rack::maxLanes> resting {};
    for (const auto& lane : model.lanes) resting[size_t(lane.output)] = lane.restingOff ? 1.0f : 0.0f;
    for (size_t n = 0; n < outputs.size(); ++n)
        if (outputs[n]->get() != resting[n]) outputs[n]->setValueNotifyingHost(resting[n]);
}

void RackProcessor::refreshHost() {
    ticksUntilScan = timerHz / scansPerSecond;
    links.assign(model.lanes.size(), ReaperHost::Link::released);
    if (!host.scan(tag, tagParameter)) return;
    auto next = model;
    for (auto& lane : next.lanes) {
        host.adoptLinked(lane);
        host.keepWetRange(lane);
    }
    if (next != model) preview(next); // follows REAPER, so it isn't an edit to undo
    for (size_t i = 0; i < model.lanes.size(); ++i) links[i] = host.linkOf(model.lanes[i]);
}

void RackProcessor::publish() {
    if (rack::Snapshot::compile(model, *scratch)) exchange->publish(*scratch);
}

void RackProcessor::preview(const rack::Sequence& next) {
    { const ScopedLock lock(modelLock); model = next; }
    ++changes;
    publish();
}

void RackProcessor::changeLinks(const rack::Sequence& from, rack::Sequence& to, const String& name) {
    const auto sameLink = [](const rack::Lane& a, const rack::Lane& b) {
        return a.attached == b.attached && a.output == b.output && a.fxGuid == b.fxGuid && a.switching == b.switching;
    };
    const auto keeps = [&](const std::vector<rack::Lane>& lanes, const rack::Lane& lane) {
        return std::any_of(lanes.begin(), lanes.end(), [&](const auto& other) { return sameLink(lane, other); });
    };
    std::vector<const rack::Lane*> gone;
    std::vector<rack::Lane*> added;
    for (const auto& lane : from.lanes) if (lane.attached && !keeps(to.lanes, lane)) gone.push_back(&lane);
    for (auto& lane : to.lanes) if (lane.attached && !keeps(from.lanes, lane)) added.push_back(&lane);
    if (!host.scan(tag, tagParameter)) { // no REAPER to change: just say the project needs saving
        preview(to);
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
        return;
    }
    // One named step in REAPER's undo list holds both the lanes and their links.
    host.beginUndo();
    for (const auto* lane : gone) host.release(*lane);
    for (auto* lane : added) lane->attached = host.attach(*lane);
    preview(to);
    host.endUndo("Rack Manager: " + name);
}

void RackProcessor::apply(rack::Sequence next, const String& name) { applyFrom(rack::Sequence(model), std::move(next), name); }

void RackProcessor::applyFrom(const rack::Sequence& before, rack::Sequence next, const String& name) {
    if (before == next) { if (model != next) preview(next); return; }
    changeLinks(before, next, name);
    history.commit(before, model);
    refreshHost();
}

// Attaches a lane whose link failed or was removed, which apply() would see as no change.
void RackProcessor::reconnect(int output) {
    auto from = model;
    auto next = model;
    for (size_t i = 0; i < next.lanes.size(); ++i) {
        const auto link = linkOf(int(i));
        if ((output >= 0 && next.lanes[i].output != output) || link == ReaperHost::Link::ok || link == ReaperHost::Link::late) continue;
        from.lanes[i].attached = false;
        next.lanes[i].attached = true;
    }
    changeLinks(from, next, "Connect effects");
    refreshHost();
}

void RackProcessor::undo() {
    auto target = model;
    if (!history.undo(target)) return;
    changeLinks(rack::Sequence(model), target, "Undo");
    refreshHost();
}
void RackProcessor::redo() {
    auto target = model;
    if (!history.redo(target)) return;
    changeLinks(rack::Sequence(model), target, "Redo");
    refreshHost();
}

void RackProcessor::getStateInformation(MemoryBlock& data) {
    const ScopedLock lock(modelLock);
    auto root = rack::toTree(model);
    root.setProperty("enabled", enabled->get(), nullptr);
    if (const auto xml = root.createXml()) copyXmlToBinary(*xml, data);
}

void RackProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    rack::Sequence loaded;
    if (!xml || !rack::fromTree(ValueTree::fromXml(*xml), loaded)) return;
    // REAPER restores the links itself, both on load and on undo.
    *enabled = xml->getBoolAttribute("enabled", true);
    history = rack::History<rack::Sequence>();
    preview(loaded);
    ticksUntilScan = 0;
}

AudioProcessorEditor* RackProcessor::createEditor() { return new RackEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RackProcessor(); }
