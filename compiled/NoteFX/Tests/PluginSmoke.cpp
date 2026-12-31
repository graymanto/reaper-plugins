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
    {
        // A state saved by 0.1 has none of the newer parameters, and loads with them off.
        NoteProcessor r; *r.echo = true; *r.chord = true; r.setBarsOn(5);
        XmlElement old("NoteFX"); old.setAttribute("version", 1); old.setAttribute("arp", 0); old.setAttribute("rate", 3); MemoryBlock data; AudioProcessor::copyXmlToBinary(old, data); r.setStateInformation(data.getData(), int(data.getSize()));
        check(!r.echo->get() && !r.chord->get() && r.barsOn() == 0xff && !r.arp->get() && r.rate->getIndex() == 3, "0.1 state");
        check(r.all().size() == 38 && r.all().back() == r.keeps && r.all()[13] == r.how && r.all()[14] == r.chance, "0.1 parameters keep their places");
        r.setPlayHead(&head); r.prepareToPlay(48000, 512); *r.chord = true; *r.echo = true; *r.echoTime = 4; *r.echoes = 2; head.beat = 0; played.clear();
        MidiBuffer on, off; on.addEvent(MidiMessage::noteOn(1, 60, uint8(100)), 0); off.addEvent(MidiMessage::noteOff(1, 60), 0); int balance = 0;
        for (int b = 0; b < 60; ++b) { MidiBuffer midi; if (b == 0) midi = on; if (b == 5) midi = off; r.processBlock(audio, midi); head.beat += 512 / 24000.0; for (const auto m : midi) { const auto x = m.getMessage(); balance += x.isNoteOn() - x.isNoteOff(); if (x.isNoteOn()) played.push_back(x.getNoteNumber()); } }
        check(played == std::vector<int>({ 60, 64, 67, 60, 64, 67, 60, 64, 67 }) && balance == 0, "chord and echoes");
        r.setBarsOn(0b1011); r.page = 4; MemoryBlock saved; r.getStateInformation(saved); NoteProcessor t; t.setStateInformation(saved.getData(), int(saved.getSize())); check(t.barsOn() == 0b1011 && t.page == 4 && t.echo->get() && t.echoes->get() == 2, "new settings are saved");
    }
    if (argc > 1) {
        const char* const names[] { "chance", "chord", "arpeggio", "strum", "echo" }; *p.chance = true; *p.odds = 75; *p.bars = 4; p.setBarsOn(0b1101); *p.chord = true; *p.voices[2] = 6; *p.voices[3] = -7; *p.strum = true; *p.gap = 60; *p.fade = 60; *p.echo = true; *p.echoes = 5; *p.echoShift = 2;
        p.page = 3; { std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); picture(*e, File(String(argv[1])).getChildFile("strum-arp.png")); } *p.arp = false;
        for (int i = 0; i < 5; ++i) { p.page = i; std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); if (i == 4) e->setSize(760, 470); picture(*e, File(String(argv[1])).getChildFile(String(names[i]) + ".png")); }
    }
    {
        // Scales over time: C major to beat 4, then E major, then nothing, so the project's key, which is F minor
        NoteProcessor r; XmlElement xml("NoteFX"); xml.setAttribute("arp", 0); xml.setAttribute("snap", 1); xml.setAttribute("projectKey", "5 1453"); xml.setAttribute("songScales", "0 4 0 2741;4 8 4 2741;"); xml.setAttribute("songChords", "4 6 9 1 -1;");
        MemoryBlock data; AudioProcessor::copyXmlToBinary(xml, data); r.setStateInformation(data.getData(), int(data.getSize()));
        Head at; r.setPlayHead(&at); r.prepareToPlay(48000, 512);
        const auto notes = [&](int pitch, double from, double each, int count, int blockSize) { // one note every so often, and what came of it
            std::vector<int> got; AudioBuffer<float> some(2, blockSize); long long sample = 0; std::vector<std::pair<long long, int>> when; int on = 0;
            for (int i = 0; i < count; ++i) when.push_back({ std::llround(i * each * 24000), pitch });
            for (size_t n = 0; sample < when.back().first + 24000; sample += blockSize) {
                MidiBuffer midi; at.beat = from + double(sample) / 24000;
                for (size_t k = 0; k < when.size(); ++k) { const auto off = when[k].first + 3000; if (off >= sample && off < sample + blockSize) midi.addEvent(MidiMessage::noteOff(1, pitch), int(off - sample)); }
                for (; n < when.size() && when[n].first < sample + blockSize; ++n) midi.addEvent(MidiMessage::noteOn(1, pitch, uint8(100)), int(when[n].first - sample));
                r.processBlock(some, midi); for (const auto m : midi) { const auto x = m.getMessage(); on += x.isNoteOn() - x.isNoteOff(); if (x.isNoteOn()) got.push_back(x.getNoteNumber()); }
            }
            check(on == 0, "every note ends"); return got; };
        for (int size : { 64, 512, 3001 }) {
            check(notes(60, 0, 1, 10, size) == std::vector<int>({ 60, 60, 60, 60, 59, 59, 59, 59, 60, 60 }), "C goes to B in E major");
            check(notes(65, 3.5, .5, 3, size) == std::vector<int>({ 65, 64, 64 }), "the change is on its beat");
            check(notes(65, 3.96, 1, 1, size) == std::vector<int>({ 64 }), "a note a little ahead has the new scale");
        }
        *r.chord = true; check(notes(64, 3, 1, 2, 512) == std::vector<int>({ 64, 67, 71, 64, 68, 71 }), "chords follow the scale"); *r.chord = false;
        *r.keeps = 1; check(notes(66, 3, 1, 4, 512) == std::vector<int>({ 65, 64, 64, 66 }), "or notes keep to the chord, where there is one"); *r.keeps = 0;
        *r.source = 1; check(notes(60, 3, 1, 2, 512) == std::vector<int>({ 60, 60 }), "its own key stays"); *r.source = 0;
        *r.arp = true; *r.rate = 2; { MidiBuffer midi; midi.addEvent(MidiMessage::noteOn(1, 60, uint8(100)), 0); std::vector<int> got; AudioBuffer<float> some(2, 512); for (int b = 0; b < 200; ++b) { at.beat = 2 + b * 512 / 24000.0; r.processBlock(some, midi); for (const auto m : midi) if (m.getMessage().isNoteOn()) got.push_back(m.getMessage().getNoteNumber()); midi.clear(); } check(got == std::vector<int>({ 60, 60, 59, 59, 59 }) , "a held note arpeggiates through the change"); }
        MemoryBlock saved; r.getStateInformation(saved); NoteProcessor t; t.setStateInformation(saved.getData(), int(saved.getSize())); check(t.project.song() == r.project.song() && t.project.song().scales.size() == 2 && t.project.base() == notes::Scale({ 5, 1453 }), "the song is saved with it");
    }
    std::cout << "Plugin smoke test passed\n";
}
