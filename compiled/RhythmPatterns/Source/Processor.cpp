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
    from = add(new AudioParameterChoice({ "from", 1 }, "Follows", { "What you play", "Chords track" }, 0));
    const auto fill8 = [](Bank& bank, const auto& list, bool line, std::initializer_list<const char*> with) { int n = 0; for (const char* name : with) { const auto& w = named(list, name); bank.patterns[size_t(n)] = rhythm::read(w.rate, w.rows, line); bank.names[size_t(n++)] = name; } };
    fill8(banks[1], rhythm::lines, true, { "Root eighths", "Octaves", "Funk", "Rolling", "Acid", "Dotted octaves", "Cascade", "Gated" });
    fill8(banks[0], rhythm::library, false, { "Pop drive", "Campfire", "Syncopated", "Folk roll", "Ballad piano", "Offbeat piano", "Root and fifth", "Funk sixteenths" });
    publish();
    incoming.reserve(4096); part.reserve(4096);
    outgoing.ensureSize(65536);
    startTimerHz(5);
}
bool RhythmProcessor::isBusesLayoutSupported(const BusesLayout& layout) const { return layout.getMainInputChannelSet() == layout.getMainOutputChannelSet(); }
void RhythmProcessor::prepareToPlay(double rate, int) { engine.prepare(rate); perSecond = std::max(1.0, rate); trying = {}; given = {}; givenNotes = {}; song.poll(); }

rhythm::Settings RhythmProcessor::settings() const {
    rhythm::Settings s;
    s.on = on->get(); s.pattern = chosen(); s.guitar = sound->getIndex() == 1; s.strum = strum->get() * .001; s.swing = swing->get() * .005; s.human = human->get() * .01; s.bassOctave = bassOctave->get();
    s.latch = lasts->getIndex() == 1; s.withChord = start->getIndex() == 1; s.fillEvery = fillBars[fillEvery->getIndex()]; s.fill = fill->getIndex();
    s.keysFrom = keys->getIndex() == 0 ? -1 : (keys->getIndex() - 1) * 12; s.channel = channel->getIndex() - 1;
    s.line = isLine(); s.noteLength = noteLength->get() * .01; s.follow = { rhythm::Steps(steps->getIndex()), song.key().value_or(notes::Scale { 0, 0 }) };
    return s;
}

// Audio passes through untouched.
void RhythmProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    if (const int v = version.load(); v != liveVersion) if (const SpinLock::ScopedTryLockType l(lock); l.isLocked()) { live = shared; liveVersion = v; }
    auto s = settings();
    rhythm::Transport t;
    if (auto* head = getPlayHead()) if (const auto position = head->getPosition()) {
        t.tempo = position->getBpm().orFallback(120.0);
        if (const auto beat = position->getPpqPosition()) { t.beat = *beat; t.playing = position->getIsPlaying(); }
        if (const auto time = position->getTimeSignature(); time && time->numerator > 0 && time->denominator > 0) t.barLength = 4.0 * time->numerator / time->denominator;
        t.barStart = position->getPpqPositionOfLastBarStart().orFallback(std::floor(t.beat / t.barLength) * t.barLength);
    }
    incoming.clear(); outgoing.clear();
    const auto out = [&](int at, int status, int a, int b) { const uint8 bytes[] { uint8(status), uint8(a), uint8(b) }; outgoing.addEvent(bytes, MidiMessage::getMessageLengthFromFirstByte(bytes[0]), at); };
    if (stopAll.exchange(false)) { part.push_back({ 0, uint8(0xb0 | tryingChannel), 123, 0 }); given = {}; givenNotes = {}; } // ahead of anything else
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
    // While the song plays, the Chords track takes the place of the notes that come in. Other messages, and keys that choose a pattern, still count.
    const auto& parts = song.live();
    moving.store(t.playing, std::memory_order_relaxed);
    const bool giving = s.on && t.playing && followsTrack() && !trying.count;
    const auto isKey = [&](int pitch) { return s.keysFrom >= 0 && pitch >= s.keysFrom && pitch < s.keysFrom + rhythm::patternCount; };
    if (giving != wasGiving) { wasGiving = giving; part.push_back({ 0, uint8(0xb0 | std::max(0, s.channel)), 123, 0 }); given = {}; givenNotes = {}; }
    for (const auto item : midi) {
        if (item.numBytes > 3) { outgoing.addEvent(item.data, item.numBytes, item.samplePosition); continue; }
        const int kind = item.data[0] & 0xf0, channelIn = item.data[0] & 15;
        if (giving && (kind == 0x80 || kind == 0x90 || (kind == 0xb0 && item.data[1] == 64)) && (s.channel < 0 || channelIn == s.channel) && !isKey(item.data[1])) continue;
        if (incoming.size() < incoming.capacity()) incoming.push_back({ item.samplePosition, item.data[0], item.numBytes > 1 ? item.data[1] : uint8(0), item.numBytes > 2 ? item.data[2] : uint8(0) });
    }
    const double perSample = std::max(1.0, t.tempo) / 60.0 / perSecond;
    size_t next = 0;
    const auto run = [&](int first, int samples, double beat) {
        while (next < incoming.size() && (incoming[next].at < first + samples || first + samples == buffer.getNumSamples()) && part.size() < part.capacity()) { part.push_back(incoming[next++]); part.back().at = std::max(0, part.back().at - first); }
        auto here = t; here.beat = beat;
        engine.process(s, live[size_t(s.line)], here, part.data(), int(part.size()), samples, [&](int at, int status, int a, int b) { out(first + at, status, a, b); });
        part.clear();
    };
    song::split(parts, t.playing, t.beat, perSample, buffer.getNumSamples(), [&](int first, int samples, double beat, double place) {
        if (t.playing) s.follow.key = song.keyAt(true, place).value_or(notes::Scale { 0, 0 });
        if (!giving) { run(first, samples, beat); return; }
        // Scales change a moment early, for hands that do. The track's chords change exactly on time.
        for (int at = first; at < first + samples;) {
            const double now = beat + (at - first) * perSample + perSample * 1e-3;
            const auto* p = song::partAt(parts.chords, now);
            const auto want = p ? std::optional(p->what) : std::nullopt;
            if (want != given || givenLine != s.line || (p && p->from > now - perSample && std::abs(p->from - givenFrom) > 1e-6)) {
                const int ch = std::max(0, s.channel);
                for (int n : givenNotes) part.push_back({ 0, uint8(0x80 | ch), uint8(n), 0 });
                given = want; givenLine = s.line; givenNotes = notesOf(want, s.line); givenFrom = p ? p->from : -1;
                for (int n : givenNotes) part.push_back({ 0, uint8(0x90 | ch), uint8(n), 100 });
            }
            const double left = std::ceil((song::edgeAfter(parts.chords, now) - now) / perSample - 1e-4);
            const int count = left >= first + samples - at ? first + samples - at : std::max(1, int(left));
            run(at, count, beat + (at - first) * perSample);
            at += count;
        }
    });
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
    if (const auto n = waiting(false); n.count) return n;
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
    const bool follows = followsTrack(); bool looped = false;
    s.follow.key = song.base().value_or(notes::Scale { 0, 0 });
    const auto result = items.rewrite("Rhythm Patterns: Write pattern", [&](const ItemNotes& item) -> std::optional<std::vector<ItemNote>> {
        std::vector<rhythm::Note> in;
        if (follows) {
            if (item.loops) { looped = true; return {}; }
            const double begin = item.toQuarters(item.start), end = item.toQuarters(item.end);
            for (const auto& p : song.song().chords) for (int n : notesOf(p.what, s.line)) if (std::min(p.to, end) - std::max(p.from, begin) > 1e-6) in.push_back({ std::max(p.from, begin), std::min(p.to, end), std::max(0, s.channel), n, 100 });
        } else for (const auto& n : item.notes) in.push_back({ item.toQuarters(n.start), item.toQuarters(n.end), n.channel, n.pitch, n.velocity });
        if (in.empty()) return {};
        const auto notes = rhythm::render(std::move(in), banks[size_t(s.line)].patterns, s, item.toQuarters(item.end), [&](double beat) { const auto p = item.placeAt(beat); return rhythm::Transport { true, beat, p.tempo, p.barStart, p.barLength }; }, &song.song());
        std::vector<ItemNote> out;
        for (const auto& n : notes) out.push_back({ item.toTicks(n.start), item.toTicks(n.end), n.channel, n.pitch, n.velocity });
        return out;
    }, [this] { on->beginChangeGesture(); *on = false; on->endChangeGesture(); });
    switch (result) {
        case MidiItems::Result::notReaper: return { false, "This needs REAPER" };
        case MidiItems::Result::noItem: return { false, "Select a MIDI item on this track first" };
        case MidiItems::Result::nothingToDo: return { false, looped ? "This item repeats, and the chords may not. Glue it first." : follows ? "The Chords track has no chords there" : "There are no notes in the selected item" };
        case MidiItems::Result::failed: return { false, "REAPER couldn't change this item, so nothing was written" };
        case MidiItems::Result::done: break;
    }
    return { true, "Written. Patterns are off now, so they don't play twice." };
}

void RhythmProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement xml("RhythmPatterns");
    xml.setAttribute("version", 1);
    for (auto* p : parameters) xml.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    song.save(xml);
    for (int b = 0; b < 2; ++b) for (int i = 0; i < rhythm::patternCount; ++i) { auto* e = xml.createNewChildElement(b ? "Line" : "Pattern"); e->setAttribute("number", i + 1); e->setAttribute("name", banks[size_t(b)].names[size_t(i)]); e->setAttribute("steps", String(rhythm::write(banks[size_t(b)].patterns[size_t(i)]))); }
    copyXmlToBinary(xml, data);
}
void RhythmProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("RhythmPatterns")) return;
    for (auto* p : parameters) p->setValueNotifyingHost(xml->hasAttribute(p->paramID) ? p->convertTo0to1(float(xml->getDoubleAttribute(p->paramID))) : p->getDefaultValue());
    if (!xml->hasAttribute("mode")) mode->setValueNotifyingHost(1); // from 0.1, which had only chords
    song.load(*xml); // until the project is read
    for (int b = 0; b < 2; ++b) for (auto* e : xml->getChildWithTagNameIterator(b ? "Line" : "Pattern")) if (const int n = e->getIntAttribute("number") - 1; n >= 0 && n < rhythm::patternCount)
        if (const auto p = rhythm::readSaved(e->getStringAttribute("steps").toStdString()); p.line == (b == 1)) { banks[size_t(b)].names[size_t(n)] = e->getStringAttribute("name"); banks[size_t(b)].patterns[size_t(n)] = p; }
    publish();
}
AudioProcessorEditor* RhythmProcessor::createEditor() { return new RhythmEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RhythmProcessor(); }
