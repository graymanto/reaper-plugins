#include "Processor.h"
#include "Editor.h"
#include "../../Shared/Beat.h"
using namespace juce;

WriterProcessor::WriterProcessor() : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo()).withOutput("Output", AudioChannelSet::stereo())), link("MIDI Writer", Uuid().toDashedString(), 0) {
    // Its text is how this instance recognises itself in REAPER's list of effects. REAPER saves automation by order, so only ever add at the end.
    addParameter(new AudioParameterFloat(ParameterID { "instance", 1 }, "Instance", NormalisableRange<float> { 0, 1 }, 0,
        AudioParameterFloatAttributes().withStringFromValueFunction([tag = link.ownTag()](float, int) { return tag; }).withAutomatable(false)));
    source = add(new AudioParameterChoice({ "source", 1 }, "Write", { "From the items", "As it was played" }, 0, AudioParameterChoiceAttributes().withAutomatable(false)));
    place = add(new AudioParameterChoice({ "place", 1 }, "Write to", { "The item", "Another track" }, 0, AudioParameterChoiceAttributes().withAutomatable(false)));
    ring = add(new AudioParameterBool({ "ring", 1 }, "Let it ring", false, AudioParameterBoolAttributes().withAutomatable(false)));
    startTimerHz(20);
}

// Everything passes through untouched.
void WriterProcessor::processBlock(AudioBuffer<float>& audio, MidiBuffer& midi) {
    const bool offlineNow = listening.load(std::memory_order_acquire) && isNonRealtime();
    bool playing = false; double beat = 0, tempo = 120;
    if (auto* head = getPlayHead()) if (const auto p = head->getPosition()) {
        tempo = song::saneTempo(p->getBpm().orFallback(120.0));
        if (const auto q = p->getPpqPosition(); q && std::isfinite(*q)) { beat = song::sane(*q, -song::farthest, song::farthest, 0); playing = p->getIsPlaying(); }
    }
    const double perSample = tempo / 60 / perSecond;
    const auto pass = [&](auto&& put) {
        if (!playing) { if (wasPlaying) put(writer::Message { 0, 0, writer::Message::stop }); wasPlaying = false; return; }
        wasPlaying = true;
        put(writer::Message { beat, beat + audio.getNumSamples() * perSample });
        for (const auto e : midi) if (e.numBytes >= 1 && e.numBytes <= 3 && e.data[0] < 0xf0) put(writer::Message { beat + e.samplePosition * perSample, 0, writer::Message::event, e.data[0], e.numBytes > 1 ? e.data[1] : uint8(0), e.numBytes > 2 ? e.data[2] : uint8(0) });
    };
    if (offlineNow) { const SpinLock::ScopedLockType l(offlineLock); pass([this](const writer::Message& m) { offline.push_back(m); }); }
    else if (!isNonRealtime()) { pass([this](const writer::Message& m) { send(m); }); shownBeat.store(playing ? beat : -1, std::memory_order_relaxed); }
}
void WriterProcessor::send(const writer::Message& m) {
    if (lost) { if (m.kind != writer::Message::stretch || queue.getFreeSpace() < room / 4) return; lost = false; }
    const auto at = queue.write(1);
    if (at.blockSize1 > 0) messages[size_t(at.startIndex1)] = m; else if (at.blockSize2 > 0) messages[size_t(at.startIndex2)] = m; else lost = true;
}
std::vector<writer::Pass> WriterProcessor::listen(const std::function<void()>& task) {
    { const SpinLock::ScopedLockType l(offlineLock); offline.clear(); }
    listening.store(true, std::memory_order_release); task(); listening.store(false, std::memory_order_release);
    writer::Heard all(true);
    const SpinLock::ScopedLockType l(offlineLock);
    for (const auto& m : offline) all.add(m);
    all.finish(); offline.clear(); offline.shrink_to_fit();
    return all.passes();
}
void WriterProcessor::timerCallback() { gatherHeard(); if (--untilAsked <= 0) { untilAsked = 3; answer(); } }
void WriterProcessor::answer() {
    const auto what = link.asked();
    if (what.isEmpty()) return;
    const auto done = what == "write" ? write() : what == "clear" ? clear() : what == "preview" ? preview() : WriterLink::Outcome { false, "MIDI Writer doesn't know this request" };
    link.answer(done); askedFor = done;
}
void WriterProcessor::gatherHeard() {
    const auto ready = queue.read(queue.getNumReady());
    if (ready.blockSize1 + ready.blockSize2 == 0) return;
    for (int i = 0; i < ready.blockSize1; ++i) heard.add(messages[size_t(ready.startIndex1 + i)]);
    for (int i = 0; i < ready.blockSize2; ++i) heard.add(messages[size_t(ready.startIndex2 + i)]);
    ++heardNumber;
}

std::optional<writer::Span> WriterProcessor::lastPlayed() const { const auto all = heard.passes(); return all.empty() ? std::nullopt : std::optional(all.back().span); }
void WriterProcessor::look() {
    if (testing) return;
    link.scan();
    const uint64 glance = link.glance() * 31 + uint64(source->getIndex() + place->getIndex() * 2 + int(ring->get()) * 4) + uint64(isFresh()) * 8 + (last ? 16 : 0);
    if (glance == seen && (!asPlayed() || seenHeard == heardNumber) && now.inReaper == link.connected()) return;
    seen = glance; seenHeard = heardNumber; ++views;
    View v; v.inReaper = link.connected();
    if (v.inReaper) {
        v.effects = link.before(); v.target = link.target(where(), asPlayed() ? lastPlayed() : std::nullopt);
        const auto& t = v.target;
        if (t) {
            v.bars = link.bars(t.span, v.firstBar); v.original = link.original(t);
            const bool previewed = last && !asPlayed() && last->place == where() && last->target.same(t);
            if (previewed && isFresh()) { v.shows = Shows::preview; for (const auto& p : last->parts) { v.notes.notes.insert(v.notes.notes.end(), p.notes.begin(), p.notes.end()); v.notes.controls.insert(v.notes.controls.end(), p.controls.begin(), p.controls.end()); } }
            else if (t.anyWritten) { v.shows = Shows::written; v.notes = link.written(t, where()); }
            else if (asPlayed()) { auto g = writer::gather(heard.passes(), t.span); v.notes = std::move(g.part); v.missing = std::move(g.missing); v.shows = Shows::played; }
            else if (previewed) { v.shows = Shows::old; for (const auto& p : last->parts) v.notes.notes.insert(v.notes.notes.end(), p.notes.begin(), p.notes.end()); }
            else v.shows = Shows::original;
        }
    }
    now = std::move(v);
}
WriterLink::Outcome WriterProcessor::preview() {
    link.scan();
    Preview p; p.place = where(); p.ring = ring->get(); p.target = link.target(p.place, {});
    auto done = link.work(p.target, p.ring, [this](const auto& task) { return listen(task); }, p.parts);
    seen = 0;
    if (!done.good) return done;
    size_t n = 0; for (const auto& x : p.parts) n += x.notes.size();
    p.changes = link.changes(); last = std::move(p);
    return { n > 0, n == 0 ? "No notes came out of the effects" : String(int(n)) + (n == 1 ? " note. Write puts it in." : " notes. Write puts them in.") };
}
WriterLink::Outcome WriterProcessor::write() {
    gatherHeard(); link.scan(); seen = 0;
    const auto hear = [this](const auto& task) { return listen(task); };
    if (asPlayed()) {
        const auto t = link.target(where(), lastPlayed()); std::vector<writer::Part> parts; double missing = 0, whole = 0;
        for (const auto& i : t.items) { auto g = writer::gather(heard.passes(), i.span); for (const auto& m : g.missing) missing += m.length(); whole += i.span.length(); parts.push_back(std::move(g.part)); }
        if (t && missing > whole - writer::touching) return { false, "Play this part of the song first. MIDI Writer remembers what it hears." };
        auto done = link.write(t, where(), false, hear, &parts);
        if (done.good && missing > .05) done.words << " Only part of it had been played.";
        last.reset(); return done;
    }
    const auto t = link.target(where(), {});
    const bool use = isFresh() && last->place == where() && last->target.same(t);
    const auto done = link.write(t, where(), ring->get(), hear, use ? &last->parts : nullptr);
    if (done.good) last.reset();
    return done;
}
WriterLink::Outcome WriterProcessor::clear() { link.scan(); seen = 0; last.reset(); return link.clear(link.target(where(), asPlayed() ? lastPlayed() : std::nullopt), where()); }

void WriterProcessor::getStateInformation(MemoryBlock& data) {
    XmlElement xml("MidiWriter"); xml.setAttribute("version", 1);
    for (auto* p : parameters) xml.setAttribute(p->paramID, double(p->convertFrom0to1(p->getValue())));
    copyXmlToBinary(xml, data);
}
void WriterProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("MidiWriter")) return;
    for (auto* p : parameters) p->setValueNotifyingHost(xml->hasAttribute(p->paramID) ? p->convertTo0to1(float(xml->getDoubleAttribute(p->paramID))) : p->getDefaultValue());
}
AudioProcessorEditor* WriterProcessor::createEditor() { return new WriterEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WriterProcessor(); }
