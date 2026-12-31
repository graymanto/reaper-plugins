#include "Processor.h"
#include "Editor.h"
using namespace juce;

namespace {
constexpr double rates[] { 4, 2, 1, .5, .25, .125, 4.0 / 3, 2.0 / 3, 1.0 / 3, 1.0 / 6, 1.0 / 12, 1.5, .75, .375 };
StringArray rateNames() { return { "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32", "1/2 triplet", "1/4 triplet", "1/8 triplet", "1/16 triplet", "1/32 triplet", "1/4 dotted", "1/8 dotted", "1/16 dotted" }; }
const char* const fields[] { "on", "velocity", "gate", "shift", "repeats", "chance", "every", "turn" };
std::array<int, 8> read(const notes::Step& s) { return { s.on, s.velocity, s.gate, s.shift, s.repeats, s.chance, s.every, s.turn }; }
notes::Step write(const std::array<int, 8>& v) { return { v[0] != 0, v[1], v[2], v[3], v[4], v[5], v[6], v[7] }; }
}

NoteProcessor::NoteProcessor() : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo()).withOutput("Output", AudioChannelSet::stereo())) {
    StringArray roots, scaleNames;
    for (auto* n : notes::noteNames) roots.add(n);
    for (auto& s : notes::scales) scaleNames.add(s.name);
    const auto percent = AudioParameterIntAttributes().withLabel("%");
    arp = add(new AudioParameterBool({ "arp", 1 }, "Arpeggio", true));
    order = add(new AudioParameterChoice({ "order", 1 }, "Order", { "Up", "Down", "Up and down", "Down and up", "As played", "Random", "Chord" }, 0));
    rate = add(new AudioParameterChoice({ "rate", 1 }, "Rate", rateNames(), 4));
    steps = add(new AudioParameterInt({ "steps", 1 }, "Steps", 1, notes::maxSteps, 8));
    octaves = add(new AudioParameterInt({ "octaves", 1 }, "Octaves", 1, 4, 1));
    swing = add(new AudioParameterInt({ "swing", 1 }, "Swing", 0, 100, 0, percent));
    gate = add(new AudioParameterInt({ "gate", 1 }, "Length", 10, 200, 100, percent));
    start = add(new AudioParameterChoice({ "start", 1 }, "Start", { "With the song", "With the first note" }, 0));
    latch = add(new AudioParameterBool({ "latch", 1 }, "Latch", false));
    snap = add(new AudioParameterBool({ "snap", 1 }, "Scale", false));
    source = add(new AudioParameterChoice({ "source", 1 }, "Key", { "Project", "Own" }, 0));
    root = add(new AudioParameterChoice({ "root", 1 }, "Own root", roots, 0));
    scale = add(new AudioParameterChoice({ "scale", 1 }, "Own scale", scaleNames, 0));
    how = add(new AudioParameterChoice({ "how", 1 }, "Other notes", { "Nearest", "Down", "Up", "Leave out" }, 0));

    chance = add(new AudioParameterBool({ "chance", 2 }, "Chance", false));
    odds = add(new AudioParameterInt({ "odds", 2 }, "Notes that play", 0, 100, 100, percent));
    who = add(new AudioParameterChoice({ "who", 2 }, "Chance applies to", { "Whole chords", "Each note" }, 0));
    bars = add(new AudioParameterInt({ "bars", 2 }, "Pattern of bars", 1, notes::maxBars, 1));
    vary = add(new AudioParameterInt({ "vary", 2 }, "Vary velocity", 0, 100, 0, percent));
    chord = add(new AudioParameterBool({ "chord", 2 }, "Chord", false));
    chordSteps = add(new AudioParameterChoice({ "chordSteps", 2 }, "Chord steps", { "Steps of the scale", "Semitones" }, 0));
    for (int i = 0; i < notes::maxVoices; ++i) voices[size_t(i)] = add(new AudioParameterInt({ "voice" + String(i + 1), 2 }, "Chord note " + String(i + 1), -24, 24, i == 0 ? 2 : i == 1 ? 4 : 0));
    invert = add(new AudioParameterInt({ "invert", 2 }, "Inversion", 0, notes::maxVoices, 0));
    added = add(new AudioParameterInt({ "added", 2 }, "Added notes", 1, 200, 100, percent));
    strum = add(new AudioParameterBool({ "strum", 2 }, "Strum", false));
    way = add(new AudioParameterChoice({ "way", 2 }, "Strum direction", { "Low to high", "High to low", "Up on the beat, down off it" }, 0));
    gap = add(new AudioParameterInt({ "gap", 2 }, "Time between notes", 1, 200, 20, AudioParameterIntAttributes().withLabel(" ms")));
    fade = add(new AudioParameterInt({ "fade", 2 }, "Fade", 0, 100, 0, percent));
    echo = add(new AudioParameterBool({ "echo", 2 }, "Echo", false));
    echoTime = add(new AudioParameterChoice({ "echoTime", 2 }, "Echo time", rateNames(), 3));
    echoes = add(new AudioParameterInt({ "echoes", 2 }, "Echoes", 1, notes::maxEchoes, 3));
    keep = add(new AudioParameterInt({ "keep", 2 }, "Echo level", 10, 100, 70, percent));
    echoShift = add(new AudioParameterInt({ "echoShift", 2 }, "Echo shift", -12, 12, 0));
    keeps = add(new AudioParameterChoice({ "keeps", 3 }, "Keep notes to", { "The scale", "The chord" }, 0));
    incoming.reserve(4096);
    outgoing.ensureSize(65536);
    startTimerHz(5);
}

bool NoteProcessor::isBusesLayoutSupported(const BusesLayout& layout) const { return layout.getMainInputChannelSet() == layout.getMainOutputChannelSet(); }

void NoteProcessor::prepareToPlay(double sampleRate, int) {
    chain.prepare(sampleRate); perSecond = std::max(1.0, sampleRate);
    for (auto& word : lit) word = 0;
    project.poll();
}

// Audio passes through untouched.
void NoteProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    auto& a = settings.arp;
    a.arp = arp->get(); a.latch = latch->get(); a.followSong = start->getIndex() == 0;
    a.order = notes::Order(order->getIndex()); a.octaves = octaves->get();
    a.rate = rates[rate->getIndex()]; a.swing = swing->get() * .005; a.gate = gate->get() * .01;
    if (const SpinLock::ScopedTryLockType lock(patternLock); lock.isLocked()) a.pattern = model;
    a.pattern.length = steps->get();
    a.how = notes::Snap(how->getIndex());
    settings.chance = chance->get(); settings.odds = odds->get(); settings.together = who->getIndex() == 0;
    settings.bars = bars->get(); settings.barsOn = barsOn(); settings.vary = vary->get();
    settings.chord = chord->get(); settings.inScale = chordSteps->getIndex() == 0; settings.invert = invert->get(); settings.added = added->get();
    for (size_t i = 0; i < voices.size(); ++i) settings.voices[i] = voices[i]->get();
    settings.strum = strum->get(); settings.way = notes::ChainSettings::Way(way->getIndex()); settings.gap = gap->get() * .001; settings.fade = fade->get();
    settings.echo = echo->get(); settings.echoBeats = rates[echoTime->getIndex()]; settings.echoes = echoes->get(); settings.keep = keep->get(); settings.echoShift = echoShift->get();

    notes::Transport transport;
    double barStart = 0, barLength = 4;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition()) {
            transport.tempo = position->getBpm().orFallback(120.0);
            if (const auto beat = position->getPpqPosition()) { transport.beat = *beat; transport.playing = position->getIsPlaying(); }
            if (const auto time = position->getTimeSignature(); time && time->numerator > 0 && time->denominator > 0) barLength = 4.0 * time->numerator / time->denominator;
            barStart = position->getPpqPositionOfLastBarStart().orFallback(std::floor(transport.beat / barLength) * barLength);
        }

    incoming.clear(); outgoing.clear();
    for (const auto item : midi) {
        if (item.numBytes > 3) { outgoing.addEvent(item.data, item.numBytes, item.samplePosition); continue; }
        if (incoming.size() < incoming.capacity()) incoming.push_back({ item.samplePosition, item.data[0], item.numBytes > 1 ? item.data[1] : std::uint8_t(0), item.numBytes > 2 ? item.data[2] : std::uint8_t(0) });
    }
    auto bits = std::array { lit[0].load(std::memory_order_relaxed), lit[1].load(std::memory_order_relaxed) };
    const auto& song = project.live();
    const bool own = !usesProjectKey(), toChord = keeps->getIndex() == 1;
    const auto send = [&](int at, int status, int x, int y) {
        const std::uint8_t bytes[] { std::uint8_t(status), std::uint8_t(x), std::uint8_t(y) };
        outgoing.addEvent(bytes, MidiMessage::getMessageLengthFromFirstByte(bytes[0]), at);
        const int kind = status & 0xf0;
        if (kind == 0x90) bits[size_t(x / 64)] |= std::uint64_t(1) << (x % 64); else if (kind == 0x80) bits[size_t(x / 64)] &= ~(std::uint64_t(1) << (x % 64));
    };
    // In parts, so that a new scale or chord starts exactly where the song says
    const double perSample = std::max(1.0, transport.tempo) / 60.0 / perSecond;
    size_t next = 0;
    song::split(song, transport.playing, transport.beat, perSample, buffer.getNumSamples(), [&](int from, int samples, double beat, double place) {
        const auto inUse = own ? std::optional(ownKey()) : project.keyAt(transport.playing, place);
        settings.key = inUse.value_or(notes::Scale { 0, notes::scales[0].mask });
        const auto chordHere = toChord ? project.chordAt(transport.playing, place) : std::nullopt;
        a.snap = snap->get() && (chordHere || inUse);
        if (chordHere) a.scale = { chordHere->root, song::maskOf(*chordHere) }; else if (inUse) a.scale = *inUse;
        const size_t first = next;
        while (next < incoming.size() && (incoming[next].at < from + samples || from + samples == buffer.getNumSamples())) incoming[next++].at -= from;
        auto here = transport; here.beat = beat;
        chain.process(settings, here, barStart, barLength, incoming.data() + first, int(next - first), samples, [&](int at, int status, int x, int y) { send(from + at, status, x, y); });
    });
    for (size_t i = 0; i < 2; ++i) lit[i].store(bits[i], std::memory_order_relaxed);
    shownStep.store(a.arp ? chain.currentStep() : -1, std::memory_order_relaxed);
    shownBar.store(transport.playing ? notes::Chain::barOf(transport.beat, barStart, barLength, settings.bars) : -1, std::memory_order_relaxed);
    midi.swapWith(outgoing);
}

std::optional<notes::Scale> NoteProcessor::key() const {
    return usesProjectKey() ? project.key() : ownKey();
}
void NoteProcessor::setKey(const notes::Scale& k) {
    if (usesProjectKey()) { project.setKey(k); return; }
    const auto set = [](AudioParameterChoice* p, int index) { if (p->getIndex() == index) return; p->beginChangeGesture(); *p = index; p->endChangeGesture(); };
    set(root, k.root);
    if (const int n = notes::scaleNumber(k.mask); n >= 0) set(scale, n);
}
// Another instance, a script or the user may have changed the song.
void NoteProcessor::timerCallback() { project.poll(); }

notes::Pattern NoteProcessor::pattern() const { const SpinLock::ScopedLockType lock(patternLock); auto p = model; p.length = steps->get(); return p; }
void NoteProcessor::setPattern(const notes::Pattern& next) { const SpinLock::ScopedLockType lock(patternLock); model = next; }

void NoteProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement xml("NoteFX");
    xml.setAttribute("version", 2);
    xml.setAttribute("barsOn", int(barsOn())); xml.setAttribute("page", page.load());
    for (auto* p : all()) xml.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    project.save(xml); // so a render that starts before the first look at the project still has the right notes
    const auto p = pattern();
    for (size_t f = 0; f < std::size(fields); ++f) {
        StringArray values;
        for (const auto& s : p.steps) values.add(String(read(s)[f]));
        xml.setAttribute("step_" + String(fields[f]), values.joinIntoString(" "));
    }
    copyXmlToBinary(xml, data);
}
void NoteProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("NoteFX")) return;
    for (auto* p : all()) p->setValueNotifyingHost(xml->hasAttribute(p->paramID) ? p->convertTo0to1(float(xml->getDoubleAttribute(p->paramID))) : p->getDefaultValue()); // 0.1 had fewer
    setBarsOn(unsigned(xml->getIntAttribute("barsOn", 0xff)));
    page = jlimit(0, 4, xml->getIntAttribute("page", 2));
    project.load(*xml);
    std::array<std::array<int, 8>, notes::maxSteps> values;
    values.fill(read(notes::Step()));
    for (size_t f = 0; f < std::size(fields); ++f) {
        const auto words = StringArray::fromTokens(xml->getStringAttribute("step_" + String(fields[f])), " ", "");
        for (int i = 0; i < jmin(words.size(), notes::maxSteps); ++i) values[size_t(i)][f] = words[i].getIntValue();
    }
    notes::Pattern p;
    for (size_t i = 0; i < values.size(); ++i) p.steps[i] = write(values[i]);
    p.tidy();
    setPattern(p);
}

AudioProcessorEditor* NoteProcessor::createEditor() { return new NoteEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NoteProcessor(); }
