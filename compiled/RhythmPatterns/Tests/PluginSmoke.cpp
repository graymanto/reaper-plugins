// Runs the plugin outside REAPER: notes, saved state, drawing patterns, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static void picture(Component& c, const File& file) { const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2); file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture"); }
template <class T> static T* find(Component& c) { for (auto* k : c.getChildren()) if (auto* t = dynamic_cast<T*>(k)) return t; check(false, "a part of the editor"); return nullptr; }
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    RhythmProcessor p; p.prepareToPlay(48000, 512);
    AudioBuffer<float> audio(2, 512); audio.clear(); audio.setSample(0, 5, .5f);
    int ons = 0, offs = 0, wheels = 0;
    const auto send = [&](std::vector<MidiMessage> list, int blocks = 1) { for (int b = 0; b < blocks; ++b) { MidiBuffer m; if (b == 0) for (auto& x : list) m.addEvent(x, 0); p.processBlock(audio, m); for (const auto e : m) { ons += e.getMessage().isNoteOn(); offs += e.getMessage().isNoteOff(); wheels += e.getMessage().isPitchWheel(); } } };
    const auto down = [](int n) { return MidiMessage::noteOn(1, n, uint8(100)); }; const auto lift = [](int n) { return MidiMessage::noteOff(1, n); };
    send({ down(60), down(64), down(67), MidiMessage::pitchWheel(1, 9000) }, 188); check(ons >= 12 && wheels == 1 && p.holding(), "two seconds of a chord"); check(audio.getSample(0, 5) == .5f, "audio passes through");
    send({ lift(60), lift(64), lift(67) }, 4); check(ons == offs && !p.holding() && p.playingStep() < 0, "it ends"); check(p.heldChord().count == 3, "the last chord is remembered");
    const int was = ons; p.hear(true); send({}, 94); check(ons > was, "trying a pattern"); p.hear(false); send({}, 4); check(ons == offs, "and its end");
    // State
    *p.number = 3; auto own = p.pattern(); own.put(rhythm::bass, 4, 3, true); own.steps[5].level = 37; own.steps[6].stroke = rhythm::up; own.length = 13; own.rate = 3; p.change(own, "x", "Mine & \"yours\""); *p.swing = 40; *p.keys = 3; *p.fillEvery = 2;
    MemoryBlock state; p.getStateInformation(state); RhythmProcessor q; q.setStateInformation(state.getData(), int(state.getSize()));
    bool same = q.chosen() == 2 && q.nameOf(2) == p.nameOf(2) && q.swing->get() == 40 && q.settings().keysFrom == 24 && q.settings().fillEvery == 4; for (int i = 0; i < rhythm::patternCount; ++i) same = same && q.pattern(i) == p.pattern(i); check(same, "saved and loaded"); q.setStateInformation("rubbish", 7); check(q.pattern(2) == p.pattern(2), "bad state is ignored");
    *p.number = 1; *p.swing = 0; *p.keys = 0; *p.fillEvery = 0;
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); auto& editor = dynamic_cast<RhythmEditor&>(*e);
        picture(editor, folder.getChildFile("start.png"));
        *p.sound = 1; *p.number = 4; send({ down(57), down(60), down(64) }, 60); editor.refresh(); editor.setSize(1000, 640); picture(editor, folder.getChildFile("guitar.png")); send({ lift(57), lift(60), lift(64) });
        *p.number = 3; auto* library = find<LibraryPanel>(editor); library->style.setSelectedId(3, sendNotificationSync); *p.fillEvery = 2; editor.setSize(1400, 860); editor.refresh(); picture(editor, folder.getChildFile("large.png"));
        library->use(library->shown()[6]); check(p.nameOf(2) == library->shown()[6].name && p.pattern() == library->shown()[6].pattern, "from the library");
        // Drawing
        auto* grid = find<PatternGrid>(editor); auto empty = p.pattern(); for (auto& s : empty.steps) s = {}; empty.length = 16; p.change(empty, "x"); editor.refresh();
        const auto mouse = [&](Point<float> a, Point<float> b) { const auto make = [&](Point<float> at, bool moved) { return MouseEvent(Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, grid, grid, Time::getCurrentTime(), a, Time::getCurrentTime(), 1, moved); }; grid->mouseDown(make(a, false)); if (a != b) { grid->mouseDrag(make(a + (b - a) / 2.f, true)); grid->mouseDrag(make(b, true)); } grid->mouseUp(make(b, a != b)); };
        const auto mid = [&](int row, int step) { return grid->cell(row, step).getCentre(); }; const auto block = [&](int row, int step) { return int(p.pattern().steps[size_t(step)].rows[size_t(row)].length); };
        mouse(mid(0, 2), mid(0, 5)); check(block(0, 2) == 4, "draw a long note"); mouse(mid(0, 3), mid(0, 7)); check(block(0, 2) == 0 && block(0, 6) == 4, "move it");
        const auto end = Point<float>(grid->cell(0, 9).getRight() - 2, mid(0, 9).y); mouse(end, mid(0, 12)); check(block(0, 6) == 7, "make it longer"); mouse(mid(0, 8), mid(0, 8)); check(p.pattern().empty(), "a click removes it"); mouse(mid(5, 3), mid(5, 3)); check(block(5, 3) == 1, "a click adds one");
        mouse(mid(PatternGrid::strokes, 3), mid(PatternGrid::strokes, 3)); check(p.pattern().steps[3].stroke == rhythm::down, "a stroke"); mouse(mid(PatternGrid::levels, 2), mid(PatternGrid::levels, 9)); bool all = true; for (int i = 2; i <= 9; ++i) all = all && std::abs(p.pattern().steps[size_t(i)].level - 75) < 4; check(all && p.pattern().steps[10].level == 100, "levels drawn across");
    }
    std::cout << "Plugin smoke test passed\n";
}
