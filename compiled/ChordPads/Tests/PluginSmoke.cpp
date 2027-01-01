// Runs the plugin outside REAPER: notes, learning, saved state, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static void picture(Component& c, const File& file) { const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2); file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture"); }
template <class T> static T* find(Component& c) { for (auto* k : c.getChildren()) if (auto* t = dynamic_cast<T*>(k)) return t; check(false, "a part of the editor"); return nullptr; }
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    PadProcessor p; p.prepareToPlay(48000, 512);
    AudioBuffer<float> audio(2, 512); audio.clear(); audio.setSample(0, 5, .5f);
    const auto send = [&](std::vector<MidiMessage> list) { MidiBuffer m; for (auto& x : list) m.addEvent(x, 0); p.processBlock(audio, m); std::vector<int> on; int others = 0; for (const auto e : m) { if (e.getMessage().isNoteOn()) on.push_back(e.getMessage().getNoteNumber()); others += e.getMessage().isPitchWheel(); } return std::pair(on, others); };
    const auto down = [](int n) { return MidiMessage::noteOn(1, n, uint8(100)); }; const auto lift = [](int n) { return MidiMessage::noteOff(1, n); };
    const auto pump = [&] { p.update(); };
    auto [on, wheel] = send({ down(36), MidiMessage::pitchWheel(1, 9000) }); check(on.size() == 3 && wheel == 1 && p.playing() == 36, "a chord on C2"); check(audio.getSample(0, 5) == .5f, "audio passes through"); send({ lift(36) }); check(p.playing() < 0, "it ends");
    // Learning: the keys are heard as they are, and saved when the last one is let go
    p.learn(37); check(send({ down(36), down(50), down(55) }).first == std::vector<int>({ 36, 50, 55 }), "keys while learning"); send({ lift(36), lift(50) }); pump(); check(p.learning() == 37, "not yet"); send({ lift(55) }); pump(); check(p.learning() < 0 && p.pad(37).count == 3 && send({ down(37) }).first == std::vector<int>({ 36, 50, 55 }), "learned"); send({ lift(37) });
    p.hear(chords::built(0, chords::maj)); check(send({}).first.size() == 3, "a click"); p.hush(); send({}); check(!p.sounding(60) && !p.sounding(64), "and its end");
    // State
    *p.setNumber = 3; auto seven = chords::built(2, chords::min7); seven.voicing = chords::drop2; seven.bass = 2; seven.octave = -1; p.change(40, seven); p.rename(2, "Chorus"); *p.centre = 70; p.selected = 40; p.first = 24;
    MemoryBlock state; p.getStateInformation(state); PadProcessor q; q.setStateInformation(state.getData(), int(state.getSize()));
    check(q.set() == 2 && q.pads() == p.pads() && q.pads(0) == p.pads(0) && q.setName(2) == "Chorus" && q.centre->get() == 70 && q.selected == 40 && q.first == 24, "saved and loaded"); q.setStateInformation("rubbish", 7); check(q.pad(40) == seven, "bad state is ignored");
    check(PadProcessor::fromText("999 0 0 0 0 0 -1\n5 99 99 99 99 99 99\nhello there you all are here now\n6 0 0")[5].root == 11, "odd text is made safe"); check(send({ down(40) }).first.size() == 5, "another set"); send({ lift(40) });
    *p.setNumber = 1; p.selected = 36; p.first = 36; *p.centre = 62;
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); auto& editor = dynamic_cast<PadEditor&>(*e);
        send({ down(43) }); editor.refresh(); picture(editor, folder.getChildFile("start.png")); send({ lift(43) });
        chords::Set set {}; int k = 36; for (const auto& s : { "57 0 0 0 0 0 -1" }) ignoreUnused(s); for (int t = 0; t < 24; ++t) set[size_t(k++)] = chords::built(t * 5, (t * 7 + 1) % chords::typeCount); set[45] = {}; p.change(set, "x"); *p.source = 1; p.setKey({ 1, notes::scales[1].mask }); p.selected = 40; p.learn(50); editor.refresh(); editor.setSize(1000, 732); picture(editor, folder.getChildFile("full.png")); p.learn(-1);
        p.selected = 45; *p.still = false; editor.setSize(1300, 860); editor.refresh(); picture(editor, folder.getChildFile("empty-key.png"));
        // Clicking through it
        const auto click = [&](Component& c, Point<float> at) { const MouseEvent m(Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), at, Time::getCurrentTime(), 1, false); c.mouseDown(m); send({}); c.mouseUp(m); send({}); editor.refresh(); };
        auto* keys = find<PadKeys>(editor); auto* next = find<NextList>(editor); auto* small = find<NoteKeys>(editor);
        for (int key = 36; key < 60; ++key) check(keys->keyAt(keys->area(key).withTrimmedTop(keys->area(key).getHeight() * .8f).getCentre().toInt()) == key, "every key can be clicked");
        p.change(chords::Set {}, "x"); click(*keys, keys->area(36).getCentre().withY(float(keys->getHeight()) - 6)); check(p.selected == 36, "choose a key");
        for (int i = 0; i < 4; ++i) click(*next, { float(next->getWidth()) - 10, float(NextList::top + 8) }); check(p.pad(36).on() && p.pad(38).on() && p.pad(40).on() && p.pad(41).on() && !p.pad(37).on() && p.selected == 41, "a progression from suggestions");
        std::cout << "Built: "; for (int key : { 36, 38, 40, 41 }) std::cout << chords::nameOf(p.pad(key), p.key()) << ' '; std::cout << '\n';
        const auto before = chords::play(p.pad(41), p.settings().hands).count; click(*small, { 3, float(small->getHeight()) - 4 }); check(p.pad(41).learned() && p.pad(41).count == before + 1, "a note added by hand"); click(*small, { 3, float(small->getHeight()) - 4 }); check(p.pad(41).count == before, "and taken out");
        check(unpack(pack({ 5, p.pad(41) }))->pad == p.pad(41) && !unpack("other"), "what is dragged"); bool silent = true; for (int n = 0; n < 128; ++n) silent = silent && !p.sounding(n); check(silent, "nothing hangs");
    }
    std::cout << "Plugin smoke test passed\n";
}
