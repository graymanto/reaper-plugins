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
    check(p.getParameters().size() == rack::firstChainParameter + rack::maxChains && p.getParameters()[rack::chainParameter]->getName(50) == "Chain" && p.getParameters()[rack::patternParameter]->getName(50) == "Pattern", "parameter count and order");
    check(p.getParameters()[rack::maxLanes]->getName(50) == "Enabled", "outputs come first");

    rack::Sequence s;
    const char* names[] { "ReaEQ", "JS: Saturation", "ReaDelay", "ReaVerbate", "ReaPitch" };
    const char* aliases[] { "Filter", "Drive", "Delay", "Space", "Pitch" };
    for (int i = 0; i < 5; ++i) { s.addLane("guid" + std::to_string(i), names[i], i != 2); s.lanes.back().alias = aliases[i]; s.lanes.back().colour = theme::lanes[i].getARGB(); s.lanes.back().blocks.clear(); }
    const std::vector<rack::Block> drawn[] { { { 0, 2880 }, { 4800, 6720 }, { 7680, 10080 } }, { { 3360, 4800 }, { 6720, 7680 } }, { { 2880, 3840 }, { 7200, 7680 }, { 14400, 15360 } }, { { 0, 1920 } }, { { 480, 960 }, { 1440, 1920 } } };
    for (size_t i = 0; i < 5; ++i) for (auto b : drawn[i]) s.lanes[i].blocks.paint(b.start, b.end);
    s.lanes[4].length = 2880; s.lanes[1].mute = true;
    const auto map = [&](int macro, const char* fx, const char* name, int param, double from, double to, double curve) {
        auto* t = s.addTarget(macro, fx, param, 0, 0); check(t != nullptr, "map"); t->fxName = fx; t->paramName = name; t->from = from; t->to = to; t->curve = curve; };
    s.macros[0].name = "Brightness"; s.macros[1].name = "Space";
    map(0, "ReaEQ", "Freq-High Shelf", 4, .2, .9, .5); map(0, "ReaDelay", "Feedback", 7, .1, .6, 0); map(0, "JS: Saturation", "Amount", 0, .8, .1, -.4); map(1, "ReaVerbate", "Room size", 2, .3, 1, 0);
    p.preview(s);
    check(p.getParameters()[rack::firstMacroParameter]->getName(50) == "Macro 1 - Brightness", "macro name reaches the host");
    p.macros[0]->setValueNotifyingHost(.5f); p.macros[1]->setValueNotifyingHost(.7f);

    AudioBuffer<float> audio(2, 512); MidiBuffer midi;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) audio.setSample(c, i, float(i) * .001f + float(c));
    const auto copy = audio;
    const auto off = [&](int lane) { return p.getParameters()[lane]->getValue(); };
    p.processBlock(audio, midi);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) check(audio.getSample(c, i) == copy.getSample(c, i), "audio passes through");
    check(off(0) == 0 && off(1) == 1 && off(2) == 1 && off(4) == 1, "states at the start of the loop");
    const auto target = [&](int n) { return p.getParameters()[rack::firstTargetParameter + n]->getValue(); };
    check(std::abs(target(1) - .35f) < 1e-5f && target(0) < .4f && target(2) < .45f, "macro outputs follow range and curve");
    head.quarters = 3; p.processBlock(audio, midi); check(off(0) == 1 && off(2) == 0, "states on beat 4");
    head.playing = false; p.processBlock(audio, midi); check(off(0) == 0 && off(2) == 1, "stopped: as each effect was");
    head.playing = true; *p.enabled = false; p.processBlock(audio, midi); check(off(0) == 0 && off(1) == 0, "disabled: as each effect was"); *p.enabled = true;

    // A second pattern: chosen in bar 2, it waits for bar 3.
    auto more = s; more.patternName = "Verse"; more.addPattern(true); more.patternName = "Chorus"; more.lanes[0].blocks.clear(); more.length = 7680; more.openPattern(0);
    p.preview(more);
    head.quarters = 4.5; p.processBlock(audio, midi); check(off(0) == 1, "first pattern in bar 2");
    head.quarters = 5; p.processBlock(audio, midi); check(off(0) == 0, "first pattern, on");
    p.choosePattern(1); head.quarters = 5.1; p.processBlock(audio, midi); check(off(0) == 0 && p.playingPattern() == 0 && p.chosenPattern() == 1, "waits for the bar");
    head.quarters = 8.01; p.processBlock(audio, midi); check(off(0) == 1 && p.playingPattern() == 1, "switches at the bar");
    check(p.pattern->getCurrentValueAsText() == "2 - Chorus", "pattern name reaches the host");
    more.openSong(); more.lanes[2].blocks.paint(960 * 40, 960 * 44); more.openPattern(1); p.preview(more);
    head.quarters = 41; p.processBlock(audio, midi); check(off(2) == 0, "timeline plays"); head.quarters = 45; p.processBlock(audio, midi); check(off(2) == 1, "timeline off outside its blocks");
    more.openSong(); p.preview(more);
    { MemoryBlock open; p.getStateInformation(open); RackProcessor r; r.setStateInformation(open.getData(), int(open.getSize())); check(r.sequence() == more && r.timelineOpen(), "an open timeline survives a round trip"); }
    more.openPattern(0); p.preview(more); s = more;

    // Three chains: blending, and the crossfade when it jumps.
    for (const char* name : { "Clean", "Crushed", "Wide" }) { auto* c = s.addChain(std::string("box") + name, name); c->colour = theme::lanes[c->number].getARGB(); }
    s.chains[1].level = .5; p.preview(s); head.playing = false;
    const auto run = [&](float at, int blocks) { *p.chain = at; for (int i = 0; i < blocks; ++i) p.processBlock(audio, midi); };
    run(1, 20); check(p.chainLevel(0) == 1 && p.chainLevel(1) == 0, "one chain alone");
    run(3, 1); check(p.chainLevel(0) > .3f && p.chainLevel(0) < .6f && p.chainLevel(2) > .4f, "a jump crossfades"); run(3, 2); check(p.chainLevel(0) == 0 && p.chainLevel(2) == 1, "then finishes");
    run(1.4f, 9); check(std::abs(p.chainLevel(0) - .6f) < 1e-4f && std::abs(p.chainLevel(1) - .2f) < 1e-4f, "a blend, with a chain's own level");
    check(p.chain->getCurrentValueAsText() == "1 - Clean 60% / 2 - Crushed 40%", "blend reaches the host as text"); head.playing = true;

    MemoryBlock saved; p.getStateInformation(saved);
    RackProcessor q; q.setStateInformation(saved.getData(), int(saved.getSize()));
    check(q.sequence() == p.sequence() && q.chosenPattern() == 1, "state survives a round trip");
    check(q.macros[0]->get() == .5f && std::abs(q.getParameters()[rack::firstTargetParameter + 1]->getValue() - .35f) < 1e-5f, "macro outputs are right as soon as a project loads");
    check(q.chain->get() == p.chain->get() && std::abs(q.chainLevel(0) - .6f) < 1e-4f && std::abs(q.chainLevel(1) - .2f) < 1e-4f, "chain levels are right as soon as a project loads");
    for (size_t cut = 0; cut < saved.getSize(); cut += 97) q.setStateInformation(saved.getData(), int(cut));
    check(q.sequence() == p.sequence(), "damaged state is ignored");
    auto tree = rack::toTree(p.sequence());
    tree.getChild(4).setProperty("output", 0, nullptr); tree.getChild(5).setProperty("blocks", "5:1 x:y 99999999999999999999:3 -8:480", nullptr);
    tree.setProperty("length", "nan", nullptr);
    rack::Sequence odd; check(rack::fromTree(tree, odd), "odd values load");
    check(odd.lanes.size() == 4 && odd.length > 0, "duplicate outputs are dropped");

    auto next = p.sequence(); next.lanes[0].blocks.clear(); p.apply(next, "Clear"); check(p.canUndo(), "undo recorded");
    p.undo(); check(p.sequence() == s, "undo"); p.redo(); check(p.sequence() == next, "redo"); p.undo();

    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        std::unique_ptr<AudioProcessorEditor> editor(p.createEditor());
        picture(*editor, folder.getChildFile("editor.png"));
        editor->setSize(800, 540); picture(*editor, folder.getChildFile("small.png"));
        const auto two = p.sequence(); auto full = two; while (full.addPattern(true) >= 0) {}
        p.preview(full); picture(*editor, folder.getChildFile("many.png")); p.preview(two);
        editor->setSize(1100, 730);
        p.showChains = true; editor->resized(); for (auto* c : editor->getChildren()) if (auto* row = dynamic_cast<ChainStrip*>(c)) row->tick();
        picture(*editor, folder.getChildFile("chains.png")); editor->setSize(800, 540);
        { auto many = p.sequence(); while (many.addChain("m" + std::to_string(many.chains.size()), "Parallel comp")) {} for (auto& c : many.chains) c.colour = theme::lanes[c.number].getARGB(); const auto few = p.sequence(); p.preview(many); picture(*editor, folder.getChildFile("chains-small.png")); p.preview(few); }
        { const auto racks = folder.getChildFile("Racks"); racks.createDirectory(); racks.getChildFile("Dub throw.RfxChain").replaceWithText("x");
          for (auto* c : editor->getChildren()) if (auto* prompt = dynamic_cast<SavePrompt*>(c)) {
              prompt->open("Dub throw?", racks, {}); editor->setSize(1100, 730); picture(*editor, folder.getChildFile("save.png")); prompt->open("New one", racks, {}); editor->setSize(800, 540); picture(*editor, folder.getChildFile("save-small.png")); prompt->setVisible(false); } }
        p.showChains = false; editor->setSize(1100, 730);
        for (auto* c : editor->getChildren()) if (auto* bar = dynamic_cast<PatternBar*>(c)) { bar->tick(); picture(*editor, folder.getChildFile("in-use.png")); bar->toggleTimeline(); picture(*editor, folder.getChildFile("timeline.png")); bar->toggleTimeline(); }
        for (auto* c : editor->getChildren()) if (auto* strip = dynamic_cast<MacroStrip*>(c)) strip->onSelect(0);
        editor->setSize(1100, 730); picture(*editor, folder.getChildFile("macro.png"));
        editor->setSize(800, 540); picture(*editor, folder.getChildFile("macro-small.png"));
        RackProcessor empty; empty.showChains = true; std::unique_ptr<AudioProcessorEditor> blank(empty.createEditor()); picture(*blank, folder.getChildFile("empty.png"));
    }
    std::cout << "plugin smoke test passed\n";
}
