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
    addParameter(arp = new AudioParameterBool({ "arp", 1 }, "Arpeggio", true));
    addParameter(order = new AudioParameterChoice({ "order", 1 }, "Order", { "Up", "Down", "Up and down", "Down and up", "As played", "Random", "Chord" }, 0));
    addParameter(rate = new AudioParameterChoice({ "rate", 1 }, "Rate", rateNames(), 4));
    addParameter(steps = new AudioParameterInt({ "steps", 1 }, "Steps", 1, notes::maxSteps, 8));
    addParameter(octaves = new AudioParameterInt({ "octaves", 1 }, "Octaves", 1, 4, 1));
    addParameter(swing = new AudioParameterInt({ "swing", 1 }, "Swing", 0, 100, 0, percent));
    addParameter(gate = new AudioParameterInt({ "gate", 1 }, "Length", 10, 200, 100, percent));
    addParameter(start = new AudioParameterChoice({ "start", 1 }, "Start", { "With the song", "With the first note" }, 0));
    addParameter(latch = new AudioParameterBool({ "latch", 1 }, "Latch", false));
    addParameter(snap = new AudioParameterBool({ "snap", 1 }, "Scale", false));
    addParameter(source = new AudioParameterChoice({ "source", 1 }, "Key", { "Project", "Own" }, 0));
    addParameter(root = new AudioParameterChoice({ "root", 1 }, "Own root", roots, 0));
    addParameter(scale = new AudioParameterChoice({ "scale", 1 }, "Own scale", scaleNames, 0));
    addParameter(how = new AudioParameterChoice({ "how", 1 }, "Other notes", { "Nearest", "Down", "Up", "Leave out" }, 0));
    incoming.reserve(4096);
    outgoing.ensureSize(65536);
    startTimerHz(5);
}

bool NoteProcessor::isBusesLayoutSupported(const BusesLayout& layout) const { return layout.getMainInputChannelSet() == layout.getMainOutputChannelSet(); }

void NoteProcessor::prepareToPlay(double sampleRate, int) {
    engine.prepare(sampleRate);
    for (auto& word : lit) word = 0;
    if (const auto key = project.read()) sharedKey = pack(key);
}

// Audio passes through untouched.
void NoteProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) {
    settings.arp = arp->get(); settings.latch = latch->get(); settings.followSong = start->getIndex() == 0;
    settings.order = notes::Order(order->getIndex()); settings.octaves = octaves->get();
    settings.rate = rates[rate->getIndex()]; settings.swing = swing->get() * .005; settings.gate = gate->get() * .01;
    if (const SpinLock::ScopedTryLockType lock(patternLock); lock.isLocked()) settings.pattern = model;
    settings.pattern.length = steps->get();
    const auto inUse = key(); // reads only atomics
    settings.snap = snap->get() && inUse.has_value();
    if (inUse) settings.scale = *inUse;
    settings.how = notes::Snap(how->getIndex());

    notes::Transport transport;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition()) {
            transport.tempo = position->getBpm().orFallback(120.0);
            if (const auto beat = position->getPpqPosition()) { transport.beat = *beat; transport.playing = position->getIsPlaying(); }
        }

    incoming.clear(); outgoing.clear();
    for (const auto item : midi) {
        if (item.numBytes > 3) { outgoing.addEvent(item.data, item.numBytes, item.samplePosition); continue; }
        if (incoming.size() < incoming.capacity()) incoming.push_back({ item.samplePosition, item.data[0], item.numBytes > 1 ? item.data[1] : std::uint8_t(0), item.numBytes > 2 ? item.data[2] : std::uint8_t(0) });
    }
    auto bits = std::array { lit[0].load(std::memory_order_relaxed), lit[1].load(std::memory_order_relaxed) };
    engine.process(settings, transport, incoming.data(), int(incoming.size()), buffer.getNumSamples(), [&](int at, int status, int a, int b) {
        const std::uint8_t bytes[] { std::uint8_t(status), std::uint8_t(a), std::uint8_t(b) };
        outgoing.addEvent(bytes, MidiMessage::getMessageLengthFromFirstByte(bytes[0]), at);
        const int kind = status & 0xf0;
        if (kind == 0x90) bits[size_t(a / 64)] |= std::uint64_t(1) << (a % 64); else if (kind == 0x80) bits[size_t(a / 64)] &= ~(std::uint64_t(1) << (a % 64));
    });
    for (size_t i = 0; i < 2; ++i) lit[i].store(bits[i], std::memory_order_relaxed);
    shownStep.store(settings.arp ? engine.currentStep() : -1, std::memory_order_relaxed);
    midi.swapWith(outgoing);
}

std::optional<notes::Scale> NoteProcessor::key() const {
    if (usesProjectKey()) return projectKey();
    return notes::Scale { root->getIndex(), notes::scales[scale->getIndex()].mask };
}
void NoteProcessor::setKey(const notes::Scale& k) {
    if (usesProjectKey()) { project.write(k); sharedKey = pack(k); return; }
    const auto set = [](AudioParameterChoice* p, int index) { if (p->getIndex() == index) return; p->beginChangeGesture(); *p = index; p->endChangeGesture(); };
    set(root, k.root);
    if (const int n = notes::scaleNumber(k.mask); n >= 0) set(scale, n);
}
// Another instance, or a script, may have changed the project's key.
void NoteProcessor::timerCallback() { if (project.connected()) sharedKey = pack(project.read()); }

notes::Pattern NoteProcessor::pattern() const { const SpinLock::ScopedLockType lock(patternLock); auto p = model; p.length = steps->get(); return p; }
void NoteProcessor::setPattern(const notes::Pattern& next) { const SpinLock::ScopedLockType lock(patternLock); model = next; }

void NoteProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement xml("NoteFX");
    xml.setAttribute("version", 1);
    for (auto* p : all()) xml.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    // So a render that starts before the first look at the project still has the right key.
    if (const auto key = projectKey()) xml.setAttribute("projectKey", String(notes::keyText(*key)));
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
    for (auto* p : all()) if (xml->hasAttribute(p->paramID)) p->setValueNotifyingHost(p->convertTo0to1(float(xml->getDoubleAttribute(p->paramID))));
    if (notes::Scale key; notes::readKey(xml->getStringAttribute("projectKey").toRawUTF8(), key)) sharedKey = pack(key);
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
