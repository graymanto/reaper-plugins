#include "Processor.h"
#include "Editor.h"
using namespace juce;

namespace {
constexpr int timerHz = 60, scansPerSecond = 4, tagParameter = 13 + 3 + 14 * (cs::curveCount - 1) + cs::maxTargets;
String percent(float v, int) { const int tenths = roundToInt(v * 10); return (tenths % 10 == 0 ? String(tenths / 10) : String(tenths / 10.0, 1)) + "%"; }
String milliseconds(float v, int) { return (v < 10 ? String(v, 1) : String(roundToInt(v))) + " ms"; }
String hertz(float v, int) { return String(v, v < 10 ? 2 : 1) + " Hz"; }
String noteWords(int n) { return n == 0 ? String("Any note") : MidiMessage::getMidiNoteName(n - 1, true, true, 4); }
}

CurveProcessor::CurveProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo(), true).withOutput("Output", AudioChannelSet::stereo(), true)
                                      .withInput("Sidechain", AudioChannelSet::stereo(), true)),
      link("CurveShaper", Uuid().toString(), tagParameter),
      links(link, cs::maxTargets, [this](int output, float value) { outputs[size_t(output)]->setValueNotifyingHost(value); }, tagParameter - cs::maxTargets) {
    // Projects keep the order of the parameters, as automation and link sources. So: the first curve's, as they were in
    // the first version, then what came later, always at the end.
    int lane = 0;
    const auto id = [&](const char* name) { return ParameterID { (lane > 0 ? "c" + String(lane + 1) + "_" : String()) + name, 1 }; };
    const auto title = [&](const char* name) { return (lane > 0 ? "Curve " + String(lane + 1) + " " : String()) + name; };
    const auto choice = [&](const char* name, const char* words, const StringArray& choices, int start) { auto* p = new AudioParameterChoice(id(name), title(words), choices, start); addParameter(p); return p; };
    const auto number = [&](const char* name, const char* words, float low, float high, float step, float start, float skew, String (*say)(float, int)) {
        auto* p = new AudioParameterFloat(id(name), title(words), NormalisableRange<float>(low, high, step, skew), start, AudioParameterFloatAttributes().withStringFromValueFunction(say)); addParameter(p); return p; };
    const auto first = [&](Lane& l) {
        l.trigger = choice("trigger", "Trigger", { "Song", "Free", "MIDI note", "MIDI CC", "Sidechain" }, 0);
        l.playback = choice("playback", "Playback", { "Loop", "One-shot", "Ping-pong" }, 0);
        l.beats = choice("beats", "Sync length", { "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "4 beats", "8 beats", "16 beats", "32 beats" }, 6);
        l.rate = number("rate", "Rate", .01f, 20, .01f, 1, .35f, hertz);
        l.depth = number("depth", "Depth", 0, 100, .1f, 100, 1, percent);
        l.offset = number("offset", "Offset", -100, 100, .1f, 0, 1, percent);
        l.phase = number("phase", "Phase", 0, 360, .1f, 0, 1, [](float v, int) { return String(roundToInt(v)) + String::fromUTF8("\xc2\xb0"); });
        l.smooth = number("smooth", "Smooth", 0, 100, .1f, 5, .5f, milliseconds);
        l.threshold = number("threshold", "Sidechain threshold", .001f, 1, .001f, .15f, .5f, [](float v, int) { return String(Decibels::gainToDecibels(v), 1) + " dB"; });
        l.cc = new AudioParameterInt(id("cc"), title("Trigger CC"), 0, 127, 1); addParameter(l.cc);
        l.mode = choice("mode", "Output mode", { "Parameter only", "Volume" }, 0);
    };
    const auto later = [&](Lane& l) {
        l.timing = choice("timing", "Timing", { "Hz", "Tempo" }, 1);
        l.feel = choice("feel", "Feel", { "Straight", "Triplet", "Dotted" }, 0);
        l.note = new AudioParameterInt(id("note"), title("Trigger note"), 0, 128, 0, AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return noteWords(v); })); addParameter(l.note);
    };
    first(lanes[0]);
    addParameter(new AudioParameterBool(ParameterID { "publish", 1 }, "Legacy output switch (unused)", false, AudioParameterBoolAttributes().withAutomatable(false))); // holds its place
    addParameter(modulationOutput = new AudioParameterFloat(ParameterID { "modout", 1 }, "Modulation Output", 0.f, 1.f, 1.f));
    later(lanes[0]);
    for (lane = 1; lane < cs::curveCount; ++lane) { first(lanes[size_t(lane)]); later(lanes[size_t(lane)]); }
    // The meter category makes these read-only outputs, which REAPER links to but never records.
    const auto hidden = AudioParameterFloatAttributes().withCategory(AudioProcessorParameter::outputMeter);
    for (int n = 0; n < cs::maxTargets; ++n)
        addParameter(outputs[size_t(n)] = new AudioParameterFloat(ParameterID { "output" + String(n + 1), 1 }, "Output " + String(n + 1), NormalisableRange<float> { 0, 1 }, 0, hidden));
    // Its text is how this instance recognises itself in REAPER's list of effects.
    addParameter(new AudioParameterFloat(ParameterID { "instance", 1 }, "Instance", NormalisableRange<float> { 0, 1 }, 0,
        AudioParameterFloatAttributes(hidden).withStringFromValueFunction([text = link.ownTag()](float, int) { return text; })));
    jassert(getParameters().size() == tagParameter + 1);
    startTimerHz(timerHz);
}

bool CurveProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    // Stereo only. REAPER would widen the main input along with the track, which moves the sidechain to other pins.
    if (layout.getMainInputChannelSet() != AudioChannelSet::stereo() || layout.getMainOutputChannelSet() != AudioChannelSet::stereo()) return false;
    const auto side = layout.getChannelSet(true, 1);
    return side.isDisabled() || side == AudioChannelSet::mono() || side == AudioChannelSet::stereo();
}
void CurveProcessor::prepareToPlay(double sampleRate, int) {
    rate = sampleRate > 0 ? sampleRate : 44100;
    for (auto& l : lanes) { l.engine.prepare(rate); l.seen = 0; l.lastTrigger = -1; l.active = false; l.value = 1; l.atPhase = 0; }
    forgetWaves();
}
void CurveProcessor::forgetWaves() {
    for (auto* wave : { &waveform, &sideWave }) for (auto& bin : *wave) bin.store(0, std::memory_order_relaxed);
    captureBin = sideBin = -1; capturePeak = captureSide = 0; mainOutline = sideOutline = {};
}

void CurveProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    ScopedNoDenormals quick;
    double ppq = 0, bpm = 120; bool playing = false;
    if (auto* head = getPlayHead()) if (const auto pos = head->getPosition()) {
        if (const auto v = pos->getBpm()) bpm = *v;
        if (const auto v = pos->getPpqPosition()) { ppq = *v; playing = pos->getIsPlaying(); }
    }
    tempo.store(float(bpm), std::memory_order_relaxed);
    const int look = jlimit(0, cs::curveCount - 1, shown.load(std::memory_order_relaxed));
    if (rested.exchange(false, std::memory_order_relaxed)) for (auto& l : lanes) l.engine.reset();
    struct Running { Lane* lane; int trigger, cc, note; bool volume, looked, fire; };
    std::array<Running, cs::curveCount> run; int running = 0;
    bool anyAudio = false;
    for (int n = 0; n < cs::curveCount; ++n) {
        auto& l = lanes[size_t(n)];
        l.shape.tryRead(l.playing, l.seen);
        const bool volume = l.volume(), used = n == 0 || n == look || volume || needed[size_t(n)].load(std::memory_order_relaxed);
        if (!used) { l.active.store(false, std::memory_order_relaxed); l.value.store(1, std::memory_order_relaxed); l.lastTrigger = -1; continue; }
        cs::Settings s;
        const int trigger = l.trigger->getIndex();
        if (trigger != l.lastTrigger) { l.engine.reset(); l.lastTrigger = trigger; }
        s.trigger = trigger == song ? cs::Trigger::transport : trigger == free ? cs::Trigger::free : trigger == sidechain ? cs::Trigger::audio : cs::Trigger::midi;
        s.playback = cs::Playback(l.playback->getIndex());
        s.beats = l.length(); s.hz = l.rate->get(); s.inTempo = l.inTempo(); s.bpm = bpm;
        s.depth = l.depth->get() * .01; s.offset = l.offset->get() * .01; s.phase = l.phase->get() / 360.; s.smoothMs = l.smooth->get(); s.threshold = l.threshold->get();
        l.engine.begin(s);
        anyAudio |= trigger == sidechain;
        run[size_t(running++)] = { &l, trigger, l.cc->get(), l.note->get(), volume, n == look, false };
    }
    if (look != captured) { captured = look; forgetWaves(); }

    auto main = getBusBuffer(buffer, false, 0);
    const auto side = getBusBuffer(buffer, true, 1);
    const double perSample = bpm / (60 * rate);
    const int outlineHold = int(rate * outlineSeconds); const auto outlineFall = float(std::exp(-1 / (rate * .004)));
    std::array<cs::Frame, cs::curveCount> frames {};
    float loudest = 0;
    auto event = midi.begin();
    for (int i = 0; i < buffer.getNumSamples(); ++i) {
        for (; event != midi.end() && (*event).samplePosition <= i; ++event) {
            const auto m = *event;
            if (m.numBytes != 3 || m.data[2] == 0) continue;
            const int kind = m.data[0] & 0xf0, number = m.data[1];
            if (kind == 0x90) lastNote.store(number, std::memory_order_relaxed);
            for (int r = 0; r < running; ++r) { auto& u = run[size_t(r)]; u.fire |= (u.trigger == midiNote && kind == 0x90 && (u.note == 0 || u.note == number + 1)) || (u.trigger == midiCC && kind == 0xb0 && u.cc == number); }
        }
        double peak = 0;
        if (anyAudio) { for (int c = 0; c < side.getNumChannels(); ++c) peak = jmax(peak, double(std::abs(side.getSample(c, i)))); loudest = jmax(loudest, float(peak)); }
        double gain = 1;
        for (int r = 0; r < running; ++r) {
            auto& u = run[size_t(r)];
            auto& f = frames[size_t(r)] = u.lane->engine.tick(u.lane->playing, ppq + perSample * i, playing, u.fire, peak);
            if (u.volume) gain *= f.value;
            if (u.looked && u.trigger == sidechain) { // from the hit on, and only once, or a repeat would draw silence over it
                const int bin = f.first ? jmin(waveformBins - 1, int(f.phase * waveformBins)) : -1;
                if (bin != sideBin) { if (sideBin >= 0) sideWave[size_t(sideBin)].store(captureSide, std::memory_order_relaxed); sideBin = bin; captureSide = 0; }
                captureSide = jmax(captureSide, sideOutline.next(float(peak), outlineHold, outlineFall));
            }
            if (u.looked) { // the waveform, before the volume changes
                const int bin = f.active ? jmin(waveformBins - 1, int(f.phase * waveformBins)) : -1;
                if (bin != captureBin || u.fire) { if (captureBin >= 0) waveform[size_t(captureBin)].store(capturePeak, std::memory_order_relaxed); captureBin = bin; capturePeak = 0; }
                float loud = 0; for (int c = 0; c < main.getNumChannels(); ++c) loud = jmax(loud, std::abs(main.getSample(c, i)));
                loud = mainOutline.next(loud, outlineHold, outlineFall);
                if (bin >= 0) capturePeak = jmax(capturePeak, loud);
            }
            u.fire = false;
        }
        if (gain != 1) for (int c = 0; c < main.getNumChannels(); ++c) main.setSample(c, i, main.getSample(c, i) * float(gain));
    }
    if (captureBin >= 0) waveform[size_t(captureBin)].store(capturePeak, std::memory_order_relaxed);
    if (buffer.getNumSamples() == 0) return;
    for (int r = 0; r < running; ++r) {
        auto& l = *run[size_t(r)].lane; const auto& f = frames[size_t(r)];
        l.atPhase.store(float(f.phase), std::memory_order_relaxed); l.value.store(float(f.value), std::memory_order_relaxed); l.active.store(f.active, std::memory_order_relaxed);
    }
    if (loudest > sideLevel.load(std::memory_order_relaxed)) sideLevel.store(loudest, std::memory_order_relaxed);
    setOutputs();
    lastProcessed.store(jmax(uint32(1), Time::getMillisecondCounter()), std::memory_order_relaxed);
}
void CurveProcessor::setOutputs() {
    for (size_t n = 0; n < moves.size(); ++n) {
        const auto& m = moves[n];
        if (!m.used.load(std::memory_order_acquire)) continue;
        const double source = lanes[size_t(m.lane.load(std::memory_order_relaxed))].value.load(std::memory_order_relaxed);
        const float next = float(range::valueAt(m.from.load(std::memory_order_relaxed), m.to.load(std::memory_order_relaxed), m.bend.load(std::memory_order_relaxed), source));
        if (next != outputs[n]->get()) outputs[n]->setValueNotifyingHost(next);
    }
}

void CurveProcessor::timerCallback() {
    const auto last = lastProcessed.load(std::memory_order_relaxed);
    const bool idle = last == 0 || Time::getMillisecondCounter() - last > 300;
    if (idle && !isNonRealtime()) { // REAPER stops running us when bypassed or offline, which would leave the parameters wherever they were
        rested = true;
        for (auto& l : lanes) { l.value = 1; l.active = false; }
        setOutputs();
    }
    if (const float v = lanes[0].value.load(std::memory_order_relaxed); std::abs(modulationOutput->get() - v) > 1e-4f) modulationOutput->setValueNotifyingHost(v);
    if (!idle) for (const auto& t : model) if (t.distant()) distant.set(t, range::valueAt(t.from, t.to, t.bend, lanes[size_t(t.curve)].value));
    if (--ticksUntilScan <= 0) refreshHost();
    links.letGo(linked(model));
}

LinkSet::List CurveProcessor::linked(const cs::Targets& all) {
    LinkSet::List result;
    for (const auto& t : all) if (!t.distant()) result.push_back({ t.output, t.guid, t.param, t.to }); // at rest, a curve is at the top
    return result;
}
void CurveProcessor::adopt(const cs::Targets& next) {
    { const ScopedLock lock(modelLock); model = next; }
    ++changes;
    std::array<const cs::Target*, cs::maxTargets> by {};
    std::array<bool, cs::curveCount> follow {};
    for (const auto& t : model) { follow[size_t(t.curve)] = true; if (!t.distant()) by[size_t(t.output)] = &t; }
    for (size_t n = 0; n < follow.size(); ++n) needed[n] = follow[n];
    for (size_t n = 0; n < by.size(); ++n) {
        if (by[n]) { moves[n].lane = by[n]->curve; moves[n].from = float(by[n]->from); moves[n].to = float(by[n]->to); moves[n].bend = float(by[n]->bend); }
        moves[n].used.store(by[n] != nullptr, std::memory_order_release);
    }
}
// REAPER only asks for our state again, to undo or save it, once it hears that it changed.
void CurveProcessor::keep(const String& name) { edit(name, [] {}); }
void CurveProcessor::edit(const String& name, const std::function<void()>& change) {
    link.beginUndo();
    change();
    tellHost();
    link.endUndo("CurveShaper: " + name);
}
void CurveProcessor::apply(const cs::Targets& next, const String& name) {
    const auto before = model;
    if (!link.scan()) { edit(name, [&] { adopt(next); }); return; }
    edit(name, [&] { links.move(linked(before), linked(next), [&] { adopt(next); setOutputs(); }); });
    refreshHost();
}
namespace {
// At rest a curve is at the top, so that end is where the parameter is now. The other is a quarter of the way off:
// down if there's room, or if it's loud, so that mapping never turns anything up.
void firstRange(cs::Target& t, double value, const String& shown) {
    t.to = jlimit(0.0, 1.0, value);
    t.from = t.to >= .25 ? t.to - .25 : range::isLoud(t.name, shown.toStdString()) ? 0 : t.to + .25;
}
}
bool CurveProcessor::map(cs::Targets& next, int lane, const std::string& guid, int parameter) {
    const auto* fx = link.find(guid);
    const double value = link.value(guid, parameter);
    cs::Target t;
    t.output = cs::freeOutput(next); t.curve = lane; t.guid = guid; t.param = parameter;
    if (!fx || fx->self || t.output < 0 || value < 0 || std::any_of(next.begin(), next.end(), [&](const auto& o) { return o.guid == guid && o.param == parameter; })) return false;
    t.fx = fx->name.toStdString(); t.name = link.parameterName(guid, parameter).toStdString();
    firstRange(t, value, link.describe(guid, parameter, value));
    next.push_back(t);
    return true;
}
bool CurveProcessor::mapDistant(cs::Targets& next, int lane) {
    cs::Target t; double value = 0;
    t.output = cs::freeOutput(next); t.curve = lane;
    if (t.output < 0 || !distant.lastTouched(t, value) || std::any_of(next.begin(), next.end(), [&](const auto& o) { return o.guid == t.guid && (o.distant() ? o.ident == t.ident : o.param == t.param); })) return false;
    firstRange(t, value, distant.describe(t, value));
    next.push_back(t);
    return true;
}
void CurveProcessor::reconnect(int output) {
    if (!link.scan()) return;
    edit("Connect parameter", [&] {
        setOutputs();
        for (const auto& t : model) if (t.output == output && !t.distant()) links.attach({ t.output, t.guid, t.param, t.to });
    });
    refreshHost();
}

void CurveProcessor::refreshHost() {
    ticksUntilScan = timerHz / scansPerSecond;
    links.check({});
    const bool connected = link.scan();
    distant.chainProject = connected ? link.project() : nullptr;
    auto next = model;
    for (auto& t : next) if (t.distant() && t.fx.empty()) t.fx = distant.effectName(t).toStdString(); // the first version didn't keep it
    if (connected) {
        if (replaced) {
            const auto old = std::exchange(replaced, {});
            links.restored(linked(*old), linked(model), timerHz / 2, [this] { adopt(cs::Targets(model)); setOutputs(); });
        }
        for (auto& t : next) if (!t.distant()) t.guid = links.whereabouts({ t.output, t.guid, t.param, t.to });
    }
    if (next != model) adopt(next);
    links.check(linked(model));
    StringArray names;
    if (connected) for (const auto& t : link.listening()) names.add(t.name);
    source = names.joinIntoString(" + ");
}
String CurveProcessor::listenTo(const String& guid) {
    if (!link.scan()) return guid.isEmpty() ? String() : String("This needs REAPER");
    link.beginUndo();
    String problem;
    const auto keepSend = [this](const String& send) { const ScopedLock lock(modelLock); ownSend = send; };
    if (guid.isEmpty()) { if (ownSend.isNotEmpty()) link.stopListening(ownSend); keepSend({}); }
    else {
        bool made = false;
        problem = link.listenTo(guid, ownSend, 0, &made);
        if (problem.isEmpty() && ownSend != guid) keepSend(made ? guid : String()); // a send that was there already isn't ours to remove later
    }
    tellHost();
    link.endUndo("CurveShaper: Listen to another track", ReaperLink::anyChange);
    refreshHost();
    return problem;
}

// The first version's format, with more in it: PARAM for each parameter, Curve for each shape, and ReaperMapping for
// each target on another track.
void CurveProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement root("CurveShaperState");
    root.setAttribute("version", 2);
    const auto text = [](const std::string& s) { return String::fromUTF8(s.c_str()); };
    for (const auto& l : lanes) for (auto* p : l.all()) { auto* e = root.createNewChildElement("PARAM"); e->setAttribute("id", p->paramID); e->setAttribute("value", double(p->convertFrom0to1(p->getValue()))); }
    for (int n = 0; n < cs::curveCount; ++n) {
        const auto c = lanes[size_t(n)].shape.read();
        auto* curve = root.createNewChildElement("Curve"); curve->setAttribute("version", 2); curve->setAttribute("number", n);
        for (int i = 0; i < c.count; ++i) {
            const auto& p = c.points[size_t(i)]; auto* e = curve->createNewChildElement("Point");
            e->setAttribute("x", p.x); e->setAttribute("y", p.y); e->setAttribute("tension", p.tension); e->setAttribute("shape", int(p.shape));
            e->setAttribute("handle1X", p.handle1X); e->setAttribute("handle2X", p.handle2X); e->setAttribute("handle1Y", p.handle1Y); e->setAttribute("handle2Y", p.handle2Y);
        }
    }
    const ScopedLock lock(modelLock);
    for (const auto& t : model) {
        auto* e = root.createNewChildElement(t.distant() ? "ReaperMapping" : "Target");
        if (t.distant()) { e->setAttribute("track", text(t.track)); e->setAttribute("fx", text(t.guid)); e->setAttribute("parameter", text(t.ident)); e->setAttribute("effect", text(t.fx)); }
        else { e->setAttribute("guid", text(t.guid)); e->setAttribute("fx", text(t.fx)); e->setAttribute("param", t.param); }
        e->setAttribute("name", text(t.name)); e->setAttribute("rangeStart", t.from); e->setAttribute("rangeEnd", t.to); e->setAttribute("bend", t.bend);
        e->setAttribute("output", t.output); e->setAttribute("curve", t.curve);
    }
    auto* v = root.createNewChildElement("View");
    v->setAttribute("curve", shown.load()); v->setAttribute("grid", view.grid); v->setAttribute("snap", view.snap); v->setAttribute("waveform", view.waveform);
    root.setAttribute("ownSend", ownSend);
    copyXmlToBinary(root, data);
}
void CurveProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("CurveShaperState")) return;
    // Read everything first, so that a damaged state changes nothing.
    std::array<cs::Curve, cs::curveCount> shapes;
    for (auto* e : xml->getChildWithTagNameIterator("Curve")) {
        const int number = e->getIntAttribute("number", 0);
        cs::Curve c; c.count = 0;
        if (!isPositiveAndBelow(number, cs::curveCount) || e->getNumChildElements() > cs::Curve::capacity) return;
        for (auto* n : e->getChildWithTagNameIterator("Point")) {
            cs::Point p; p.x = n->getDoubleAttribute("x", -1); p.y = n->getDoubleAttribute("y", -1); p.tension = n->getDoubleAttribute("tension", 9); p.shape = cs::Shape(n->getIntAttribute("shape", -1));
            p.handle1X = n->getDoubleAttribute("handle1X", p.handle1X); p.handle2X = n->getDoubleAttribute("handle2X", p.handle2X);
            p.handle1Y = n->getDoubleAttribute("handle1Y", p.handle1Y); p.handle2Y = n->getDoubleAttribute("handle2Y", p.handle2Y);
            c.points[size_t(c.count++)] = p;
        }
        if (!c.valid()) return;
        shapes[size_t(number)] = c;
    }
    const bool first = xml->getIntAttribute("version", 1) < 2;
    std::map<String, float> values;
    for (auto* e : xml->getChildWithTagNameIterator("PARAM")) if (const auto v = float(e->getDoubleAttribute("value", NAN)); std::isfinite(v)) values[e->getStringAttribute("id")] = v;
    if (first) values.emplace("timing", 0.f); // it knew only Hz
    cs::Targets loaded;
    std::array<bool, cs::maxTargets> seen {};
    const auto share = [](const XmlElement& e, const char* key, double low, double other) { const double v = e.getDoubleAttribute(key, other); return std::isfinite(v) ? jlimit(low, 1.0, v) : other; };
    for (auto* e : xml->getChildIterator()) {
        const bool far = e->hasTagName("ReaperMapping");
        if (!far && !e->hasTagName("Target")) continue;
        cs::Target t;
        t.output = e->getIntAttribute("output", 0); t.curve = jlimit(0, cs::curveCount - 1, e->getIntAttribute("curve", 0));
        const auto text = [&](const char* key) { return e->getStringAttribute(key).toStdString(); };
        if (far) { t.track = text("track"); t.guid = text("fx"); t.ident = text("parameter"); t.fx = text("effect"); if (t.track.empty() || t.guid.empty() || t.ident.empty()) continue; }
        else { t.guid = text("guid"); t.fx = text("fx"); t.param = e->getIntAttribute("param", -1); }
        t.name = text("name"); t.from = share(*e, "rangeStart", 0, 0); t.to = share(*e, "rangeEnd", 0, 1); t.bend = share(*e, "bend", -1, 0);
        if (!isPositiveAndBelow(t.output, cs::maxTargets) || std::exchange(seen[size_t(t.output)], true)) continue;
        loaded.push_back(t);
    }

    // Set quietly: the host reads every value again after loading.
    for (auto& l : lanes) for (auto* p : l.all()) {
        const auto found = values.find(p->paramID);
        p->setValue(found == values.end() ? p->getDefaultValue() : p->convertTo0to1(p->getNormalisableRange().snapToLegalValue(found->second)));
    }
    for (size_t n = 0; n < lanes.size(); ++n) if (!(lanes[n].shape.read() == shapes[n])) lanes[n].shape.publish(shapes[n]);
    if (const auto* v = xml->getChildByName("View"); v && !link.connected()) { // undo leaves the view as it is
        shown = jlimit(0, cs::curveCount - 1, v->getIntAttribute("curve")); view.grid = jlimit(1, 256, v->getIntAttribute("grid", 16)); view.snap = v->getBoolAttribute("snap", true); view.waveform = v->getBoolAttribute("waveform");
    }
    if (!replaced && link.connected()) replaced = model; // an undo or a preset, not a project opening
    { const ScopedLock lock(modelLock); ownSend = xml->getStringAttribute("ownSend"); }
    adopt(loaded);
    // The outputs have to be right straight away, because linked parameters follow them before the audio starts.
    for (const auto& t : loaded) if (!t.distant()) static_cast<AudioProcessorParameter*>(outputs[size_t(t.output)])->setValue(float(range::valueAt(t.from, t.to, t.bend, lanes[size_t(t.curve)].value)));
    ticksUntilScan = 0;
}

AudioProcessorEditor* CurveProcessor::createEditor() { return new CurveEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CurveProcessor(); }
