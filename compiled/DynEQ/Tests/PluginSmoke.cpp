// Runs the plugin outside REAPER: audio, saved state, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static void picture(Component& c, const File& file) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2);
    file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture");
}
// A chord with some noise on the track, and a pulsing voice-like tone on the first sidechain
static void play(DynEqProcessor& p, int blocks, float own = .5f, float other = .5f, DynEqEditor* e = nullptr) {
    static int64 at = 0; static Random rng(3); static float pink = 0;
    for (int b = 0; b < blocks; ++b) {
        AudioBuffer<float> audio(10, 1600); MidiBuffer midi; audio.clear();
        for (int i = 0; i < 1600; ++i, ++at) {
            const double t = double(at) / 48000; double x = 0, y = 0;
            for (double f : { 110., 220., 277., 330., 440., 880., 1320., 2640. }) x += std::sin(2 * MathConstants<double>::pi * f * t) * 18 / (f + 80);
            pink = pink * .97f + (rng.nextFloat() - .5f) * .12f;
            for (int h = 1; h < 16; ++h) y += std::sin(2 * MathConstants<double>::pi * 196 * h * t) * (h * 196 > 700 && h * 196 < 3300 ? .16 : .06);
            y *= .5 + .5 * std::sin(t * 7);
            const float l = own * float(x) * .8f + own * pink, s = other * float(y);
            audio.setSample(0, i, l); audio.setSample(1, i, l); audio.setSample(2, i, s); audio.setSample(3, i, s);
        }
        p.processBlock(audio, midi);
        if (e) e->update();
    }
}
static MouseEvent mouse(Component& c, Point<float> at, Point<float> from, bool moved, int clicks = 1) {
    return { Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), from, Time::getCurrentTime(), clicks, moved };
}
static void drag(Component& c, Point<float> from, Point<float> to) { c.mouseDown(mouse(c, from, from, false)); c.mouseDrag(mouse(c, to, from, true)); c.mouseUp(mouse(c, to, from, true)); }
template <class T> static T& part(Component& c) { for (auto* child : c.getChildren()) if (auto* t = dynamic_cast<T*>(child)) return *t; check(false, "find part"); std::abort(); }

int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    DynEqProcessor p; p.setRateAndBufferSizeDetails(48000, 1600); p.prepareToPlay(48000, 1600);
    check(p.getTotalNumInputChannels() == 10 && p.getTotalNumOutputChannels() == 2, "four other tracks beside the main input");
    auto params = p.getParameters();
    check(params.size() == 4 + 8 * 15 && params[0]->getName(50) == "On" && params[2]->getName(50) == "Look-ahead" && params[3]->getName(50) == "Instance" && params[3]->getCurrentValueAsText() == p.link.ownTag()
        && params[4]->getName(50) == "1 State" && params[6]->getName(50) == "1 Frequency" && params[19]->getName(50) == "2 State" && params[123]->getName(50) == "8 Link group", "parameter order, which projects depend on");
    check(p.bands[0].freq->getCurrentValueAsText() == "1.00 kHz" && std::abs(static_cast<AudioProcessorParameter*>(p.bands[0].freq)->getValueForText("250 Hz") - p.bands[0].freq->convertTo0to1(250)) < 1e-4f && std::abs(p.bands[0].freq->convertTo0to1(632.4555f) - .5f) < 1e-3f, "frequencies");
    { // Nothing changes without bands
        AudioBuffer<float> audio(10, 512); Random r(1); for (int c = 0; c < 10; ++c) for (int i = 0; i < 512; ++i) audio.setSample(c, i, r.nextFloat() - .5f);
        AudioBuffer<float> copy; copy.makeCopyOf(audio); MidiBuffer m; p.processBlock(audio, m); bool same = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) same = same && audio.getSample(c, i) == copy.getSample(c, i); check(same, "passes through"); }
    *p.lookAhead = 2; p.prepareToPlay(48000, 1600); check(p.getLatencySamples() == 240, "latency"); *p.lookAhead = 0; p.prepareToPlay(48000, 1600);
    eq::Band b; b.on = true; b.type = eq::Type::highShelf; b.freq = 4000; b.gain = -3; b.q = 2; b.slope = 0; b.range = 7; b.threshold = -41; b.ratio = 3; b.attack = 22; b.release = 333; b.below = true; b.source = 3; b.wide = true;
    check(p.add(b) == 0 && p.selected == 0, "add");
    const auto near = [](const eq::Band& x, const eq::Band& y) { const auto c = [](double u, double v) { return std::abs(u - v) < .01 * std::max(1.0, std::abs(v)); }; return x.on == y.on && x.type == y.type && x.slope == y.slope && x.below == y.below && x.source == y.source && x.wide == y.wide && c(x.freq, y.freq) && c(x.gain, y.gain) && c(x.q, y.q) && c(x.range, y.range) && c(x.threshold, y.threshold) && c(x.ratio, y.ratio) && c(x.attack, y.attack) && c(x.release, y.release); };
    check(near(p.band(0), b), "written");
    *p.output = -4; p.spread = 24;
    MemoryBlock state; p.getStateInformation(state); DynEqProcessor q; q.setStateInformation(state.getData(), int(state.getSize()));
    check(near(q.band(0), b) && !q.bands[1].used() && q.selected == 0 && q.spread == 24 && std::abs(q.output->get() + 4) < .01f, "saved and loaded");
    q.setStateInformation("rubbish", 7); check(near(q.band(0), b), "bad state is ignored");
    check(q.hear(0, "{B}").isNotEmpty() && q.bands[0].hears->getIndex() == 3 && q.hear(0, {}).isEmpty() && q.bands[0].hears->getIndex() == 0, "other tracks need REAPER");
    for (int n = 1; n < 8; ++n) check(q.add(b) == n, "eight bands"); check(q.add(b) == -1, "and no more"); q.remove(3); check(!q.bands[3].used() && q.freeBand() == 3, "removed");
    p.remove(0); *p.output = 0; p.spread = 12; check(p.selected == -1 && p.freeBand() == 0, "empty again");

    { // Groups: joining takes the others' frequency, and then they move together
        DynEqProcessor one, two; eq::Band x; x.on = true; x.freq = 300; x.q = 2; one.add(x); x.freq = 5000; two.add(x); two.add(x);
        const auto wait = [&] { for (int n = 0; n < 2; ++n) { one.follow(); two.follow(); } };
        *one.bands[0].group = 4; wait(); *two.bands[1].group = 4; wait(); check(std::abs(two.bands[1].freq->get() - 300) < 1 && std::abs(two.bands[0].freq->get() - 5000) < 5 && std::abs(one.bands[0].freq->get() - 300) < 1, "joining a group");
        *two.bands[1].freq = 700; wait(); check(std::abs(one.bands[0].freq->get() - 700) < 1, "a group moves together"); *one.bands[0].q = 5; wait(); check(std::abs(two.bands[1].q->get() - 5) < .01f && std::abs(two.bands[0].q->get() - 2) < .01f, "either way"); }

    std::unique_ptr<AudioProcessorEditor> made(p.createEditor()); auto& e = dynamic_cast<DynEqEditor&>(*made);
    auto& graph = part<Graph>(e);
    const auto twice = [&](Point<float> at) { graph.mouseDown(mouse(graph, at, at, false)); graph.mouseUp(mouse(graph, at, at, false)); graph.mouseDoubleClick(mouse(graph, at, at, false, 2)); };
    play(p, 40, .5f, .5f, &e);
    twice({ 420, 260 }); check(p.bands[0].isOn() && p.selected == 0 && p.band(0).freq > 200 && p.band(0).freq < 500 && p.band(0).gain < 0, "double-click adds a band where you click");
    check(graph.spotOf(0).getDistanceFrom({ 420, 260 }) < 2, "and it's there");
    drag(graph, graph.spotOf(0), graph.spotOf(0).translated(-60, -90)); const auto was = p.band(0); check(was.gain > 1 && was.freq < 250 && was.range == 0, "drag it");
    play(p, 20, .5f, .5f, &e); drag(graph, graph.rangeSpotOf(0), graph.rangeSpotOf(0).translated(0, 100)); play(p, 30, .5f, .5f, &e);
    check(p.band(0).range < -4 && p.band(0).gain == was.gain && p.band(0).threshold != -30 && p.moved(0) < -.5f, "pull the ring, and sound moves it");
    twice(graph.spotOf(0)); check(p.bands[0].used() && !p.bands[0].isOn(), "double-click switches it off"); twice(graph.spotOf(0)); check(p.bands[0].isOn(), "and on");
    MouseWheelDetails w {}; w.deltaY = .4f; const double q0 = p.band(0).q; graph.mouseWheelMove(mouse(graph, graph.spotOf(0), graph.spotOf(0), false), w); check(p.band(0).q > q0 * 1.2, "scroll for its width");
    twice({ 12, 150 }); check(p.band(1).type == eq::Type::lowCut, "a cut at the edge");
    check(e.keyPressed(KeyPress(KeyPress::backspaceKey)) && !p.bands[1].used() && p.bands[0].used(), "delete");
    p.listen(0); play(p, 4); e.update();
    const File folder { String(argc > 1 ? argv[1] : "") };
    const auto shot = [&](const char* file) { if (argc > 1) { folder.createDirectory(); picture(e, folder.getChildFile(file)); } };
    p.listen(-1); p.remove(0); e.update(); play(p, 30, .5f, 0, &e); shot("empty.png");
    e.makeRoom(0, "Vocal"); play(p, 60, .5f, 0, &e); check(p.freeBand() == 0, "it waits for both"); play(p, 120, .5f, .5f, &e); shot("listening.png"); play(p, 160, .5f, .5f, &e);
    check(p.bands[0].used() && p.band(0).source == 1 && p.band(0).range < 0, "makes room"); for (int n = 0; n < 8; ++n) check(!p.bands[size_t(n)].used() || p.band(n).freq < 3600, "only where the other one sounds"); play(p, 20, .5f, .5f, &e); shot("room.png");
    double most = 0; for (int i = 0; i < 40; ++i) { play(p, 1, .5f, .5f, &e); most = std::min(most, double(p.moved(0))); } check(most < -1.5, "it dips while the other sounds"); play(p, 60, .5f, 0, &e); check(p.moved(0) > -.2f, "and not when it stops");
    { eq::Band c; c.on = true; c.type = eq::Type::lowCut; c.freq = 45; p.add(c); c = {}; c.on = true; c.type = eq::Type::highShelf; c.freq = 7000; c.gain = 4; c.range = -5; c.threshold = -48; p.add(c); c = {}; c.on = true; c.freq = 300; c.gain = 5; c.range = -7; c.threshold = -30; c.q = 2; p.add(c); }
    e.update(); play(p, 30, .5f, .5f, &e); shot("main.png"); e.setSize(820, 540); play(p, 2, .5f, .5f, &e); shot("small.png"); e.setSize(1500, 950); play(p, 2, .5f, .5f, &e); shot("large.png"); e.setSize(1020, 660);
    for (int n = 0; n < 8; ++n) if (p.bands[size_t(n)].used() && p.band(n).cuts()) p.selected = n; e.update(); shot("cut.png");
    std::cout << "Plugin smoke test passed\n";
}
