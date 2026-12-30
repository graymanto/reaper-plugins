#include "Processor.h"
#include "Editor.h"
using namespace juce;
using chords::Pad;

PadProcessor::PadProcessor() : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo()).withOutput("Output", AudioChannelSet::stereo())) {
    StringArray roots, scaleNames;
    for (auto* n : notes::noteNames) roots.add(n);
    for (auto& s : notes::scales) scaleNames.add(s.name);
    on = add(new AudioParameterBool({ "on", 1 }, "Chords", true));
    setNumber = add(new AudioParameterInt({ "set", 1 }, "Set", 1, chords::setCount, 1));
    transpose = add(new AudioParameterInt({ "transpose", 1 }, "Transpose", -12, 12, 0));
    still = add(new AudioParameterBool({ "still", 1 }, "Keep hands still", true));
    centre = add(new AudioParameterInt({ "centre", 1 }, "Around", 40, 84, 62, AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return MidiMessage::getMidiNoteName(v, true, true, 4); })));
    lasts = add(new AudioParameterChoice({ "lasts", 1 }, "Chords last", { "While held", "Until the next chord" }, 0));
    others = add(new AudioParameterChoice({ "others", 1 }, "Other keys", { "Play as they are", "Stay silent" }, 0));
    source = add(new AudioParameterChoice({ "source", 1 }, "Key", { "Project", "Own" }, 0));
    root = add(new AudioParameterChoice({ "root", 1 }, "Own root", roots, 0));
    scale = add(new AudioParameterChoice({ "scale", 1 }, "Own scale", scaleNames, 0));
    chords::fillFromKey(sets[0], 36, { 0, notes::scales[0].mask }, false);
    publish();
    incoming.reserve(4096);
    outgoing.ensureSize(65536);
    startTimerHz(15);
}
bool PadProcessor::isBusesLayoutSupported(const BusesLayout& layout) const { return layout.getMainInputChannelSet() == layout.getMainOutputChannelSet(); }
void PadProcessor::prepareToPlay(double, int) { engine.reset(); fingers = 0; for (auto& word : lit) word = 0; }

chords::Settings PadProcessor::settings() const {
    chords::Settings s;
    s.on = on->get(); s.holds = lasts->getIndex() == 1; s.silent = others->getIndex() == 1;
    s.hands = { still->get(), centre->get(), transpose->get() };
    return s;
}

// Audio passes through untouched.
void PadProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    if (const int v = version.load(); v != liveVersion) if (const SpinLock::ScopedTryLockType l(lock); l.isLocked()) { live = shared; liveVersion = v; }
    auto s = settings();
    const auto& pads = live[size_t(setNumber->get() - 1)];
    bool running = false;
    if (auto* head = getPlayHead()) if (const auto position = head->getPosition()) running = position->getIsPlaying();

    incoming.clear(); outgoing.clear();
    for (const auto item : midi) {
        if (item.numBytes > 3) { outgoing.addEvent(item.data, item.numBytes, item.samplePosition); continue; }
        if (incoming.size() < incoming.capacity()) incoming.push_back({ item.samplePosition, item.data[0], item.numBytes > 1 ? item.data[1] : uint8(0), item.numBytes > 2 ? item.data[2] : uint8(0) });
    }
    auto bits = std::array { lit[0].load(std::memory_order_relaxed), lit[1].load(std::memory_order_relaxed) };
    const auto out = [&](int at, int status, int a, int b) {
        const uint8 bytes[] { uint8(status), uint8(a), uint8(b) };
        outgoing.addEvent(bytes, MidiMessage::getMessageLengthFromFirstByte(bytes[0]), at);
        const int kind = status & 0xf0;
        if (kind == 0x90) bits[size_t(a / 64)] |= uint64(1) << (a % 64); else if (kind == 0x80) bits[size_t(a / 64)] &= ~(uint64(1) << (a % 64));
    };
    // A click in the window
    if (const int w = wanted.load(); w != doneWanted) {
        if (!hearing.load()) { engine.hush(0, out); doneWanted = w; }
        else if (const SpinLock::ScopedTryLockType l(lock); l.isLocked()) { engine.hear(0, audition, auditionKey, out); doneWanted = w; }
    }
    // While a chord is being learned, keys are just keys. It's done when the last one is let go.
    const bool learnNow = learningKey.load() >= 0;
    if (learnNow != wasLearning) { wasLearning = learnNow; gathering = {}; fingers = 0; }
    if (learnNow) {
        s.on = false; s.silent = false;
        for (const auto& e : incoming) {
            const int kind = e.status & 0xf0;
            if (kind == 0x90 && e.b > 0) { gathering.add(e.a); ++fingers; }
            else if ((kind == 0x80 || kind == 0x90) && fingers > 0 && --fingers == 0 && gathering.count > 0) {
                if (const SpinLock::ScopedTryLockType l(lock); l.isLocked()) { learned = gathering; heardChord = true; }
                gathering = {};
            }
        }
    }
    engine.process(s, pads, running, incoming.data(), int(incoming.size()), out);
    for (size_t i = 0; i < 2; ++i) lit[i].store(bits[i], std::memory_order_relaxed);
    shownKey.store(engine.key() < 128 ? engine.key() : -1, std::memory_order_relaxed);
    ignoreUnused(buffer);
    midi.swapWith(outgoing);
}

void PadProcessor::publish() { { const SpinLock::ScopedLockType l(lock); shared = sets; } ++version; ++changed; }
void PadProcessor::change(int key, const Pad& pad, const char* what) {
    auto& now = sets[size_t(set())][size_t(key)];
    auto next = pad; next.tidy();
    if (now == next) return;
    now = next; untouched = false; publish(); finishEdit(what);
}
void PadProcessor::change(const chords::Set& next, const char* what) { sets[size_t(set())] = next; for (auto& p : sets[size_t(set())]) p.tidy(); untouched = false; publish(); finishEdit(what); }
void PadProcessor::rename(int n, const String& name) { if (names[size_t(n)] == name) return; names[size_t(n)] = name; ++changed; finishEdit("Chord Pads: Name set"); }
void PadProcessor::chooseSet(int n) { if (n == set()) return; setNumber->beginChangeGesture(); *setNumber = n + 1; setNumber->endChangeGesture(); }

void PadProcessor::hear(const Pad& pad, int key) {
    { const SpinLock::ScopedLockType l(lock); audition = chords::play(pad, settings().hands); auditionKey = key; }
    hearing = true; ++wanted;
}
void PadProcessor::learn(int key) { heardChord = false; learningKey = key; }

std::optional<notes::Scale> PadProcessor::key() const {
    if (usesProjectKey()) return projectKey();
    return notes::Scale { root->getIndex(), notes::scales[scale->getIndex()].mask };
}
notes::Scale PadProcessor::workingKey() const {
    if (const auto k = key()) return *k;
    return chords::guessKey(pads()).value_or(notes::Scale { 0, notes::scales[0].mask });
}
void PadProcessor::setKey(const notes::Scale& k) {
    if (usesProjectKey()) { host.key.write(k); sharedKey = pack(k); useProjectKey(); return; }
    const auto put = [](AudioParameterChoice* p, int index) { if (p->getIndex() == index) return; p->beginChangeGesture(); *p = index; p->endChangeGesture(); };
    put(root, k.root);
    if (const int n = notes::scaleNumber(k.mask); n >= 0) put(scale, n);
}
// A new one starts with the chords of the project's key.
void PadProcessor::useProjectKey() {
    const auto k = projectKey();
    if (!untouched || !k) return;
    chords::Set fresh {}; chords::fillFromKey(fresh, 36, *k, false);
    if (fresh != sets[0]) { sets[0] = fresh; publish(); }
}
void PadProcessor::update() {
    if (host.key.connected()) { sharedKey = pack(host.key.read()); useProjectKey(); }
    if (heardChord.exchange(false)) {
        chords::Notes n; { const SpinLock::ScopedLockType l(lock); n = learned; }
        const int k = learningKey.exchange(-1);
        if (k < 0) return;
        // It is saved without the transpose, so that it comes back as it was played
        for (int i = 0; i < n.count; ++i) n.pitch[size_t(i)] = jlimit(0, 127, n.pitch[size_t(i)] - transpose->get());
        change(k, chords::learn(n), "Chord Pads: Learn chord");
    }
}
std::pair<bool, String> PadProcessor::write() {
    return host.write(pads(), settings(), [this] { on->beginChangeGesture(); *on = false; on->endChangeGesture(); });
}

// A chord to a line: key, root, type, inversion, voicing, octave, bass, then any notes it was learned from.
String PadProcessor::toText(const chords::Set& set) {
    StringArray lines;
    for (size_t k = 0; k < set.size(); ++k) if (const auto& p = set[k]; p.on()) {
        StringArray words; for (int v : { int(k), p.root, p.type, p.inversion, p.voicing, p.octave, p.bass }) words.add(String(v));
        for (int i = 0; i < p.count; ++i) words.add(String(p.played[size_t(i)]));
        lines.add(words.joinIntoString(" "));
    }
    return lines.joinIntoString("\n");
}
chords::Set PadProcessor::fromText(const String& text) {
    chords::Set set {};
    for (const auto& line : StringArray::fromTokens(text, "\n;", "")) {
        auto words = StringArray::fromTokens(line, " \r", ""); words.removeEmptyStrings();
        if (words.size() < 7 || !line.containsOnly("-0123456789 \r")) continue;
        const int k = words[0].getIntValue();
        if (k < 0 || k > 127) continue;
        Pad p; p.root = words[1].getIntValue(); p.type = words[2].getIntValue(); p.inversion = words[3].getIntValue(); p.voicing = words[4].getIntValue(); p.octave = words[5].getIntValue(); p.bass = words[6].getIntValue();
        for (int i = 7; i < words.size() && p.count < chords::maxNotes; ++i) p.played[size_t(p.count++)] = words[i].getIntValue();
        p.tidy(); set[size_t(k)] = p;
    }
    return set;
}

void PadProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement xml("ChordPads");
    xml.setAttribute("version", 1); xml.setAttribute("first", first); xml.setAttribute("selected", selected);
    for (auto* p : parameters) xml.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    if (const auto k = projectKey()) xml.setAttribute("projectKey", String(notes::keyText(*k)));
    for (int i = 0; i < chords::setCount; ++i) {
        const auto text = toText(sets[size_t(i)]);
        if (text.isEmpty() && names[size_t(i)].isEmpty()) continue;
        auto* e = xml.createNewChildElement("Set"); e->setAttribute("number", i + 1); e->setAttribute("name", names[size_t(i)]); e->setAttribute("chords", text.replaceCharacter('\n', ';'));
    }
    copyXmlToBinary(xml, data);
}
void PadProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("ChordPads")) return;
    for (auto* p : parameters) p->setValueNotifyingHost(xml->hasAttribute(p->paramID) ? p->convertTo0to1(float(xml->getDoubleAttribute(p->paramID))) : p->getDefaultValue());
    first = jlimit(0, 96, xml->getIntAttribute("first", 36) / 12 * 12); selected = jlimit(0, 127, xml->getIntAttribute("selected", 36));
    if (notes::Scale k; notes::readKey(xml->getStringAttribute("projectKey").toRawUTF8(), k)) sharedKey = pack(k);
    sets = {}; for (auto& n : names) n = {};
    for (auto* e : xml->getChildWithTagNameIterator("Set")) if (const int n = e->getIntAttribute("number") - 1; n >= 0 && n < chords::setCount) { names[size_t(n)] = e->getStringAttribute("name"); sets[size_t(n)] = fromText(e->getStringAttribute("chords")); }
    untouched = false;
    publish();
}
AudioProcessorEditor* PadProcessor::createEditor() { return new PadEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PadProcessor(); }
