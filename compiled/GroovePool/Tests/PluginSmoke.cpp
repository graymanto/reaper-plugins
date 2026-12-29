// Runs the plugin outside REAPER: notes, audio, saved state, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
struct Head final : AudioPlayHead {
    double beat = 0;
    Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setPpqPosition(beat); p.setIsPlaying(true); p.setBpm(120.0); return p; }
};
static void picture(Component& c, const File& file) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2);
    file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture");
}
// Plays sixteenths and a click on each, and returns where the notes and clicks come out.
static std::pair<std::vector<int>, std::vector<int>> play(GrooveProcessor& p, Head& head) {
    std::vector<int> notes, clicks; head.beat = 0;
    for (int b = 0; b < 60; ++b) {
        AudioBuffer<float> audio(2, 512); audio.clear(); MidiBuffer midi;
        for (int i = 0; i < 4; ++i) if (const int at = i * 6000 - b * 512; at >= 0 && at < 512) { midi.addEvent(MidiMessage::noteOn(1, 60 + i, uint8(100)), at); audio.setSample(1, at, 1); }
        if (b == 0) { const uint8 sysex[] { 1, 2, 3 }; midi.addEvent(MidiMessage::createSysExMessage(sysex, 3), 4); }
        p.processBlock(audio, midi); head.beat += 512 / 24000.0;
        for (const auto m : midi) { if (m.getMessage().isNoteOn()) notes.push_back(b * 512 + m.samplePosition); if (m.getMessage().isSysEx()) check(b * 512 + m.samplePosition == 4 + p.getLatencySamples(), "sysex waits too"); }
        for (int i = 0; i < 512; ++i) if (audio.getSample(1, i) > .5f) clicks.push_back(b * 512 + i);
    }
    return { notes, clicks };
}
using V = std::vector<int>;
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    Head head; GrooveProcessor p; p.setPlayHead(&head); p.setRateAndBufferSizeDetails(48000, 512);
    const auto built = groove::builtIn();
    p.choose(built[3]); p.prepareToPlay(48000, 512);
    check(p.getLatencySamples() == 0 && play(p, head) == std::pair(V { 0, 7920, 12000, 19920 }, V { 0, 6000, 12000, 18000 }), "swing needs no look-ahead");
    p.choose(built[7]); check(built[7].name == "Pushed", "name"); p.prepareToPlay(48000, 512); // 9% of a step early at most: 11.25 ms
    check(p.getLatencySamples() == 720, "look-ahead");
    check(play(p, head) == std::pair(V { 720, 6480, 12360, 18420 }, V { 720, 6720, 12720, 18720 }), "early notes, and audio in step");
    *p.on = false; p.prepareToPlay(48000, 512); check(p.getLatencySamples() == 0 && play(p, head).first == V({ 0, 6000, 12000, 18000 }), "off"); *p.on = true;
    auto g = p.groove(); g.name = "Caf\xc3\xa9 & \"friends\""; g.steps[3].timing = 210; g.steps[5].set = false; p.setGroove(g); g = p.groove(); check(g.steps[5].timing == 0, "tidied"); *p.timing = 60; *p.random = 5;
    MemoryBlock state; p.getStateInformation(state); GrooveProcessor q; q.setStateInformation(state.getData(), int(state.getSize()));
    check(q.groove() == g && q.timing->get() == 60 && q.random->get() == 5 && !q.shared(), "saved and loaded"); q.setStateInformation("rubbish", 7); check(q.groove() == g, "bad state is ignored");
    q.setLength(32); check(q.groove().length == 32 && q.groove().steps[19].timing == 210, "longer repeats"); q.setGrid(0); check(q.groove().length == 16, "grid"); check(q.take().isNotEmpty(), "nothing to take from"); q.share(true); check(!q.shared(), "nowhere to share");
    check(!q.filter().any(), "every note at first"); groove::Filter hats; hats.notes.set(42); hats.notes.set(46); hats.notes.set(100); hats.channel = 10; q.setFilter(hats); check(q.filter() == hats, "chosen notes");
    MemoryBlock two; q.getStateInformation(two); GrooveProcessor r; r.setStateInformation(two.getData(), int(two.getSize())); check(r.filter() == hats, "chosen notes are saved"); check(NotePicker::describe(hats) == "F#2, A#2, E7, ch 10", "described");
    { auto old = AudioProcessor::getXmlFromBinary(two.getData(), int(two.getSize())); old->removeAttribute("notes"); MemoryBlock data; AudioProcessor::copyXmlToBinary(*old, data); r.setStateInformation(data.getData(), int(data.getSize())); check(!r.filter().any() && r.groove() == q.groove(), "0.1 state"); }
    { GrooveProcessor s; s.setPlayHead(&head); s.setRateAndBufferSizeDetails(48000, 512); s.choose(built[3]); groove::Filter f; f.notes.set(61); s.setFilter(f); s.prepareToPlay(48000, 512); check(play(s, head).first == V({ 0, 7920, 12000, 18000 }), "only the chosen note swings"); check(s.heard().count() == 4 && s.heard().none(), "notes heard"); }
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        const auto shot = [&](const char* file, int w = 860, int h = 420) { std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); e->setSize(w, h); picture(*e, folder.getChildFile(file)); };
        p.setPlayHead(nullptr); *p.random = 0; shot("edited.png"); *p.timing = 100; p.choose(built[3]); shot("swing.png"); p.choose(built[8]); shot("shaker.png"); p.setLength(64); shot("small.png", 700, 380); *p.on = false; shot("off.png"); *p.on = true; p.choose(built[8]); groove::Filter f; f.notes.set(42); p.setFilter(f);
        for (int small = 0; small < 2; ++small) { std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); for (auto* c : e->getChildren()) if (auto* b = dynamic_cast<TextButton*>(c)) if (b->getButtonText() == "F#2") b->onClick(); if (small) e->setSize(700, 380); picture(*e, folder.getChildFile(small ? "notes-small.png" : "notes.png")); }
    }
    std::cout << "Plugin smoke test passed\n";
}
