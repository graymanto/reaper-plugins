// Runs the plugin outside REAPER: what passes through, what it remembers, saved state, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static void picture(Component& c, const File& file) { const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2); file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture"); }
struct Head final : AudioPlayHead {
    double beat = 0; bool playing = true;
    Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm(120.0); p.setPpqPosition(beat); p.setIsPlaying(playing); return p; }
};
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    WriterProcessor p; Head head; p.setPlayHead(&head); p.prepareToPlay(48000, 480);
    AudioBuffer<float> audio(2, 480); audio.clear(); audio.setSample(1, 7, .5f);
    const auto run = [&](double from, int blocks, bool offline) { // a note on each beat
        p.setNonRealtime(offline); bool same = true;
        for (int i = 0; i < blocks; ++i) {
            head.beat = from + i * .02; MidiBuffer m; if (i % 50 == 0) { m.addEvent(MidiMessage::noteOn(1, 60 + i / 50, uint8(90)), 240); const uint8 sysex[] { 0xf0, 1, 2, 0xf7 }; m.addEvent(sysex, 4, 250); } if (i % 50 == 25) m.addEvent(MidiMessage::noteOff(1, 60 + i / 50), 0);
            const int before = m.getNumEvents(); p.processBlock(audio, m); same = same && m.getNumEvents() == before;
        }
        check(same && audio.getSample(1, 7) == .5f, "everything passes through");
    };
    const auto passes = p.listen([&] { run(8, 200, true); });
    check(passes.size() == 1 && passes[0].part.notes.size() == 4 && std::abs(passes[0].part.notes[1].start - 9.01) < 1e-6 && std::abs(passes[0].part.notes[1].end - 9.5) < 1e-6, "the notes, where they belong");
    check(p.listen([&] { run(8, 50, false); }).empty(), "playing live doesn't count as running offline");
    *p.place = 1; *p.ring = true; MemoryBlock state; p.getStateInformation(state);
    WriterProcessor q; q.setStateInformation(state.getData(), int(state.getSize())); check(q.place->getIndex() == 1 && q.ring->get() && !q.asPlayed(), "saved and loaded"); q.setStateInformation("rubbish", 7); check(q.ring->get(), "bad state is ignored");
    *p.place = 0; *p.ring = false;
    check(!p.write().good && !p.preview().good && !p.clear().good, "outside REAPER it says so");
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        const auto take = [&](const char* name, WriterProcessor::View v, int w = 880, int h = 480, const WriterLink::Outcome& says = {}) { p.showForTest(std::move(v)); WriterEditor e(p); e.setSize(w, h); if (says.words.isNotEmpty()) e.say(says); e.refresh(); picture(e, folder.getChildFile(String(name) + ".png")); };
        take("outside", {});
        WriterProcessor::View v; v.inReaper = true; take("nothing", v);
        *p.source = 1; take("nothing-played", v); *p.source = 0;
        v.effects = { { 0, "a", "Rhythm Patterns" }, { 1, "b", "Note FX" } };
        v.target.items.resize(1); v.target.span = { 16, 32 }; v.target.what = "Left hand"; v.target.where = "Bars 5 to 8"; v.bars = { 16, 20, 24, 28 }; v.firstBar = 5;
        for (int i = 0; i < 4; ++i) for (int n : { 48, 55, 64 }) v.original.notes.push_back({ 16. + i * 4, 20. + i * 4, 0, n + i, 90 });
        v.shows = WriterProcessor::Shows::original; take("original", v, 800, 400);
        for (int i = 0; i < 32; ++i) for (int n : { 48, 55, 64 }) if ((i * 7 + n) % 3) v.notes.notes.push_back({ 16 + i * .5, 16.35 + i * .5, 0, n + i / 8, 50 + (i * 37) % 70 });
        v.shows = WriterProcessor::Shows::preview; take("preview", v, 880, 480, { true, "64 notes. Write puts them in." });
        v.shows = WriterProcessor::Shows::old; take("old", v);
        v.effects = { { 0, "a", "Rhythm Patterns", false, false, true }, { 1, "b", "Note FX", false, false, true }, { 2, "c", "Midi transpose", false } }; v.target.items[0].written = v.target.anyWritten = v.target.allWritten = true; v.target.others = 3;
        v.shows = WriterProcessor::Shows::written; take("written", v);
        take("written-said", v, 800, 400, { true, "64 notes written. The notes you had changed are still there, as a take." });
        v.target = {}; v.target.items.resize(9); v.target.span = { 0, 512 }; v.target.what = "All 9 MIDI items on this track"; v.target.where = "Bars 1 to 128"; v.bars.clear(); for (int i = 0; i < 128; ++i) v.bars.push_back(i * 4); v.firstBar = 1;
        v.original = v.notes = {}; for (int i = 0; i < 2000; ++i) { (i % 3 ? v.notes : v.original).notes.push_back({ i * .25, i * .25 + .4, i % 3, 24 + (i * 31) % 80, 30 + i % 90 }); } v.missing = { { 200, 280 }, { 500, 512 } };
        v.effects.clear(); for (const char* n : { "Chord Pads", "Rhythm Patterns", "Note FX", "Groove Pool", "A very long name for a small effect that goes on", "Scaler", "Velocity", "Humanizer", "Transpose", "ReaSynth" }) v.effects.push_back({ 0, n, n, true, String(n) == "ReaSynth" });
        *p.source = 1; v.shows = WriterProcessor::Shows::played; take("full", v, 1300, 700); take("full-small", v, 800, 400); *p.source = 0;
        v.effects = { { 0, "s", "ReaSynth", true, true } }; v.original = v.notes = {}; v.missing.clear(); v.shows = WriterProcessor::Shows::original; take("empty-item", v);
    }
    std::cout << "Plugin smoke test passed\n";
}
