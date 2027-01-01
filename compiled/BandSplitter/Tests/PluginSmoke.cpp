// Runs the plugin outside REAPER: audio, saved state, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static void picture(Component& c, const File& file) { const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2); file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture"); }
static MouseEvent mouse(Component& c, Point<float> at, Point<float> from, bool moved) { return { Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), from, Time::getCurrentTime(), 1, moved }; }
static void drag(Component& c, Point<float> from, Point<float> to) { c.mouseDown(mouse(c, from, from, false)); c.mouseDrag(mouse(c, to, from, true)); c.mouseUp(mouse(c, to, from, true)); }
// Returns the largest difference between the input and what a joiner would make of the output, allowing for the latency.
static double play(SplitterProcessor& p, double seconds) {
    static Random rng(3); double worst = 0; const int delay = p.getLatencySamples(); std::vector<float> in; float brown = 0;
    for (int b = 0; b < int(seconds * 48000 / 512); ++b) {
        AudioBuffer<float> audio(12, 512); MidiBuffer midi; audio.clear();
        for (int i = 0; i < 512; ++i) { brown = brown * .985f + (rng.nextFloat() - .5f) * .12f; const float v = brown + (rng.nextFloat() - .5f) * .03f; in.push_back(v); audio.setSample(0, i, v); audio.setSample(1, i, v); }
        p.processBlock(audio, midi);
        for (int i = 0; i < 512; ++i) {
            double sum = 0; for (int n = 0; n < 4; ++n) sum += double(audio.getSample(n * 2, i)) * (audio.getSample(8 + n, i) > 0 ? audio.getSample(8 + n, i) * 16 - 1 : 1);
            const int at = b * 512 + i - delay; if (at >= 0 && b > 30) worst = jmax(worst, std::abs(sum - double(in[size_t(at)])));
        }
    }
    return worst;
}
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    SplitterProcessor p; p.setRateAndBufferSizeDetails(48000, 512); p.prepareToPlay(48000, 512);
    check(p.getTotalNumInputChannels() == 2 && p.getTotalNumOutputChannels() == 12, "channels");
    const StringArray order { "Bands", "Split 1", "Split 2", "Split 3", "Band 1 level", "Band 1 mute", "Band 1 solo", "Band 2 level", "Band 2 mute", "Band 2 solo", "Band 3 level", "Band 3 mute", "Band 3 solo", "Band 4 level", "Band 4 mute", "Band 4 solo", "Phase", "Connected" };
    for (int i = 0; i < order.size(); ++i) check(p.getParameters()[i]->getName(50) == order[i], "parameter order, which projects and the Chain Editor depend on");
    check(play(p, 1) < 1e-12, "changes nothing on its own");
    *p.connected = true; *p.phase = 1; p.prepareToPlay(48000, 512); check(p.getLatencySamples() == 3072, "latency"); check(play(p, 1.5) < 2e-6, "linear phase is the original");
    *p.band[1].mute = true; check(play(p, 1) > .01, "mute"); *p.band[1].mute = false; *p.phase = 0; p.prepareToPlay(48000, 512); check(p.getLatencySamples() == 0, "no latency");
    *p.count = 2; *p.splits[0] = 90; *p.band[2].level = -6; *p.band[3].solo = true;
    MemoryBlock state; p.getStateInformation(state); SplitterProcessor q; q.setStateInformation(state.getData(), int(state.getSize()));
    check(q.bandCount() == 4 && std::abs(q.splits[0]->get() - 90) < .1f && std::abs(q.band[2].level->get() + 6) < .01f && q.band[3].solo->get() && q.connected->get() && q.phase->getIndex() == 0, "saved and loaded");
    q.setStateInformation("rubbish", 7); check(q.bandCount() == 4, "bad state is ignored"); *p.band[3].solo = false; *p.band[2].level = 0;
    std::unique_ptr<AudioProcessorEditor> e(p.createEditor());
    for (auto* c : e->getChildren()) if (auto* v = dynamic_cast<BandView*>(c)) {
        const auto x = [v](double hz) { return 1 + float(v->getWidth() - 2) * float(std::log(hz / 20) / std::log(1000.0)); };
        drag(*v, { x(90), 50 }, { x(200), 50 }); check(std::abs(p.splits[0]->get() - 200) < 3, "drag a split"); drag(*v, { x(200), 50 }, { x(9000), 50 }); check(std::abs(p.splits[0]->get() - 1500 / bands::closest) < 3, "it stops at the next one"); *p.splits[0] = 150;
    }
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        const auto shot = [&](const char* file, int w = 780, int h = 460) { std::unique_ptr<AudioProcessorEditor> w1(p.createEditor()); w1->setSize(w, h); for (int i = 0; i < 20; ++i) { play(p, .05); for (auto* c : w1->getChildren()) if (auto* v = dynamic_cast<BandView*>(c)) v->tick(); } picture(*w1, folder.getChildFile(file)); };
        shot("four.png"); *p.band[1].mute = true; *p.band[2].level = -9; *p.splits[1] = 300; *p.splits[2] = 450; shot("small.png", 620, 380); *p.band[1].mute = false; *p.splits[1] = 1500; *p.count = 1; *p.band[2].solo = true; shot("large.png", 1400, 800); *p.count = 0; *p.connected = false; shot("two.png");
    }
    std::cout << "Plugin smoke test passed\n";
}
