#include "Processor.h"
#include "Editor.h"
using namespace juce;
using rhythm::Pattern;

namespace {
constexpr int fillBars[] { 0, 2, 4, 8, 16 };
template <size_t n> const rhythm::Written& named(const rhythm::Written (&list)[n], const char* name) { for (const auto& w : list) if (String(w.name) == name) return w; jassertfalse; return list[0]; }
}

RhythmProcessor::RhythmProcessor() : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo()).withOutput("Output", AudioChannelSet::stereo())) {
    const auto unit = [](const char* u) { return AudioParameterIntAttributes().withLabel(u); };
    on = add(new AudioParameterBool({ "on", 1 }, "Patterns", true));
    number = add(new AudioParameterInt({ "pattern", 1 }, "Pattern", 1, rhythm::patternCount, 1));
    sound = add(new AudioParameterChoice({ "sound", 1 }, "Notes", { "As you play them", "As a guitar" }, 0));
    strum = add(new AudioParameterInt({ "strum", 1 }, "Strum", 0, 150, 30, unit(" ms")));
    swing = add(new AudioParameterInt({ "swing", 1 }, "Swing", 0, 100, 0, unit("%")));
    human = add(new AudioParameterInt({ "human", 1 }, "Human", 0, 100, 0, unit("%")));
    bassOctave = add(new AudioParameterInt({ "bass", 1 }, "Octave", -2, 2, 0, AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return v > 0 ? "+" + String(v) : String(v); })));
    lasts = add(new AudioParameterChoice({ "lasts", 1 }, "Plays", { "While held", "Until the next one" }, 0));
    start = add(new AudioParameterChoice({ "start", 1 }, "Starts", { "With the bar", "With each note or chord" }, 0));
    fillEvery = add(new AudioParameterChoice({ "fillEvery", 1 }, "Fill every", { "Never", "2 bars", "4 bars", "8 bars", "16 bars" }, 0));
    StringArray numbers, places { "Off" }, channels { "All" };
    for (int i = 1; i <= rhythm::patternCount; ++i) numbers.add(String(i));
    for (int o = -1; o <= 8; ++o) places.add("C" + String(o));
    for (int i = 1; i <= 16; ++i) channels.add(String(i));
    fill = add(new AudioParameterChoice({ "fill", 1 }, "Fill with", numbers, rhythm::patternCount - 1));
    keys = add(new AudioParameterChoice({ "keys", 1 }, "Pattern keys", places, 0));
    channel = add(new AudioParameterChoice({ "channel", 1 }, "Channel", channels, 0));
    mode = add(new AudioParameterChoice({ "mode", 1 }, "Mode", { "One note", "Chord" }, 0));
    noteLength = add(new AudioParameterInt({ "noteLength", 1 }, "Note length", 10, 110, 100, unit("%")));
    steps = add(new AudioParameterChoice({ "steps", 1 }, "Steps", { "Project's key", "Major", "Minor" }, 0));
    const auto fill8 = [](Bank& bank, const auto& list, bool line, std::initializer_list<const char*> with) { int n = 0; for (const char* name : with) { const auto& w = named(list, name); bank.patterns[size_t(n)] = rhythm::read(w.rate, w.rows, line); bank.names[size_t(n++)] = name; } };
    fill8(banks[1], rhythm::lines, true, { "Root eighths", "Octaves", "Funk", "Rolling", "Acid", "Dotted octaves", "Cascade", "Gated" });
    fill8(banks[0], rhythm::library, false, { "Pop drive", "Campfire", "Syncopated", "Folk roll", "Ballad piano", "Offbeat piano", "Root and fifth", "Funk sixteenths" });
    publish();
    incoming.reserve(4096);
    outgoing.ensureSize(65536);
    startTimerHz(5);
}
bool RhythmProcessor::isBusesLayoutSupported(const BusesLayout& layout) const { return layout.getMainInputChannelSet() == layout.getMainOutputChannelSet(); }
void RhythmProcessor::prepareToPlay(double rate, int) { engine.prepare(rate); trying = {}; }

rhythm::Settings RhythmProcessor::settings() const {
    rhythm::Settings s;
    s.on = on->get(); s.pattern = chosen(); s.guitar = sound->getIndex() == 1; s.strum = strum->get() * .001; s.swing = swing->get() * .005; s.human = human->get() * .01; s.bassOctave = bassOctave->get();
    s.latch = lasts->getIndex() == 1; s.withChord = start->getIndex() == 1; s.fillEvery = fillBars[fillEvery->getIndex()]; s.fill = fill->getIndex();
    s.keysFrom = keys->getIndex() == 0 ? -1 : (keys->getIndex() - 1) * 12; s.channel = channel->getIndex() - 1;
    s.line = isLine(); s.noteLength = noteLength->get() * .01; s.follow = { rhythm::Steps(steps->getIndex()), unpack(sharedKey.load()) };
    return s;
}

// Audio passes through untouched.
void RhythmProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    if (const int v = version.load(); v != liveVersion) if (const SpinLock::ScopedTryLockType l(lock); l.isLocked()) { live = shared; liveVersion = v; }
    const auto s = settings();
    rhythm::Transport t;
    if (auto* head = getPlayHead()) if (const auto position = head->getPosition()) {
        t.tempo = position->getBpm().orFallback(120.0);
        if (const auto beat = position->getPpqPosition()) { t.beat = *beat; t.playing = position->getIsPlaying(); }
        if (const auto time = position->getTimeSignature(); time && time->numerator > 0 && time->denominator > 0) t.barLength = 4.0 * time->numerator / time->denominator;
        t.barStart = position->getPpqPositionOfLastBarStart().orFallback(std::floor(t.beat / t.barLength) * t.barLength);
    }
    incoming.clear(); outgoing.clear();
    const auto out = [&](int at, int status, int a, int b) { const uint8 bytes[] { uint8(status), uint8(a), uint8(b) }; outgoing.addEvent(bytes, MidiMessage::getMessageLengthFromFirstByte(bytes[0]), at); };
    if (stopAll.exchange(false)) incoming.push_back({ 0, uint8(0xb0 | tryingChannel), 123, 0 });
    // What Try holds comes in like anything else
    const auto letGo = [&] { for (int p : trying) incoming.push_back({ 0, uint8(0x80 | tryingChannel), uint8(p), 0 }); trying = {}; };
    if (trying.count && tryingLine != s.line) letGo(); // and take what suits the other mode
    if (const bool want = hearing.load() && s.on; want != (trying.count > 0)) {
        if (want) {
            tryingLine = s.line; trying = last[size_t(s.line)];
            if (!trying.count) { if (s.line) trying.add(36); else for (int p : { 60, 64, 67 }) trying.add(p); }
            tryingChannel = std::max(0, s.channel);
            for (int p : trying) incoming.push_back({ 0, uint8(0x90 | tryingChannel), uint8(p), 96 });
        } else letGo();
    }
    for (const auto item : midi) {
        if (item.numBytes > 3) { outgoing.addEvent(item.data, item.numBytes, item.samplePosition); continue; }
        if (incoming.size() < incoming.capacity()) incoming.push_back({ item.samplePosition, item.data[0], item.numBytes > 1 ? item.data[1] : uint8(0), item.numBytes > 2 ? item.data[2] : uint8(0) });
    }
    engine.process(s, live[size_t(s.line)], t, incoming.data(), int(incoming.size()), buffer.getNumSamples(), out);
    const auto& chord = engine.chord();
    held.store(chord.count > 0, std::memory_order_relaxed);
    if (chord.count && !(chord == last[size_t(s.line)])) last[size_t(s.line)] = chord;
    if (s.line && engine.lead().pitch >= 0) shownLead.store(engine.lead().pitch | int(engine.lead().chord << 8), std::memory_order_relaxed);
    if (chord.count && !s.line) {
        uint64 low = 0, high = 0; for (int p : chord) (p < 64 ? low : high) |= uint64(1) << (p % 64);
        chordLow.store(low, std::memory_order_relaxed); chordHigh.store(high, std::memory_order_relaxed);
    }
    shownPattern.store(chord.count ? engine.shownPattern() : engine.keyed() >= 0 && s.keysFrom >= 0 ? engine.keyed() : s.pattern, std::memory_order_relaxed);
    shownStep.store(engine.shownStep(), std::memory_order_relaxed);
    midi.swapWith(outgoing);
}
chords::Notes RhythmProcessor::heldChord() const {
    chords::Notes n; const uint64 bits[] { chordLow.load(std::memory_order_relaxed), chordHigh.load(std::memory_order_relaxed) };
    for (int p = 0; p < 128; ++p) if (bits[p / 64] >> (p % 64) & 1) n.add(p);
    return n;
}

void RhythmProcessor::publish() { { const SpinLock::ScopedLockType l(lock); for (size_t i = 0; i < 2; ++i) shared[i] = banks[i].patterns; } ++version; ++changed; }
void RhythmProcessor::show(const Pattern& p) { auto& now = banks[size_t(isLine())].patterns[size_t(chosen())]; if (now == p || p.line != isLine()) return; now = p; now.tidy(); publish(); }
void RhythmProcessor::change(const Pattern& p, const char* what, const std::optional<String>& name) { show(p); if (auto& now = banks[size_t(isLine())].names[size_t(chosen())]; name && now != *name) { now = *name; ++changed; } finishEdit(what); }
void RhythmProcessor::rename(int n, const String& name) { auto& now = banks[size_t(isLine())].names[size_t(n)]; if (now == name) return; now = name; ++changed; finishEdit("Rhythm Patterns: Name pattern"); }
void RhythmProcessor::choose(int n) { if (n == chosen()) return; number->beginChangeGesture(); *number = n + 1; number->endChangeGesture(); }

std::pair<bool, String> RhythmProcessor::write() {
    auto s = settings(); s.on = true;
    const auto result = items.rewrite("Rhythm Patterns: Write pattern", [&](const ItemNotes& item) -> std::optional<std::vector<ItemNote>> {
        if (item.notes.empty()) return {};
        std::vector<rhythm::Note> in;
        for (const auto& n : item.notes) in.push_back({ item.toQuarters(n.start), item.toQuarters(n.end), n.channel, n.pitch, n.velocity });
        const auto notes = rhythm::render(std::move(in), banks[size_t(s.line)].patterns, s, item.toQuarters(item.end), [&](double beat) { const auto p = item.placeAt(beat); return rhythm::Transport { true, beat, p.tempo, p.barStart, p.barLength }; });
        std::vector<ItemNote> out;
        for (const auto& n : notes) out.push_back({ item.toTicks(n.start), item.toTicks(n.end), n.channel, n.pitch, n.velocity });
        return out;
    }, [this] { on->beginChangeGesture(); *on = false; on->endChangeGesture(); });
    switch (result) {
        case MidiItems::Result::notReaper: return { false, "This needs REAPER" };
        case MidiItems::Result::noItem: return { false, "Select a MIDI item on this track first" };
        case MidiItems::Result::nothingToDo: return { false, "There are no notes in the selected item" };
        case MidiItems::Result::done: break;
    }
    return { true, "Written. Patterns are off now, so they don't play twice." };
}

void RhythmProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement xml("RhythmPatterns");
    xml.setAttribute("version", 1);
    for (auto* p : parameters) xml.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    if (const auto k = projectKey()) xml.setAttribute("projectKey", String(notes::keyText(*k)));
    for (int b = 0; b < 2; ++b) for (int i = 0; i < rhythm::patternCount; ++i) { auto* e = xml.createNewChildElement(b ? "Line" : "Pattern"); e->setAttribute("number", i + 1); e->setAttribute("name", banks[size_t(b)].names[size_t(i)]); e->setAttribute("steps", String(rhythm::write(banks[size_t(b)].patterns[size_t(i)]))); }
    copyXmlToBinary(xml, data);
}
void RhythmProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("RhythmPatterns")) return;
    for (auto* p : parameters) p->setValueNotifyingHost(xml->hasAttribute(p->paramID) ? p->convertTo0to1(float(xml->getDoubleAttribute(p->paramID))) : p->getDefaultValue());
    if (!xml->hasAttribute("mode")) mode->setValueNotifyingHost(1); // from 0.1, which had only chords
    if (notes::Scale k; notes::readKey(xml->getStringAttribute("projectKey").toRawUTF8(), k)) sharedKey = pack(k); // until the project is read
    for (int b = 0; b < 2; ++b) for (auto* e : xml->getChildWithTagNameIterator(b ? "Line" : "Pattern")) if (const int n = e->getIntAttribute("number") - 1; n >= 0 && n < rhythm::patternCount)
        if (const auto p = rhythm::readSaved(e->getStringAttribute("steps").toStdString()); p.line == (b == 1)) { banks[size_t(b)].names[size_t(n)] = e->getStringAttribute("name"); banks[size_t(b)].patterns[size_t(n)] = p; }
    publish();
}
AudioProcessorEditor* RhythmProcessor::createEditor() { return new RhythmEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RhythmProcessor(); }
