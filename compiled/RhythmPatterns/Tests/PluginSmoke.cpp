// Runs the plugin outside REAPER: notes, saved state, drawing patterns, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
#include <set>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static void picture(Component& c, const File& file) { const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2); file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture"); }
template <class T> static T* find(Component& c) { for (auto* k : c.getChildren()) if (auto* t = dynamic_cast<T*>(k)) return t; check(false, "a part of the editor"); return nullptr; }
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    RhythmProcessor p; p.prepareToPlay(48000, 512);
    AudioBuffer<float> audio(2, 512); audio.clear(); audio.setSample(0, 5, .5f);
    int ons = 0, offs = 0, wheels = 0; std::set<int> heard;
    const auto send = [&](std::vector<MidiMessage> list, int blocks = 1) { for (int b = 0; b < blocks; ++b) { MidiBuffer m; if (b == 0) for (auto& x : list) m.addEvent(x, 0); p.processBlock(audio, m); for (const auto e : m) { ons += e.getMessage().isNoteOn(); if (e.getMessage().isNoteOn()) heard.insert(e.getMessage().getNoteNumber()); offs += e.getMessage().isNoteOff(); wheels += e.getMessage().isPitchWheel(); } } };
    const auto down = [](int n) { return MidiMessage::noteOn(1, n, uint8(100)); }; const auto lift = [](int n) { return MidiMessage::noteOff(1, n); };
    // One note, as it comes
    check(p.isLine() && p.nameOf(1) == "Octaves", "it starts with one note"); *p.number = 2; send({ down(40) }, 188); check(heard == std::set<int> { 40, 52 } && p.lead().pitch == 40, "a bass line in octaves"); send({ lift(40) }, 2); check(ons == offs && ons >= 7, "which ends");
    heard.clear(); p.hear(true); send({}, 94); check(heard == std::set<int> { 40, 52 }, "trying the last note"); *p.mode = 1; heard.clear(); send({}, 94); check(heard.count(64) && heard.count(67), "and a chord, in the other mode"); p.hear(false); send({}, 2); check(ons == offs, "and their end"); *p.number = 1; ons = offs = 0;
    check(!p.isLine() && p.nameOf(0) == "Pop drive", "chords have their own patterns");
    send({ down(60), down(64), down(67), MidiMessage::pitchWheel(1, 9000) }, 188); check(ons >= 12 && wheels == 1 && p.holding(), "two seconds of a chord"); check(audio.getSample(0, 5) == .5f, "audio passes through");
    send({ lift(60), lift(64), lift(67) }, 4); check(ons == offs && !p.holding() && p.playingStep() < 0, "it ends"); check(p.heldChord().count == 3, "the last chord is remembered");
    const int was = ons; p.hear(true); send({}, 94); check(ons > was, "trying a pattern"); p.hear(false); send({}, 4); check(ons == offs, "and its end");
    // State
    *p.number = 3; auto own = p.pattern(); own.put(rhythm::bass, 4, 3, true); own.steps[5].level = 37; own.steps[6].stroke = rhythm::up; own.length = 13; own.rate = 3; p.change(own, "x", "Mine & \"yours\""); *p.swing = 40; *p.keys = 3; *p.fillEvery = 2;
    *p.mode = 0; auto low = p.pattern(); check(low.line, "a pattern for one note"); low.put(rhythm::octaveBelow, 3, 2); p.change(low, "x", "Low one"); *p.noteLength = 60; *p.steps = 1; *p.mode = 1;
    MemoryBlock state; p.getStateInformation(state); RhythmProcessor q; q.setStateInformation(state.getData(), int(state.getSize()));
    bool same = q.chosen() == 2 && q.nameOf(2) == p.nameOf(2) && q.swing->get() == 40 && q.settings().keysFrom == 24 && q.settings().fillEvery == 4; for (int i = 0; i < rhythm::patternCount; ++i) same = same && q.pattern(i) == p.pattern(i); check(same, "saved and loaded"); check(!q.isLine() && q.noteLength->get() == 60, "with the mode"); *q.mode = 0; check(q.pattern(2) == low && q.nameOf(2) == "Low one", "and the patterns for one note"); *q.mode = 1;
    { auto old = AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize())); old->removeAttribute("mode"); old->deleteAllChildElementsWithTagName("Line"); MemoryBlock was01; AudioProcessor::copyXmlToBinary(*old, was01); RhythmProcessor r; check(r.isLine(), "new"); r.setStateInformation(was01.getData(), int(was01.getSize())); check(!r.isLine() && r.pattern(2) == p.pattern(2) && r.nameOf(2) == p.nameOf(2), "a project from 0.1 opens as it was"); }
 q.setStateInformation("rubbish", 7); check(q.pattern(2) == p.pattern(2), "bad state is ignored");
    *p.number = 1; *p.swing = 0; *p.keys = 0; *p.fillEvery = 0;
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); auto& editor = dynamic_cast<RhythmEditor&>(*e);
        *p.mode = 0; *p.noteLength = 100; *p.steps = 0; *p.number = 3; { const auto& w = rhythm::lines[7]; p.change(rhythm::read(w.rate, w.rows, true), "x", String("Funk")); } send({ down(40) }, 70); editor.refresh(); picture(editor, folder.getChildFile("line.png"));
        auto* grid1 = find<PatternGrid>(editor); auto* library1 = find<LibraryPanel>(editor); check(library1->shown().front().pattern.line, "the library for one note"); library1->use(library1->shown()[2]); check(p.nameOf(2) == "Octaves" && p.pattern().line, "from it");
        check(grid1->cell(rhythm::octaveBelow, 0).getBottom() < grid1->cell(PatternGrid::levels, 0).getY(), "rows above the levels"); send({ lift(40) }, 2);
        *p.number = 5; library1->style.setSelectedId(3, sendNotificationSync); editor.setSize(1300, 800); send({ down(45) }, 40); editor.refresh(); picture(editor, folder.getChildFile("line-large.png")); send({ lift(45) }, 2);
        { auto* mode = find<theme::Segments>(editor); const auto click = [&](float x) { const Point<float> at(x, 15); mode->mouseDown(MouseEvent(Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, mode, mode, Time::getCurrentTime(), at, Time::getCurrentTime(), 1, false)); editor.refresh(); };
          for (int i = 0; i < 3; ++i) { click(float(mode->getWidth()) - 20); check(!p.isLine() && !find<LibraryPanel>(editor)->shown().front().pattern.line, "a click on Chord"); click(20); check(p.isLine() && find<LibraryPanel>(editor)->shown().front().pattern.line, "a click on One note"); }
          editor.setVisible(true); for (const float x : { 5.f, 34.f, 60.f }) check(editor.getComponentAt(mode->getBounds().toFloat().getTopLeft() + Point<float>(x, 15)) == mode, "nothing covers the switch"); }
        *p.mode = 1; *p.number = 1; editor.setSize(1000, 660); editor.refresh(); check(!find<LibraryPanel>(editor)->shown().front().pattern.line, "the library for chords");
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
