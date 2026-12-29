// Runs the plugin outside REAPER: audio, saved state, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static void picture(Component& c, const File& file) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2);
    file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture");
}
// Drum-like hits on the main input, and a steady tone on the sidechain.
static void play(EnvelopeProcessor& p, double seconds, float hits = .8f, float tone = .1f) {
    static int64 at = 0; Random rng(3);
    for (int b = 0; b < int(seconds * 48000 / 512); ++b) {
        AudioBuffer<float> audio(4, 512); MidiBuffer midi;
        for (int i = 0; i < 512; ++i, ++at) {
            const double t = double(at % 24000) / 48000, loud = at / 24000 % 4 == 2 ? .35 : 1;
            const auto x = float(hits * loud * std::exp(-t * 14) * std::sin(2 * MathConstants<double>::pi * (55 + 90 * std::exp(-t * 40)) * t) + hits * .05 * rng.nextFloat() * std::exp(-std::fmod(t, .125) * 60)), y = float(tone * std::sin(double(at) * .05));
            audio.setSample(0, i, x); audio.setSample(1, i, x); audio.setSample(2, i, y); audio.setSample(3, i, y);
        }
        AudioBuffer<float> copy; copy.makeCopyOf(audio);
        p.processBlock(audio, midi);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) check(audio.getSample(c, i) == copy.getSample(c, i), "audio passes through");
    }
}
static MouseEvent mouse(Component& c, Point<float> at, Point<float> from, bool moved) {
    return { Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), from, Time::getCurrentTime(), 1, moved };
}
static void drag(Component& c, Point<float> from, Point<float> to) { c.mouseDown(mouse(c, from, from, false)); c.mouseDrag(mouse(c, to, from, true)); c.mouseUp(mouse(c, to, from, true)); }
template <class T> static T& part(Component& c) { for (auto* child : c.getChildren()) if (auto* t = dynamic_cast<T*>(child)) return *t; check(false, "find part"); std::abort(); }
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    EnvelopeProcessor p; p.setRateAndBufferSizeDetails(48000, 512); p.prepareToPlay(48000, 512);
    check(p.getTotalNumInputChannels() == 4 && p.getTotalNumOutputChannels() == 2, "a sidechain beside the main input");
    { auto wide = p.getBusesLayout(); wide.inputBuses.set(0, AudioChannelSet::quadraphonic()); wide.outputBuses.set(0, AudioChannelSet::quadraphonic()); check(!p.checkBusesLayoutSupported(wide), "stays stereo, so the sidechain keeps its pins"); }
    auto params = p.getParameters();
    check(params[0]->getName(50) == "Output 1" && params[15]->getName(50) == "Output 16" && params[16]->getName(50) == "Instance" && params[16]->getCurrentValueAsText() == p.link.ownTag(), "parameter order, which projects depend on");
    env::Targets all { { 0, "{A}", "ReaEQ", "Freq-Low Shelf", 1, .2, .7, 0 }, { 3, "{A}", "ReaEQ", "Gain-Band 2", 4, .9, .1, .5 } };
    p.apply(all, "Test"); check(p.targets() == all, "targets");
    play(p, 1, 0, .1f); check(p.now() == 0 && params[0]->getValue() == .2f && params[3]->getValue() == .9f, "quiet");
    *p.input = 1; play(p, 1, 0, .1f); check(std::abs(p.now() - 20.f / 34) < .01f && std::abs(params[0]->getValue() - (.2f + .5f * p.now())) < 1e-4f && params[3]->getValue() < .9f && params[3]->getValue() > .4f, "sidechain at -20 dB");
    check(params[1]->getValue() == 0, "an unused output stays put");
    *p.on = false; play(p, .1); check(p.now() == 0 && params[0]->getValue() == .2f, "off"); *p.on = true; *p.input = 0;
    { env::Targets full; for (int n = 0; n < env::maxTargets; ++n) full.push_back({ n, "{A}", "x", "y", n }); check(!p.map(full, "{A}", 99) && !p.map(all, "{none}", 0), "no room, or nothing there"); }
    *p.attack = 12; *p.lowCut = 200; *p.floor = -50; *p.mode = 1;
    all[1].name = "Caf\xc3\xa9 <\"&"; p.apply(all, "Test");
    MemoryBlock state; p.getStateInformation(state); EnvelopeProcessor q; q.setStateInformation(state.getData(), int(state.getSize()));
    check(q.targets() == all && std::abs(q.attack->get() - 12) < .01f && std::abs(q.lowCut->get() - 200) < .1f && q.floor->get() == -50 && q.mode->getIndex() == 1 && q.on->get(), "saved and loaded");
    check(q.getParameters()[0]->getValue() == .2f, "outputs are right before the audio starts");
    q.setStateInformation("rubbish", 7); check(q.targets() == all, "bad state is ignored");
    check(q.listenTo("{B}").isNotEmpty() && q.listenTo({}).isEmpty() && q.input->getIndex() == 0, "other tracks need REAPER");
    *p.attack = 5; *p.lowCut = 20; *p.floor = -40; *p.mode = 0;
    {
        std::unique_ptr<AudioProcessorEditor> e(p.createEditor());
        auto& list = part<RangeList>(*e); auto& view = part<LevelView>(*e);
        const float w = float(list.getWidth()), left = RangeList::rangeLeft(list.getWidth()), length = w - (w < 500 ? 120 : 136) - left; // as RangeList lays it out
        drag(list, { left + length * .2f, 68 }, { left + length * .4f, 68 }); check(std::abs(p.targets()[0].from - .4) < .01 && p.targets()[0].to == .7, "drag an end of the range");
        drag(list, { w - 80, 126 }, { w - 80, 96 }); check(p.targets()[1].curve > .7, "drag a falling curve up");
        const float before = p.floor->get(); drag(view, { 300, 12 + (float(view.getHeight()) - 24) * before / -72 }, { 300, 12 + (float(view.getHeight()) - 24) * 30 / 72 });
        check(std::abs(p.floor->get() + 30) < .2f, "drag the floor"); *p.floor = before;
        p.apply(all, "Test");
    }
    play(p, 7); p.fitRange(); check(p.ceiling->get() > -10 && p.floor->get() < -15 && p.ceiling->get() - p.floor->get() >= 6, "fit");
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        const auto shot = [&](const char* file, int w = 880, int h = 600) { std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); e->setSize(w, h); picture(*e, folder.getChildFile(file)); };
        all[1].name = "Gain-Band 2"; all.push_back({ 1, "{B}", "ReaVerbate", "Wet", 0, .1, .8, -.4 }); p.apply(all, "Test"); play(p, .3);
        shot("main.png"); shot("small.png", 720, 470); shot("large.png", 1300, 900);
        p.apply({}, "Test"); shot("empty.png"); EnvelopeProcessor fresh; std::unique_ptr<AudioProcessorEditor> e(fresh.createEditor()); picture(*e, folder.getChildFile("new.png"));
    }
    std::cout << "Plugin smoke test passed\n";
}
