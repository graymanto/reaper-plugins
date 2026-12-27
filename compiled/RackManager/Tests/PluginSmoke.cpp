// Runs the plugin outside REAPER: outputs, saved state, and pictures of the editor.
#include "../Source/Processor.h"
#include "../Source/Editor.h"
#include "../Source/State.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }

struct Head final : AudioPlayHead {
    double quarters = 0; bool playing = true;
    Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setPpqPosition(quarters); p.setIsPlaying(playing); p.setBpm(120.0); return p; }
};
static void picture(Component& c, const File& file) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2);
    file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture");
}

int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    RackProcessor p;
    Head head; p.setPlayHead(&head);
    p.prepareToPlay(48000, 512);
    check(p.getParameters().size() == rack::maxLanes + 2, "parameter count");
    check(p.getParameters()[rack::maxLanes]->getName(50) == "Enabled", "outputs come first");

    rack::Sequence s;
    const char* names[] { "ReaEQ", "JS: Saturation", "ReaDelay", "ReaVerbate", "ReaPitch" };
    const char* aliases[] { "Filter", "Drive", "Delay", "Space", "Pitch" };
    for (int i = 0; i < 5; ++i) { s.addLane("guid" + std::to_string(i), names[i], i != 2); s.lanes.back().alias = aliases[i]; s.lanes.back().colour = theme::lanes[i].getARGB(); s.lanes.back().blocks.clear(); }
    const std::vector<rack::Block> drawn[] { { { 0, 2880 }, { 4800, 6720 }, { 7680, 10080 } }, { { 3360, 4800 }, { 6720, 7680 } }, { { 2880, 3840 }, { 7200, 7680 }, { 14400, 15360 } }, { { 0, 1920 } }, { { 480, 960 }, { 1440, 1920 } } };
    for (size_t i = 0; i < 5; ++i) for (auto b : drawn[i]) s.lanes[i].blocks.paint(b.start, b.end);
    s.lanes[4].length = 2880; s.lanes[1].mute = true;
    p.preview(s);

    AudioBuffer<float> audio(2, 512); MidiBuffer midi;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) audio.setSample(c, i, float(i) * .001f + float(c));
    const auto copy = audio;
    const auto off = [&](int lane) { return p.getParameters()[lane]->getValue(); };
    p.processBlock(audio, midi);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) check(audio.getSample(c, i) == copy.getSample(c, i), "audio passes through");
    check(off(0) == 0 && off(1) == 1 && off(2) == 1 && off(4) == 1, "states at the start of the loop");
    head.quarters = 3; p.processBlock(audio, midi); check(off(0) == 1 && off(2) == 0, "states on beat 4");
    head.playing = false; p.processBlock(audio, midi); check(off(0) == 0 && off(2) == 1, "stopped: as each effect was");
    head.playing = true; *p.enabled = false; p.processBlock(audio, midi); check(off(0) == 0 && off(1) == 0, "disabled: as each effect was"); *p.enabled = true;

    MemoryBlock saved; p.getStateInformation(saved);
    RackProcessor q; q.setStateInformation(saved.getData(), int(saved.getSize()));
    check(q.sequence() == p.sequence(), "state survives a round trip");
    for (size_t cut = 0; cut < saved.getSize(); cut += 97) q.setStateInformation(saved.getData(), int(cut));
    check(q.sequence() == p.sequence(), "damaged state is ignored");
    auto tree = rack::toTree(p.sequence());
    tree.getChild(1).setProperty("output", 0, nullptr); tree.getChild(2).setProperty("blocks", "5:1 x:y 99999999999999999999:3 -8:480", nullptr);
    tree.setProperty("length", "nan", nullptr);
    rack::Sequence odd; check(rack::fromTree(tree, odd), "odd values load");
    check(odd.lanes.size() == 4 && odd.length > 0, "duplicate outputs are dropped");

    auto next = p.sequence(); next.lanes[0].blocks.clear(); p.apply(next, "Clear"); check(p.canUndo(), "undo recorded");
    p.undo(); check(p.sequence() == s, "undo"); p.redo(); check(p.sequence() == next, "redo"); p.undo();

    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        std::unique_ptr<AudioProcessorEditor> editor(p.createEditor());
        picture(*editor, folder.getChildFile("editor.png"));
        editor->setSize(800, 420); picture(*editor, folder.getChildFile("small.png"));
        RackProcessor empty; std::unique_ptr<AudioProcessorEditor> blank(empty.createEditor()); picture(*blank, folder.getChildFile("empty.png"));
    }
    std::cout << "plugin smoke test passed\n";
}
