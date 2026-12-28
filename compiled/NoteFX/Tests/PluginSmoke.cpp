// Runs the plugin outside REAPER: notes, saved state, and pictures of the editor.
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
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    NoteProcessor p; Head head; p.setPlayHead(&head); p.prepareToPlay(48000, 512);
    AudioBuffer<float> audio(2, 512); audio.clear(); audio.setSample(0, 5, .5f);
    std::vector<int> played;
    const auto run = [&](NoteProcessor& q, int blocks, bool press) {
        for (int b = 0; b < blocks; ++b) {
            MidiBuffer midi;
            if (press && b == 0) { for (int n : { 60, 64, 67 }) midi.addEvent(MidiMessage::noteOn(1, n, uint8(100)), 0); midi.addEvent(MidiMessage::pitchWheel(1, 9000), 3); const uint8 sysex[] { 1, 2, 3 }; midi.addEvent(MidiMessage::createSysExMessage(sysex, 3), 4); }
            q.processBlock(audio, midi); head.beat += 512 / 24000.0;
            for (const auto m : midi) { if (m.getMessage().isNoteOn()) played.push_back(m.getMessage().getNoteNumber()); }
            if (press && b == 0) { int bends = 0, others = 0; for (const auto m : midi) { bends += m.getMessage().isPitchWheel(); others += m.getMessage().isSysEx(); } check(bends == 1 && others == 1, "other MIDI passes through"); }
        }
    };
    run(p, 47, true); check(played == std::vector<int>({ 60, 64, 67, 60 }) || played == std::vector<int>({ 60, 64, 67, 60, 64 }), "arpeggio"); check(audio.getSample(0, 5) == .5f, "audio passes through"); check(p.step() >= 0, "playhead");
    auto pattern = p.pattern(); const int velocities[] { 130, 70, 100, 60, 150, 80, 110, 50, 125, 70, 100, 60, 150, 90, 120, 60 };
    *p.steps = 16; for (int i = 0; i < 16; ++i) { auto& s = pattern.steps[size_t(i)]; s.velocity = velocities[i]; s.shift = i % 5 - 2; s.repeats = i % 6 == 5 ? 3 : 1; s.chance = i % 4 == 3 ? 60 : 100; s.on = i % 7 != 3; } pattern.steps[9].every = 4; pattern.steps[9].turn = 2; p.setPattern(pattern);
    *p.snap = true; *p.source = 1; p.setKey({ 9, notes::scales[1].mask }); check(p.key() == notes::Scale({ 9, 1453 }), "own key");
    MemoryBlock state; p.getStateInformation(state); NoteProcessor q; q.setStateInformation(state.getData(), int(state.getSize())); pattern.length = 16; check(q.pattern() == pattern && q.key() == p.key() && q.snap->get() && q.steps->get() == 16, "saved and loaded");
    q.setStateInformation("rubbish", 7); check(q.pattern() == pattern, "bad state is ignored");
    head.beat = 1; run(p, 20, true);
    std::unique_ptr<AudioProcessorEditor> editor(p.createEditor());
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory(); picture(*editor, folder.getChildFile("velocity.png"));
        for (auto* c : editor->getChildren()) if (auto* b = dynamic_cast<TextButton*>(c)) if (b->getButtonText() == "Shift") b->setToggleState(true, sendNotificationSync);
        editor->setSize(760, 470); picture(*editor, folder.getChildFile("shift.png"));
    }
    std::cout << "Plugin smoke test passed\n";
}
