#include "Processor.h"
#include "Editor.h"
#include "State.h"
#include "../../Shared/Theme.h"
using namespace juce;

namespace {
constexpr int timerHz = 20, scansPerSecond = 4;
constexpr uint32 idleAfterMs = 300;
}

MacroParameter::MacroParameter(int index)
    : AudioParameterFloat(ParameterID { "macro" + String(index + 1), 1 }, "Macro " + String(index + 1), NormalisableRange<float> { 0, 1 }, 0,
        AudioParameterFloatAttributes().withLabel("%")
            .withStringFromValueFunction([](float v, int) { return String(v * 100, 1); })
            .withValueFromStringFunction([](const String& s) { return s.getFloatValue() / 100; })),
      plain("Macro " + String(index + 1)) {}
String MacroParameter::getName(int maximumLength) const {
    const ScopedLock hold(lock);
    return (title.isEmpty() ? plain : plain + " - " + title).substring(0, maximumLength);
}
bool MacroParameter::setTitle(const String& next) {
    const ScopedLock hold(lock);
    if (title == next) return false;
    title = next;
    return true;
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
    for (int n = 0; n < rack::maxMacros; ++n) addParameter(macros[size_t(n)] = new MacroParameter(n));
    for (int n = 0; n < rack::maxTargets; ++n)
        addParameter(targetOutputs[size_t(n)] = new AudioParameterFloat(ParameterID { "target" + String(n + 1), 1 },
            "Macro output " + String(n + 1), NormalisableRange<float> { 0, 1 }, 0, hidden));
    addParameter(pattern = new AudioParameterInt(ParameterID { "pattern", 1 }, "Pattern", 1, rack::maxPatterns, 1,
        AudioParameterIntAttributes().withStringFromValueFunction([this](int value, int) {
            const ScopedLock hold(namesLock);
            const auto& name = patternNames[size_t(jlimit(1, rack::maxPatterns, value) - 1)];
            return name.isEmpty() ? String(value) : String(value) + " - " + name;
        })));
    addParameter(chain = new AudioParameterFloat(ParameterID { "chain", 1 }, "Chain", NormalisableRange<float> { 1, float(rack::maxChains) }, 1,
        AudioParameterFloatAttributes().withStringFromValueFunction([this](float v, int) { return chainText(v); })));
    for (int n = 0; n < rack::maxChains; ++n)
        addParameter(chainOutputs[size_t(n)] = new AudioParameterFloat(ParameterID { "chainLevel" + String(n + 1), 1 },
            "Chain " + String(n + 1) + " output", NormalisableRange<float> { 0, 1 }, 0, hidden));
    targetLinks.fill(ReaperHost::Link::released);
    chainLinks.fill(ReaperHost::Link::released);
    publish();
    startTimerHz(timerHz);
}

bool RackProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    return !layout.getMainInputChannelSet().isDisabled() && layout.getMainInputChannelSet() == layout.getMainOutputChannelSet();
}

void RackProcessor::prepareToPlay(double sampleRate, int) { engine.prepare(sampleRate); chainBlend.prepare(sampleRate); }

// Audio and MIDI pass through untouched.
void RackProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) {
    exchange->tryRead(*playing, playingRevision);
    double quarters = 0, bar = 0;
    bool running = false;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto ppq = position->getPpqPosition()) {
                quarters = *ppq;
                running = position->getIsPlaying();
                const auto meter = position->getTimeSignature().orFallback(AudioPlayHead::TimeSignature { 4, 4 });
                const double length = 4.0 * jmax(1, meter.numerator) / jmax(1, meter.denominator);
                bar = position->getPpqPositionOfLastBarStart().orFallback(std::floor(quarters / length) * length);
            }
    const int number = patternSwitch.next(pattern->get() - 1, playing->switchAtBar, running, quarters, bar);
    playingNow.store(number, std::memory_order_relaxed);
    const auto& values = engine.process(*playing, quarters, running && enabled->get(), buffer.getNumSamples(), number);
    // Compared with the parameter, not our last value, because the message thread also writes it when we're idle.
    for (size_t n = 0; n < outputs.size(); ++n)
        if (values[n] != outputs[n]->get()) outputs[n]->setValueNotifyingHost(values[n]);
    const auto positions = knobs();
    for (size_t n = 0; n < targetOutputs.size(); ++n) {
        const float value = playing->targetValue(int(n), positions, targetOutputs[n]->get());
        if (value != targetOutputs[n]->get()) targetOutputs[n]->setValueNotifyingHost(value);
    }
    setChainOutputs(*playing, chainBlend.process(*playing, playing->chainPosition(chain->get(), positions, number), buffer.getNumSamples()));
    lastProcessed.store(jmax(uint32(1), Time::getMillisecondCounter()), std::memory_order_relaxed);
}

bool RackProcessor::audioIdle() const {
    const auto last = lastProcessed.load(std::memory_order_relaxed);
    return last == 0 || Time::getMillisecondCounter() - last > idleAfterMs;
}

int RackProcessor::playingPattern() const { return audioIdle() ? chosenPattern() : playingNow.load(std::memory_order_relaxed); }
void RackProcessor::choosePattern(int number) {
    if (fromMidi || number == chosenPattern() || number < 0 || number >= rack::maxPatterns) return;
    pattern->beginChangeGesture();
    *pattern = number + 1;
    pattern->endChangeGesture();
}
void RackProcessor::openPattern(int number) {
    auto next = model;
    if (number != model.pattern && next.openPattern(number)) adopt(next);
}
// Undo opens the pattern it changed. Play it too, or following would hide the change straight away.
void RackProcessor::showOpenPattern() {
    if (follow || !model.hasPattern(chosenPattern())) choosePattern(model.pattern);
}

void RackProcessor::timerCallback() {
    // REAPER stops running us when paused, bypassed or offline, which would leave effects as they were.
    if (!isNonRealtime() && audioIdle()) restOutputs();
    if (!rackToBuild.empty()) {
        const auto guids = std::exchange(rackToBuild, {});
        if (host.scan(tag, tagParameter)) host.buildRack(guids);
        ticksUntilScan = 0;
    }
    if (rackToAdd != File()) {
        const auto file = std::exchange(rackToAdd, File());
        if (host.scan(tag, tagParameter)) host.addRack(file);
        ticksUntilScan = 0;
    }
    if (chainWork.kind != ChainWork::nothing) changeChains(std::exchange(chainWork, {}));
    if (--ticksUntilScan <= 0) refreshHost();
}

String RackProcessor::chainText(float position) const {
    const ScopedLock hold(namesLock);
    const auto title = [this](int n) { return String(n + 1) + " - " + chainNames[size_t(n)]; };
    int below = -1, above = -1;
    for (int n = 0; n < rack::maxChains; ++n) if (chainNames[size_t(n)].isNotEmpty()) { if (float(n + 1) <= position) below = n; else if (above < 0) above = n; }
    if (below < 0 && above < 0) return String(position, 2);
    if (below < 0 || above < 0) return title(jmax(below, above));
    const int share = roundToInt(100 * (position - float(below + 1)) / float(above - below));
    return share == 0 ? title(below) : share == 100 ? title(above) : title(below) + " " + String(100 - share) + "% / " + title(above) + " " + String(share) + "%";
}
void RackProcessor::setChainOutputs(const rack::Snapshot& snapshot, const rack::Snapshot::ChainMix& mix) {
    for (int n = 0; n < rack::maxChains; ++n) {
        const float value = snapshot.chainOutput(n, mix[size_t(n)]);
        if (value != chainOutputs[size_t(n)]->get()) chainOutputs[size_t(n)]->setValueNotifyingHost(value);
    }
}
void RackProcessor::restChains() {
    const double position = scratch->chainPosition(chain->get(), knobs(), jlimit(0, rack::maxPatterns - 1, chosenPattern()));
    if (position > 0) setChainOutputs(*scratch, scratch->chainMix(position));
}
double RackProcessor::chainPosition() const { return scratch->chainPosition(chain->get(), knobs(), patternShown()); }
float RackProcessor::chainLevel(int number) const {
    const float value = chainOutputs[size_t(number)]->get();
    return rack::chainFlipped(number) ? 1 - value : value;
}

// Puts effects into parallel containers, or takes a chain out. The whole change is one step in REAPER's undo.
void RackProcessor::changeChains(const ChainWork& work) {
    if (!host.scan(tag, tagParameter)) return;
    auto next = model;
    std::vector<std::string> made;
    double select = 0;
    host.beginUndo();
    const auto add = [&](const std::vector<std::string>& effects, const String& name) {
        const auto guid = host.makeChain(effects, next.chains, name);
        if (!host.scan(tag, tagParameter) || guid.empty()) return;
        auto* added = next.addChain(guid, name.toStdString());
        if (!added) return;
        added->attached = true;
        added->colour = theme::lanes[size_t(added->number) % std::size(theme::lanes)].getARGB();
        select = added->number + 1; // so what was heard before is still heard
    };
    if (work.kind == ChainWork::add && int(next.chains.size()) < rack::maxChains) {
        // The first effects made into a chain get a clean one beside them, ready to blend with.
        if (next.chains.empty()) add({}, "Clean");
        if (!work.effects.empty()) {
            const auto* only = work.effects.size() == 1 ? host.find(work.effects[0]) : nullptr;
            add(work.effects, only ? only->name : "Chain " + String(next.chains.size() + 1));
        } else if (!model.chains.empty()) add({}, "Chain " + String(next.chains.size() + 1));
    }
    if (work.kind == ChainWork::remove) {
        const auto found = std::find_if(next.chains.begin(), next.chains.end(), [&](const auto& c) { return c.number == work.number; });
        if (found != next.chains.end()) {
            const auto guid = found->fxGuid;
            next.removeChain(work.number);
            host.release(*std::find_if(model.chains.begin(), model.chains.end(), [&](const auto& c) { return c.number == work.number; }));
            host.retireChain(guid, next.chains);
            select = next.withoutChain(work.number, chain->get());
            host.scan(tag, tagParameter);
        }
    }
    host.tidyChains(next.chains);
    host.scan(tag, tagParameter);
    if (next.chainSource == rack::ChainSource::selector && select > 0 && float(select) != chain->get()) {
        chain->beginChangeGesture(); *chain = float(select); chain->endChangeGesture();
    }
    moveLinks(rack::Sequence(model), next); // a copy, because it changes the model on the way
    preview(next);
    host.endUndo(work.kind == ChainWork::add ? "Rack Manager: Add chain" : work.kind == ChainWork::remove ? "Rack Manager: Remove chain" : "Rack Manager: Put chains side by side");
    if (work.kind != ChainWork::tidy) { history = rack::History<rack::Sequence>(); showChains = true; } // our undo can't rearrange effects
    refreshHost();
}

std::array<float, rack::maxMacros> RackProcessor::knobs() const {
    std::array<float, rack::maxMacros> result {};
    for (size_t n = 0; n < result.size(); ++n) result[n] = macros[n]->get();
    return result;
}

void RackProcessor::restTargets() {
    const auto positions = knobs();
    for (size_t n = 0; n < targetOutputs.size(); ++n) {
        const float value = scratch->targetValue(int(n), positions, targetOutputs[n]->get());
        if (value != targetOutputs[n]->get()) targetOutputs[n]->setValueNotifyingHost(value);
    }
}

void RackProcessor::restOutputs() {
    restTargets(); // macros and chains keep working while the audio is idle
    restChains();
    std::array<float, rack::maxLanes> resting {};
    for (const auto& lane : model.lanes) resting[size_t(lane.output)] = lane.restingOff ? 1.0f : 0.0f;
    for (size_t n = 0; n < outputs.size(); ++n)
        if (outputs[n]->get() != resting[n]) outputs[n]->setValueNotifyingHost(resting[n]);
}

// If every effect has a new id but the same name and place, this is a copy of the chain the state came from.
void RackProcessor::followNewIds() {
    const auto old = std::exchange(loadedNeighbours, {});
    const auto& chain = host.chain();
    if (old.size() != int(chain.size())) return;
    std::map<std::string, std::string> ids;
    for (int i = 0; i < old.size(); ++i) {
        const auto id = old[i].upToFirstOccurrenceOf(" ", false, false).toStdString();
        if (host.find(id) || old[i].fromFirstOccurrenceOf(" ", false, false) != chain[size_t(i)].name) return;
        ids[id] = chain[size_t(i)].guid.toStdString();
    }
    auto next = model;
    const auto follow = [&](std::string& guid) { if (const auto found = ids.find(guid); found != ids.end()) guid = found->second; };
    for (auto& lane : next.lanes) follow(lane.fxGuid);
    for (auto& macro : next.macros) for (auto& target : macro.targets) follow(target.fxGuid);
    for (auto& c : next.chains) follow(c.fxGuid);
    if (next != model) adopt(next);
}

void RackProcessor::refreshHost() {
    ticksUntilScan = timerHz / scansPerSecond;
    links.assign(model.lanes.size(), ReaperHost::Link::released);
    if (!host.scan(tag, tagParameter)) return;
    if (!loadedNeighbours.isEmpty()) followNewIds();
    StringArray around;
    for (const auto& fx : host.chain()) around.add(fx.guid + " " + fx.name);
    { const ScopedLock lock(modelLock); neighbours = around.joinIntoString("\n"); }
    fromMidi = host.midiPatterns() == ReaperHost::Midi::on;
    if (replaced) {
        // On a normal chain REAPER's undo restores the links along with our state. In a container it
        // restores only our state, so remove the links that no longer belong and add the missing ones.
        const auto old = std::move(*replaced);
        replaced.reset();
        auto fixed = model;
        moveLinks(old, fixed);
        adopt(fixed);
    }
    auto next = model;
    for (auto& lane : next.lanes) {
        host.adoptLinked(lane);
        host.keepWetRange(lane);
    }
    for (auto& macro : next.macros) for (auto& target : macro.targets) host.adoptLinked(target);
    for (auto& c : next.chains) { host.adoptLinked(c); host.keepLink(c); }
    if (next != model) adopt(next); // follows REAPER, so it isn't an edit to undo
    for (size_t i = 0; i < model.lanes.size(); ++i) links[i] = host.linkOf(model.lanes[i]);
    for (const auto& macro : model.macros) for (const auto& target : macro.targets) targetLinks[size_t(target.output)] = host.linkOf(target);
    for (const auto& c : model.chains) chainLinks[size_t(c.number)] = host.linkOf(c);
    tidy = host.chainsTidy(model.chains);
}

void RackProcessor::publish() {
    if (rack::Snapshot::compile(model, *scratch)) exchange->publish(*scratch);
}

void RackProcessor::adopt(const rack::Sequence& next) {
    { const ScopedLock lock(modelLock); model = next; }
    ++changes;
    publish();
}

void RackProcessor::preview(const rack::Sequence& next) {
    adopt(next);
    bool renamed = false;
    for (size_t n = 0; n < macros.size(); ++n) renamed = macros[n]->setTitle(String::fromUTF8(model.macros[n].name.c_str())) || renamed;
    {
        const ScopedLock hold(namesLock);
        for (int n = 0; n < rack::maxPatterns; ++n) {
            const auto* name = model.nameOf(n);
            const auto text = name ? String::fromUTF8(name->c_str()) : String("(empty)");
            renamed = renamed || patternNames[size_t(n)] != text;
            patternNames[size_t(n)] = text;
        }
        std::array<String, rack::maxChains> names;
        for (const auto& c : model.chains) names[size_t(c.number)] = c.name.empty() ? "Chain " + String(c.number + 1) : String::fromUTF8(c.name.c_str());
        renamed = renamed || names != chainNames;
        chainNames = names;
    }
    if (renamed) updateHostDisplay(ChangeDetails().withParameterInfoChanged(true));
}

// Releases the links only `from` has, then makes the ones only `to` has. Needs a recent scan.
void RackProcessor::moveLinks(const rack::Sequence& from, rack::Sequence& to) {
    const auto links = [](auto& sequence) {
        std::pair<std::vector<decltype(&sequence.lanes[0])>, std::vector<decltype(&sequence.macros[0].targets[0])>> found;
        for (auto& lane : sequence.lanes) if (lane.attached) found.first.push_back(&lane);
        for (auto& macro : sequence.macros) for (auto& target : macro.targets) if (target.attached) found.second.push_back(&target);
        return found;
    };
    const auto same = [](const auto& a, const auto& b) {
        if constexpr (std::is_same_v<std::decay_t<decltype(a)>, rack::Lane>) return a.output == b.output && a.fxGuid == b.fxGuid && a.switching == b.switching;
        else return a.output == b.output && a.fxGuid == b.fxGuid && a.param == b.param; // the range and curve are ours, not the link's
    };
    const auto within = [&](const auto& list, const auto& item) { return std::any_of(list.begin(), list.end(), [&](const auto* other) { return same(*other, item); }); };
    const auto [oldLanes, oldTargets] = links(from);
    const auto [newLanes, newTargets] = links(to);
    for (const auto* target : oldTargets) if (!within(newTargets, *target)) host.release(*target);
    for (const auto* lane : oldLanes) if (!within(newLanes, *lane)) host.release(*lane);
    for (auto* lane : newLanes) if (!within(oldLanes, *lane)) lane->attached = host.attach(*lane);
    // The outputs need their values before the links exist, or the parameters would jump for a moment.
    adopt(to);
    restTargets();
    for (auto* target : newTargets) if (!within(oldTargets, *target)) target->attached = host.attach(*target);
    const auto linked = [](const rack::Sequence& s, const rack::Chain& c) {
        return std::any_of(s.chains.begin(), s.chains.end(), [&](const auto& other) { return other.attached && other.number == c.number && other.fxGuid == c.fxGuid; }); };
    for (const auto& c : from.chains) if (c.attached && !linked(to, c)) host.release(c);
    restChains();
    for (auto& c : to.chains) if (c.attached && !linked(from, c)) c.attached = host.attach(c);
}

void RackProcessor::changeLinks(const rack::Sequence& from, rack::Sequence& to, const String& name) {
    if (!host.scan(tag, tagParameter)) { // no REAPER to change: just say the project needs saving
        preview(to);
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
        return;
    }
    // One named step in REAPER's undo list holds both the edit and its links.
    host.beginUndo();
    moveLinks(from, to);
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

// Attaches a link that failed or was removed, which apply() would see as no change.
void RackProcessor::reconnect(int laneOutput, int targetOutput, int chainNumber) {
    auto from = model;
    auto next = model;
    const auto broken = [](ReaperHost::Link link) { return link != ReaperHost::Link::ok && link != ReaperHost::Link::late; };
    for (size_t i = 0; i < next.lanes.size(); ++i) {
        if ((laneOutput != all && next.lanes[i].output != laneOutput) || !broken(linkOf(int(i)))) continue;
        from.lanes[i].attached = false;
        next.lanes[i].attached = true;
    }
    for (size_t m = 0; m < next.macros.size(); ++m) for (size_t i = 0; i < next.macros[m].targets.size(); ++i) {
        auto& target = next.macros[m].targets[i];
        if ((targetOutput != all && target.output != targetOutput) || !broken(targetLink(target.output))) continue;
        from.macros[m].targets[i].attached = false;
        target.attached = true;
    }
    for (size_t i = 0; i < next.chains.size(); ++i) {
        if ((chainNumber != all && next.chains[i].number != chainNumber) || chainLink(next.chains[i].number) == ReaperHost::Link::ok) continue;
        from.chains[i].attached = false;
        next.chains[i].attached = true;
    }
    changeLinks(from, next, "Connect effects");
    refreshHost();
}

void RackProcessor::undo() {
    auto target = model;
    if (!history.undo(target)) return;
    changeLinks(rack::Sequence(model), target, "Undo");
    showOpenPattern();
    refreshHost();
}
void RackProcessor::redo() {
    auto target = model;
    if (!history.redo(target)) return;
    changeLinks(rack::Sequence(model), target, "Redo");
    showOpenPattern();
    refreshHost();
}

void RackProcessor::getStateInformation(MemoryBlock& data) {
    const ScopedLock lock(modelLock);
    auto root = rack::toTree(model);
    root.setProperty("enabled", enabled->get(), nullptr);
    root.setProperty("neighbours", neighbours, nullptr);
    root.setProperty("showMacros", showMacros, nullptr);
    root.setProperty("follow", follow, nullptr);
    root.setProperty("showChains", showChains, nullptr);
    root.setProperty("chain", chain->get(), nullptr);
    root.setProperty("pattern", pattern->get(), nullptr);
    for (int n = 0; n < rack::maxMacros; ++n) root.setProperty("macro" + String(n + 1), macros[size_t(n)]->get(), nullptr);
    if (const auto xml = root.createXml()) copyXmlToBinary(*xml, data);
}

void RackProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    rack::Sequence loaded;
    if (!xml || !rack::fromTree(ValueTree::fromXml(*xml), loaded)) return;
    // REAPER restores the links itself, both on load and on undo.
    *enabled = xml->getBoolAttribute("enabled", true);
    loadedNeighbours = StringArray::fromLines(xml->getStringAttribute("neighbours"));
    showMacros = xml->getBoolAttribute("showMacros", true);
    follow = xml->getBoolAttribute("follow", true);
    showChains = xml->getBoolAttribute("showChains", false);
    history = rack::History<rack::Sequence>();
    if (!replaced && model != rack::Sequence()) replaced = model; // an undo or a preset, not a project opening
    preview(loaded);
    // Set quietly: the host reads every value again after loading. The outputs have to be right
    // straight away, because linked parameters follow them before the audio starts.
    for (int n = 0; n < rack::maxMacros; ++n) {
        const auto value = float(xml->getDoubleAttribute("macro" + String(n + 1), 0));
        static_cast<AudioProcessorParameter*>(macros[size_t(n)])->setValue(std::isfinite(value) ? jlimit(0.f, 1.f, value) : 0.f);
    }
    static_cast<AudioProcessorParameter*>(pattern)->setValue(pattern->convertTo0to1(float(jlimit(1, rack::maxPatterns, xml->getIntAttribute("pattern", 1)))));
    const auto at = float(xml->getDoubleAttribute("chain", 1));
    static_cast<AudioProcessorParameter*>(chain)->setValue(chain->convertTo0to1(std::isfinite(at) ? jlimit(1.f, float(rack::maxChains), at) : 1.f));
    const auto positions = knobs();
    const auto mix = scratch->chainMix(scratch->chainPosition(chain->get(), positions, chosenPattern()));
    for (int n = 0; n < rack::maxChains; ++n) static_cast<AudioProcessorParameter*>(chainOutputs[size_t(n)])->setValue(scratch->chainOutput(n, mix[size_t(n)]));
    for (int n = 0; n < rack::maxTargets; ++n)
        static_cast<AudioProcessorParameter*>(targetOutputs[size_t(n)])->setValue(scratch->targetValue(n, positions, targetOutputs[size_t(n)]->get()));
    ticksUntilScan = 0;
}

AudioProcessorEditor* RackProcessor::createEditor() { return new RackEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RackProcessor(); }
