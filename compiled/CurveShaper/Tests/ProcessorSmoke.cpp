// Runs the plugin outside REAPER: audio, triggers, saved state, drawing, and pictures of the editor.
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static void picture(Component& c, const File& file) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2);
    file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture");
}
struct Head final : AudioPlayHead { double ppq = 0, bpm = 120; bool playing = true; Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setPpqPosition(ppq); p.setBpm(bpm); p.setIsPlaying(playing); return p; } };
template <class P, class V> static void set(P* p, V v) { *p = v; }
static cs::Curve level(double y) { cs::Curve c; c.points[0].y = c.points[1].y = y; return c; }
static cs::Curve preset(const char* name) { for (const auto& p : cs::presets()) if (String(p.name) == name) return cs::curveOf(p); check(false, name); return {}; }
static AudioBuffer<float> block(CurveProcessor& p, int samples, const MidiBuffer& notes = {}, float side = 0) {
    AudioBuffer<float> b(4, samples); for (int i = 0; i < samples; ++i) { b.setSample(0, i, 1); b.setSample(1, i, 1); b.setSample(2, i, side); b.setSample(3, i, side); }
    MidiBuffer m(notes); p.processBlock(b, m); return b;
}
static bool near(float a, double b, double by = 1e-3) { return std::abs(double(a) - b) < by; }
static MouseEvent mouse(Component& c, Point<float> at, Point<float> from, bool moved, int clicks = 1, int mods = 0) {
    return { Desktop::getInstance().getMainMouseSource(), at, ModifierKeys(ModifierKeys::leftButtonModifier | mods), MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), from, Time::getCurrentTime(), clicks, moved };
}
static void drag(Component& c, Point<float> from, Point<float> to, int mods = 0) { c.mouseDown(mouse(c, from, from, false, 1, mods)); c.mouseDrag(mouse(c, to, from, true, 1, mods)); c.mouseUp(mouse(c, to, from, true, 1, mods)); }
template <class T> static T& part(Component& c) { for (auto* child : c.getChildren()) if (auto* t = dynamic_cast<T*>(child)) return *t; check(false, "find part"); std::abort(); }

static void sound() {
    CurveProcessor p; Head head; p.setPlayHead(&head); p.setRateAndBufferSizeDetails(1000, 64); p.prepareToPlay(1000, 64);
    check(p.getTotalNumInputChannels() == 4 && p.getTotalNumOutputChannels() == 2, "a sidechain beside the main input");
    auto &a = p.lanes[0], &b = p.lanes[1];
    for (auto& l : p.lanes) set(l.smooth, 0.f);
    p.preview(0, level(0)); head.playing = true;
    check(block(p, 64).getSample(0, 20) == 1, "parameters only: the sound is left alone");
    set(a.mode, 1); check(near(block(p, 64).getSample(0, 20), 0), "volume"); check(p.waveformPeak(8) == 1, "waveform from before the volume");
    p.preview(0, level(.5)); p.preview(1, level(.5)); set(b.mode, 1); check(near(block(p, 64).getSample(1, 20), .25), "two curves multiply"); set(b.mode, 0);
    // In time with the song: a ramp over one beat, 500 samples long at 120 bpm.
    p.preview(0, preset("Ramp up")); set(a.beats, 4); head.ppq = 8.5; { const auto s = block(p, 64); check(near(s.getSample(0, 0), .5) && near(s.getSample(0, 50), .6), "in step with the song"); }
    set(a.feel, 1); head.ppq = 1. / 3; check(near(block(p, 64).getSample(0, 0), .5), "triplet"); set(a.feel, 2); head.ppq = .75; check(near(block(p, 64).getSample(0, 0), .5), "dotted"); set(a.feel, 0);
    head.playing = false; check(block(p, 64).getSample(0, 63) == 1, "at the top while stopped");
    // A note starts it, on its own sample, and the tempo sets how long it takes.
    set(a.trigger, int(CurveProcessor::midiNote)); set(a.playback, 1);
    check(block(p, 64).getSample(0, 5) == 1, "waits for a note");
    MidiBuffer on; on.addEvent(MidiMessage::noteOn(1, 42, uint8(100)), 10);
    { const auto s = block(p, 64, on); check(s.getSample(0, 9) == 1 && near(s.getSample(0, 10), 0) && near(s.getSample(0, 60), .1), "starts at the note, in tempo"); }
    head.bpm = 60; { const auto s = block(p, 64, on); check(near(s.getSample(0, 60), .05), "and follows the tempo"); } head.bpm = 120;
    set(a.timing, 0); set(a.rate, 4.f); check(near(block(p, 64, on).getSample(0, 60), .2), "or runs at its rate"); set(a.timing, 1);
    for (int i = 0; i < 20; ++i) block(p, 64); check(block(p, 64).getSample(0, 30) == 1, "stays at the end");
    set(a.note, 43 + 1); check(block(p, 64, on).getSample(0, 30) == 1, "not that note"); set(a.note, 42 + 1); check(near(block(p, 64, on).getSample(0, 10), 0), "that note"); check(p.lastNote == 42, "last note");
    check(a.note->getCurrentValueAsText() == "F#2", "note names");
    set(a.trigger, int(CurveProcessor::midiCC)); set(a.cc, 74); MidiBuffer cc; cc.addEvent(MidiMessage::controllerEvent(1, 74, 127), 20); { const auto s = block(p, 64, cc); check(s.getSample(0, 19) == 1 && near(s.getSample(0, 20), 0), "a controller"); }
    set(a.trigger, int(CurveProcessor::sidechain)); set(a.threshold, .5f); check(block(p, 64, {}, .4f).getSample(0, 9) == 1 && near(block(p, 64, {}, .6f).getSample(0, 0), 0), "a sound"); check(p.sideLevel >= .6f, "its level");
    { const auto s = block(p, 64, {}, .6f); check(near(s.getSample(0, 0), .128), "once until it's quiet again"); }
    // The picture of the sound that starts it: a hit of 100 samples, under a curve that lasts 500.
    for (int playback : { 0, 1 }) {
        set(a.playback, playback); head.playing = true; p.prepareToPlay(1000, 64);
        const auto hit = [&](int from, int to) { for (int n = from; n < to; ++n) block(p, 50, {}, n % 40 < 2 ? .8f : 0); };
        hit(0, 30); check(near(p.sidePeak(10), .8) && near(p.sidePeak(90), .8) && p.sidePeak(160) < .01f && p.sidePeak(500) < .001f, "the sound that starts it, kept through repeats");
        check(a.active == (playback == 0), "once is over at the end"); hit(40, 42); check(a.active, "running"); head.playing = false; block(p, 50); check(!a.active && a.value == 1, "stops with the song");
    }
    // Targets
    set(a.trigger, 0); set(a.mode, 0); head.playing = true; head.ppq = .5;
    cs::Target t; t.output = 2; t.curve = 1; t.guid = "{A}"; t.fx = "ReaEQ"; t.name = "Freq"; t.param = 1; t.from = .2; t.to = .8;
    cs::Target u = t; u.output = 5; u.curve = 0; u.param = 2; u.from = 1; u.to = 0;
    p.preview(0, level(.25)); p.apply({ t, u }, "Test"); block(p, 64);
    const auto params = p.getParameters(); const int firstOutput = params.size() - 1 - cs::maxTargets;
    check(near(params[firstOutput + 2]->getValue(), .5) && near(params[firstOutput + 5]->getValue(), .75), "each curve moves its own targets"); check(params[firstOutput]->getValue() == 0, "an unused output stays put");
}
static void state() {
    CurveProcessor p; const auto params = p.getParameters();
    const char* first[] { "trigger", "playback", "beats", "rate", "depth", "offset", "phase", "smooth", "threshold", "cc", "mode", "publish", "modout", "timing", "feel", "note", "c2_trigger" };
    for (int i = 0; i < int(std::size(first)); ++i) check(dynamic_cast<AudioProcessorParameterWithID*>(params[i])->paramID == first[i], "parameter order, which projects depend on");
    check(p.lanes[0].offset->getCurrentValueAsText() == "0%" && p.lanes[0].depth->getCurrentValueAsText() == "100%", "percentages");
    check(params[12]->getName(50) == "Modulation Output" && params[params.size() - 1]->getName(50) == "Instance" && params[params.size() - 1]->getCurrentValueAsText() == p.link.ownTag() && params[params.size() - 17]->getName(50) == "Output 1", "outputs");
    // As the first version saved it
    const auto old = parseXML(R"(<CurveShaperState><PARAM id="beats" value="4.0"/><PARAM id="cc" value="20.0"/><PARAM id="depth" value="80.0"/><PARAM id="mode" value="1.0"/><PARAM id="offset" value="-10.0"/><PARAM id="phase" value="90.0"/><PARAM id="playback" value="2.0"/><PARAM id="publish" value="0.0"/><PARAM id="rate" value="3.5"/><PARAM id="smooth" value="12.0"/><PARAM id="threshold" value="0.4000000059604645"/><PARAM id="trigger" value="2.0"/>
        <Curve version="2"><Point x="0.0" y="0.25" tension="0.5" shape="1" handle1X="0.33" handle2X="0.66" handle1Y="1.0" handle2Y="1.0"/><Point x="0.4" y="0.9" tension="0.0" shape="4" handle1X="0.1" handle2X="0.8" handle1Y="0.6" handle2Y="0.4"/><Point x="1.0" y="0.0" tension="0.0" shape="1" handle1X="0.33" handle2X="0.66" handle1Y="1.0" handle2Y="1.0"/></Curve>
        <ReaperMapping track="{T}" fx="{F}" parameter="index:3" name="Test cutoff" rangeStart="0.8" rangeEnd="0.2"/></CurveShaperState>)");
    check(old != nullptr, "old state"); MemoryBlock data; AudioProcessor::copyXmlToBinary(*old, data);
    p.setStateInformation(data.getData(), int(data.getSize()));
    auto& l = p.lanes[0]; const auto c = l.shape.read();
    check(l.trigger->getIndex() == 2 && l.playback->getIndex() == 2 && l.beats->getIndex() == 4 && near(l.rate->get(), 3.5, .01) && near(l.depth->get(), 80, .1) && near(l.offset->get(), -10, .1) && near(l.phase->get(), 90, .1) && near(l.smooth->get(), 12, .1) && near(l.threshold->get(), .4) && l.cc->get() == 20 && l.volume(), "old settings");
    check(l.timing->getIndex() == 0 && l.note->get() == 0 && l.feel->getIndex() == 0, "old triggers still run at their rate, for any note");
    check(c.count == 3 && c.points[0].tension == .5 && c.points[1].shape == cs::Shape::bezier && c.points[1].handle2X == .8 && c.points[2].y == 0, "old curve");
    check(p.targets().size() == 1 && p.targets()[0].distant() && p.targets()[0].name == "Test cutoff" && p.targets()[0].ident == "index:3" && p.targets()[0].from == .8 && p.targets()[0].to == .2 && p.targets()[0].curve == 0, "old target");
    // And as it is now
    set(p.lanes[3].depth, 33.f); set(p.lanes[2].note, 61); set(l.timing, 1); p.preview(3, preset("Stairs")); p.preview(1, preset("Gate")); p.view.grid = 12; p.view.snap = false; p.shown = 2;
    cs::Target t; t.output = 7; t.curve = 3; t.guid = "{A}"; t.fx = "Caf\xc3\xa9 <\"&"; t.name = "Mix"; t.param = 4; t.from = .1; t.to = .9; t.bend = -.5; auto all = p.targets(); all.push_back(t); p.apply(all, "Test");
    MemoryBlock saved; p.getStateInformation(saved); CurveProcessor q; q.setStateInformation(saved.getData(), int(saved.getSize()));
    check(q.targets() == all, "targets, saved and loaded"); for (int n = 0; n < cs::curveCount; ++n) check(q.lanes[size_t(n)].shape.read() == p.lanes[size_t(n)].shape.read(), "curves, saved and loaded");
    check(near(q.lanes[3].depth->get(), 33, .1) && q.lanes[2].note->get() == 61 && q.lanes[0].timing->getIndex() == 1 && q.lanes[1].timing->getIndex() == 1 && q.view.grid == 12 && !q.view.snap && q.shown == 2, "settings, saved and loaded");
    check(near(q.getParameters()[q.getParameters().size() - 17 + 7]->getValue(), .9), "outputs are right before the audio starts");
    q.setStateInformation("rubbish", 7); check(q.targets() == all, "bad state is ignored");
    old->getChildByName("Curve")->getChildByName("Point")->setAttribute("y", 7); data.reset(); AudioProcessor::copyXmlToBinary(*old, data); q.setStateInformation(data.getData(), int(data.getSize())); check(q.targets() == all && near(q.lanes[3].depth->get(), 33, .1), "a damaged curve changes nothing");
    CurveProcessor fresh; check(fresh.lanes[0].timing->getIndex() == 1, "a new one starts in tempo"); check(fresh.listenTo("{B}").isNotEmpty() && fresh.listenTo({}).isEmpty(), "other tracks need REAPER");
}
static void drawing() {
    CurveProcessor p; std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); auto& g = part<Graph>(*e); check(e->getWidth() == 980, "editor");
    const auto now = [&] { return p.lanes[0].shape.read(); };
    g.mouseDoubleClick(mouse(g, g.pixel(.26, .24), g.pixel(.26, .24), false, 2)); check(now().count == 3 && now().points[1].x == .25 && now().points[1].y == .25, "add a point, on the grid"); g.tick();
    drag(g, g.pixel(.25, .25), g.pixel(.5, .1)); check(now().points[1].x == .5 && near(float(now().points[1].y), .1, .01), "move it"); g.tick();
    drag(g, g.pixel(.5, .1), g.pixel(.53, .3), ModifierKeys::altModifier); check(near(float(now().points[1].x), .53, .002) && near(float(now().points[1].y), .3, .01), "Alt leaves the grid"); g.tick();
    const double mid = now().evaluate(.25); drag(g, g.pixel(.25, mid), g.pixel(.25, mid - .2)); check(now().evaluate(.25) < mid - .05, "bend it down"); g.tick();
    drag(g, g.pixel(.1, .05), g.pixel(.9, .5)); check(now().count == 3, "a box changes nothing"); drag(g, g.pixel(.53, .3), g.pixel(.5, .5)); check(now().points[1].x == .5, "move what's in it"); g.tick();
    g.keyPressed(KeyPress(KeyPress::deleteKey)); check(now().count == 2, "remove it"); g.tick();
    g.use(Graph::Tool::draw); drag(g, g.pixel(.25, .1), g.pixel(.75, .9)); check(near(float(now().evaluate(.5)), .5, .02) && now().valid(), "draw"); g.tick();
    g.use(Graph::Tool::line); drag(g, g.pixel(0, 0), g.pixel(1, 1)); check(now().count == 2 && near(float(now().evaluate(.3)), .3), "line"); g.use(Graph::Tool::edit); g.tick();
    MouseWheelDetails w {}; w.deltaY = .5f; g.mouseWheelMove(mouse(g, g.pixel(.5, .5), {}, false), w); const float wide = g.pixel(1, 0).x - g.pixel(0, 0).x; check(wide > g.plot().getWidth() * 1.4f && near(g.pixel(.5, 0).x, g.plot().getCentreX(), 1), "zoom in where the mouse is");
    g.mouseDoubleClick(mouse(g, { 20, 20 }, { 20, 20 }, false, 2)); check(near(g.pixel(1, 0).x, g.plot().getRight(), .1), "and back");
    MemoryBlock before; p.getStateInformation(before); auto& volume = part<theme::Switch>(*e);
    const auto settle = [] { for (int i = 0; i < 4; ++i) { Thread::sleep(40); Timer::callPendingTimersSynchronously(); } };
    set(p.lanes[0].mode, 1); settle(); check(volume.getToggleState(), "the switch follows its parameter");
    p.setStateInformation(before.getData(), int(before.getSize())); settle(); check(!volume.getToggleState() && !p.lanes[0].volume(), "and an undo");
    auto& tabs = part<LaneTabs>(*e); tabs.mouseDown(mouse(tabs, { float(tabs.getWidth()) - 30, 20 }, {}, false)); check(p.shown == 3, "choose a curve"); g.replace(preset("Sine"), "Test"); check(p.lanes[3].shape.read() == preset("Sine") && now().count == 2, "and draw on that one");
}
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    sound(); state(); drawing();
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        CurveProcessor p; Head head; p.setPlayHead(&head); p.setRateAndBufferSizeDetails(48000, 512); p.prepareToPlay(48000, 512);
        const auto shot = [&](const char* file, int w = 980, int h = 720) { std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); e->setSize(w, h); picture(*e, folder.getChildFile(file)); };
        shot("new.png");
        cs::Curve c = level(.05); c.points[0].tension = .3f; for (auto [x, y] : { std::pair { .125, .96 }, { .375, .35 }, { .5, .83 }, { .625, .83 }, { .6875, .14 }, { .8125, .95 } }) cs::add(c, x, y);
        cs::setShape(c, 4, cs::Shape::smooth); cs::setShape(c, 2, cs::Shape::bezier); p.preview(0, c); p.preview(1, preset("Pump")); p.preview(2, preset("Sine"));
        set(p.lanes[1].mode, 1); set(p.lanes[1].trigger, int(CurveProcessor::sidechain)); set(p.lanes[1].beats, 4); set(p.lanes[1].playback, 1); set(p.lanes[2].trigger, 1); set(p.lanes[2].timing, 0); set(p.lanes[2].rate, .3f);
        cs::Targets all; for (auto [curve, fx, name, from, to] : { std::tuple { 0, "ReaEQ", "Freq-Low Pass 5", .25, .8 }, std::tuple { 0, "ValhallaDelay", "Mix", 0., .4 }, std::tuple { 2, "ReaVerbate", "Room size", .7, .3 } }) { cs::Target t; t.output = int(all.size()); t.curve = curve; t.guid = "{A}"; t.fx = fx; t.name = name; t.param = 1 + t.output; t.from = from; t.to = to; all.push_back(t); }
        p.apply(all, "Test"); p.view.waveform = true;
        const auto play = [&] { for (int n = 0; n < 200; ++n) { AudioBuffer<float> b(4, 512); b.clear(); for (int i = 0; i < 512; ++i) { const double t = std::fmod(head.ppq + i / 24000., 1.) / 2; const auto x = float(.8 * std::exp(-t * 9) * std::sin(t * 700)); const auto pad = float(.35 * std::sin(i * .13) * (1 + .4 * std::sin(head.ppq * 5))); const bool own = p.shown != 1; b.setSample(0, i, own ? x : pad); b.setSample(1, i, own ? x : pad); b.setSample(2, i, x); } MidiBuffer m; p.processBlock(b, m); head.ppq += 512 / 24000.; } };
        play(); shot("main.png"); shot("small.png", 800, 580); shot("large.png", 1500, 1000);
        p.shown = 1; play(); shot("sidechain.png"); shot("sidesmall.png", 800, 580); p.shown = 2; play(); shot("free.png"); set(p.lanes[2].trigger, 2); set(p.lanes[2].timing, 1); set(p.lanes[2].note, 43); shot("note.png");
        p.shown = 0; std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); part<ShapeChooser>(*e).open({ 212, 164 }, pictures::colourOf(0)); picture(*e, folder.getChildFile("shapes.png"));
    }
    std::cout << "Plugin smoke test passed\n";
}
