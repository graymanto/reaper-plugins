#include "Processor.h"
#include "Editor.h"
using namespace juce;

GrooveProcessor::GrooveProcessor() : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo()).withOutput("Output", AudioChannelSet::stereo())) {
    const auto percent = AudioParameterIntAttributes().withLabel("%");
    on = add(new AudioParameterBool({ "on", 1 }, "Groove", true));
    timing = add(new AudioParameterInt({ "timing", 1 }, "Timing", 0, 150, 100, percent));
    velocity = add(new AudioParameterInt({ "velocity", 1 }, "Velocity", 0, 150, 100, percent));
    quantize = add(new AudioParameterInt({ "quantize", 1 }, "Quantize", 0, 100, 0, percent));
    random = add(new AudioParameterInt({ "random", 1 }, "Random", 0, 100, 0, percent));
    model = groove::builtIn()[1];
    nextShape = groove::Shape(model);
    incoming.reserve(4096);
    for (auto* b : { &outgoing, &held, &later }) b->ensureSize(65536);
    startTimerHz(5);
}
bool GrooveProcessor::isBusesLayoutSupported(const BusesLayout& layout) const { return layout.getMainInputChannelSet() == layout.getMainOutputChannelSet(); }

groove::Settings GrooveProcessor::amounts() const {
    groove::Settings s;
    s.on = on->get(); s.timing = timing->get() * .01; s.velocity = velocity->get() * .01; s.quantize = quantize->get() * .01; s.random = random->get() * .01;
    s.filter = filter();
    return s;
}
groove::Filter GrooveProcessor::filter() const {
    groove::Filter f;
    f.notes = std::bitset<128>(chosen[1].load(std::memory_order_relaxed)) << 64 | std::bitset<128>(chosen[0].load(std::memory_order_relaxed));
    f.channel = channel.load(std::memory_order_relaxed);
    return f;
}
void GrooveProcessor::setFilter(const groove::Filter& f) {
    const std::bitset<128> low(~0ull);
    chosen[0] = (f.notes & low).to_ullong(); chosen[1] = (f.notes >> 64).to_ullong(); channel = f.channel;
}
std::bitset<128> GrooveProcessor::heard() { const auto high = played[1].exchange(0), low = played[0].exchange(0); return std::bitset<128>(high) << 64 | std::bitset<128>(low); }
// Early notes have to be known in advance. REAPER is told, and makes up for it.
void GrooveProcessor::updateLookAhead(bool onlyLonger) {
    if (getSampleRate() <= 0) return;
    auto s = amounts();
    s.shape = groove::Shape(model);
    const double need = std::ceil(groove::earliest(s, project.slowest(tempo.load())) * 200 - 1e-6) / 200; // whole 5 ms
    const int samples = roundToInt(jmin(1.0, need) * getSampleRate());
    if (samples == ahead.load() || (onlyLonger && samples < ahead.load())) return;
    ahead = samples;
    setLatencySamples(samples);
}
void GrooveProcessor::prepareToPlay(double sampleRate, int block) {
    engine.prepare(sampleRate);
    held.clear();
    line.setSize(jmax(1, getTotalNumInputChannels()), int(sampleRate) + jmax(block, 8192) + 1);
    line.clear(); writeAt = 0;
    follow();
    updateLookAhead(false);
}

void GrooveProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    const int samples = buffer.getNumSamples(), wait = ahead.load();
    auto shape = settings.shape;
    if (const SpinLock::ScopedTryLockType lock(shapeLock); lock.isLocked()) shape = nextShape;
    settings = amounts(); settings.shape = shape;

    groove::Transport t;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition()) {
            t.tempo = position->getBpm().orFallback(120.0);
            if (const auto beat = position->getPpqPosition()) { t.beat = *beat; t.playing = position->getIsPlaying(); }
            if (const auto time = position->getTimeSignature(); time && time->numerator > 0 && time->denominator > 0) t.barLength = 4.0 * time->numerator / time->denominator;
            t.barStart = position->getPpqPositionOfLastBarStart().orFallback(std::floor(t.beat / t.barLength) * t.barLength);
        }
    tempo.store(t.tempo, std::memory_order_relaxed); playing.store(t.playing, std::memory_order_relaxed);
    const double pos = groove::place(t, t.beat) / shape.beats;
    shownPlace.store(t.playing ? pos - std::floor(pos / shape.length) * shape.length : -1, std::memory_order_relaxed);

    incoming.clear(); outgoing.clear();
    for (const auto item : midi) {
        if (item.numBytes > 3) { held.addEvent(item.data, item.numBytes, item.samplePosition + wait); continue; }
        if ((item.data[0] & 0xf0) == 0x90 && item.numBytes == 3 && item.data[2] > 0 && (settings.filter.channel == 0 || settings.filter.channel == (item.data[0] & 15) + 1)) played[size_t(item.data[1] >> 6 & 1)].fetch_or(std::uint64_t(1) << (item.data[1] & 63), std::memory_order_relaxed);
        if (incoming.size() < incoming.capacity()) incoming.push_back({ item.samplePosition, item.data[0], item.numBytes > 1 ? item.data[1] : std::uint8_t(0), item.numBytes > 2 ? item.data[2] : std::uint8_t(0) });
    }
    engine.process(settings, t, wait, incoming.data(), int(incoming.size()), samples, [&](int at, int status, int a, int b) {
        const std::uint8_t bytes[] { std::uint8_t(status), std::uint8_t(a), std::uint8_t(b) };
        outgoing.addEvent(bytes, MidiMessage::getMessageLengthFromFirstByte(bytes[0]), at);
    });
    if (!held.isEmpty()) {
        later.clear();
        for (const auto item : held) { if (item.samplePosition < samples) outgoing.addEvent(item.data, item.numBytes, item.samplePosition); else later.addEvent(item.data, item.numBytes, item.samplePosition - samples); }
        held.swapWith(later);
    }
    midi.swapWith(outgoing);

    const int size = line.getNumSamples();
    if (samples + wait >= size) return;
    for (int c = 0; c < jmin(buffer.getNumChannels(), line.getNumChannels()); ++c) {
        auto* d = buffer.getWritePointer(c); auto* l = line.getWritePointer(c);
        for (int i = 0, w = writeAt, r = (writeAt - wait + size) % size; i < samples; ++i) { l[w] = d[i]; d[i] = l[r]; if (++w == size) w = 0; if (++r == size) r = 0; }
    }
    writeAt = (writeAt + samples) % size;
}

// ---------------------------------------------------------------- the groove ---

void GrooveProcessor::adopt(const groove::Groove& next) {
    model = next; model.tidy();
    const groove::Shape shape(model);
    { const SpinLock::ScopedLockType lock(shapeLock); nextShape = shape; }
    updateLookAhead(playing.load());
}
void GrooveProcessor::setGroove(const groove::Groove& next) {
    if (!beforeEdit) beforeEdit = model;
    adopt(next);
    if (isShared) project.write(sharedId, model); // counted once it's finished
}
void GrooveProcessor::count(const String& id) {
    history[++sharedEdits] = { id, beforeEdit.value_or(model), model };
    if (history.size() > 200) history.erase(history.begin());
}
void GrooveProcessor::choose(const groove::Groove& next, const String& newId) { sharedId = newId; isShared = newId.isNotEmpty(); beforeEdit.reset(); adopt(next); }
void GrooveProcessor::finishEdit(const String& what, bool changedShared) {
    if (isShared && changedShared) count(sharedId);
    beforeEdit.reset();
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); // or REAPER sees nothing to undo
    project.undoPoint(what);
}
void GrooveProcessor::follow() {
    if (std::exchange(restore, false) && sharedId.isNotEmpty()) project.write(sharedId, model);
    groove::Groove now;
    isShared = project.read(sharedId, now); // kept if it goes missing: an undo may bring it back
    if (isShared && !(now == model)) adopt(now);
}
void GrooveProcessor::share(bool yes) {
    if (!project.connected() || yes == isShared) return;
    sharedId = yes ? Uuid().toString().substring(0, 12) : String();
    isShared = yes;
    if (yes) project.write(sharedId, model);
    finishEdit(yes ? "Share groove" : "Stop sharing groove");
}
void GrooveProcessor::removeShared() {
    if (!isShared) return;
    project.remove(sharedId);
    beforeEdit.reset(); count(sharedId);
    choose(model);
    finishEdit("Remove groove from project");
}
String GrooveProcessor::take(bool onlyChosen) {
    auto source = project.selected(onlyChosen ? filter() : groove::Filter());
    if (source.problem.isNotEmpty()) return source.problem;
    auto next = groove::extract(source.hits, model.grid, source.bar, source.length);
    // A name of its own
    const auto pool = project.all();
    String name = source.name;
    for (int n = 2; std::any_of(pool.begin(), pool.end(), [&](const auto& s) { return s.groove.name == name.toStdString(); }); ++n) name = source.name + " " + String(n);
    next.name = name.toStdString(); next.tidy();
    taken = std::move(source);
    takenId = Uuid().toString().substring(0, 12);
    project.write(takenId, next);
    choose(next, takenId);
    finishEdit("Take groove from item");
    return {};
}
void GrooveProcessor::setGrid(int grid) {
    if (grid == model.grid) return;
    auto next = groove::regrid(model, grid);
    if (takenId.isNotEmpty() && takenId == sharedId) { next = groove::extract(taken.hits, grid, taken.bar, taken.length); next.name = model.name; }
    setGroove(next);
    finishEdit("Change grid");
}
void GrooveProcessor::setLength(int length) {
    auto next = model;
    length = jlimit(1, groove::maxSteps, length);
    for (int i = model.length; i < length; ++i) next.steps[size_t(i)] = model.steps[size_t(i % model.length)];
    next.length = length;
    setGroove(next);
    finishEdit("Change length");
}

void GrooveProcessor::getStateInformation(MemoryBlock& data) {
    if (MessageManager::existsAndIsCurrentThread()) follow(); // another track may just have changed it
    XmlElement xml("GroovePool");
    xml.setAttribute("version", 2);
    for (auto* p : all()) xml.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    // With its own copy, so it still works in another project or a render that starts at once.
    xml.setAttribute("groove", String(CharPointer_UTF8(groove::toText(model).c_str())));
    xml.setAttribute("notes", String(groove::toText(filter())));
    xml.setAttribute("shared", sharedId);
    xml.setAttribute("sharedEdits", sharedEdits);
    copyXmlToBinary(xml, data);
}
void GrooveProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("GroovePool")) return;
    for (auto* p : all()) p->setValueNotifyingHost(xml->hasAttribute(p->paramID) ? p->convertTo0to1(float(xml->getDoubleAttribute(p->paramID))) : p->getDefaultValue());
    groove::Filter f; // 0.1 had none
    groove::fromText(xml->getStringAttribute("notes").toStdString(), f);
    setFilter(f);
    groove::Groove next;
    if (!groove::fromText(xml->getStringAttribute("groove").toStdString(), next)) next = model;
    sharedId = xml->getStringAttribute("shared").retainCharacters("0123456789abcdef").substring(0, 32);
    isShared = false; // until the project has been read
    const int edits = xml->getIntAttribute("sharedEdits");
    restore = (hadState || sharedEdits > 0) && edits != sharedEdits; // an undo or redo, and not a project opening
    if (const auto e = history.find(edits < sharedEdits ? edits + 1 : edits); restore && e != history.end() && e->second.id == sharedId) next = edits < sharedEdits ? e->second.before : e->second.after;
    sharedEdits = edits; hadState = true; beforeEdit.reset();
    adopt(next);
}

AudioProcessorEditor* GrooveProcessor::createEditor() { return new GrooveEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GrooveProcessor(); }
