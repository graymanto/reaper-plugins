// Runs the plugin outside REAPER: audio, MIDI, saved state, the editor's mouse work, and pictures.
#include "../Source/Editor.h"
#include "../Source/State.h"
#include <iostream>
using namespace juce;
static void check(bool ok, const char* what) { if (!ok) { std::cerr << "Failed: " << what << '\n'; std::exit(1); } }
static bool near(double a, double b, double by = 1e-3) { return std::abs(a - b) <= by; }
static void picture(Component& c, const File& file) { const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2); file.deleteFile(); FileOutputStream out(file); check(PNGImageFormat().writeImageToStream(image, out), "write picture"); }
struct Song final : AudioPlayHead {
    double beats = 0; bool playing = true;
    Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setPpqPosition(beats); p.setBpm(120); p.setIsPlaying(playing); p.setTimeSignature(TimeSignature { 4, 4 }); return p; }
};
static Song song;
static void play(HubProcessor& p, double seconds, MidiBuffer first = {}, float loud = 0) {
    for (int b = 0, n = jmax(1, roundToInt(seconds * 48000 / 480)); b < n; ++b) {
        AudioBuffer<float> audio(4, 480); audio.clear();
        for (int i = 0; i < 480; ++i) { const auto x = float(loud * std::sin(i * .13) * std::exp(-double((b * 480 + i) % 24000) / 5000)); audio.setSample(0, i, x); audio.setSample(1, i, x); }
        const float before = audio.getSample(0, 100); const int events = first.getNumEvents();
        p.processBlock(audio, first);
        check(audio.getSample(0, 100) == before && first.getNumEvents() == events, "audio and MIDI pass through");
        first.clear();
        if (song.playing) song.beats += .02;
    }
}
static MouseEvent mouse(Component& c, Point<float> at, Point<float> from, bool moved, int clicks = 1, int mods = ModifierKeys::leftButtonModifier) {
    return { Desktop::getInstance().getMainMouseSource(), at, ModifierKeys(mods), MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), from, Time::getCurrentTime(), clicks, moved };
}
static void drag(Component& c, Point<float> from, Point<float> to, int mods = ModifierKeys::leftButtonModifier) { c.mouseDown(mouse(c, from, from, false, 1, mods)); c.mouseDrag(mouse(c, to, from, true, 1, mods)); c.mouseUp(mouse(c, to, from, true, 1, mods)); }
static void click(Component& c, Point<float> at) { c.mouseDown(mouse(c, at, at, false)); c.mouseUp(mouse(c, at, at, false)); }
template <class T> static T& part(Component& c) { for (auto* child : c.getChildren()) if (auto* t = dynamic_cast<T*>(child)) return *t; check(false, "find part"); std::abort(); }
static hub::Route route(int slot, int output, double from, double to) { hub::Route r; r.slot = slot; r.output = output; r.from = from; r.to = to; return r; }

int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    HubProcessor p; p.setPlayHead(&song); p.setRateAndBufferSizeDetails(48000, 480); p.prepareToPlay(48000, 480);
    const auto& params = p.getParameters();
    check(p.getTotalNumInputChannels() == 4 && p.getTotalNumOutputChannels() == 2, "a sidechain beside the main input");
    { auto wide = p.getBusesLayout(); wide.inputBuses.set(0, AudioChannelSet::quadraphonic()); wide.outputBuses.set(0, AudioChannelSet::quadraphonic()); check(!p.checkBusesLayoutSupported(wide), "stays stereo, so the sidechain keeps its pins"); }
    check(params[0]->getName(50) == "Output 1" && params[hub::instanceParameter]->getCurrentValueAsText() == p.link.ownTag() && params[hub::onParameter]->getName(50) == "On" && params[hub::sceneParameter]->getName(50) == "Scene"
        && params[hub::firstKnob]->getName(50) == "Knob 1" && params[hub::firstSecond]->getName(50) == "Knob 1 up/down" && params.size() == hub::firstSecond + hub::maxModulators, "parameter order, which projects depend on");

    hub::Hub h; auto& s = h.scenes[0];
    h.targets = { { 0, "{A}", "ReaEQ", "Freq-Band 2", 3, .2 }, { 1, "{A}", "ReaEQ", "Gain-Band 2", 4, .5 }, { 2, "{B}", "ReaVerbate", "Wet", 0, .3 } };
    s.add(hub::Type::knob); s.routes.push_back(route(0, 0, .2, .8));
    p.apply(h, "Test"); check(p.model().targets.size() == 1, "drops targets nothing moves");
    *p.knobs[0] = .5f; play(p, .1); check(near(params[0]->getValue(), .5) && params[1]->getValue() == 0, "a knob moves its output, and only that");
    *p.on = false; play(p, .02); check(near(params[0]->getValue(), .5), "the timer rests it"); *p.on = true;
    { MidiBuffer m; m.addEvent(MidiMessage::noteOn(16, 38, uint8(100)), 0); play(p, .02, m); check(near(p.scene->get(), 3), "a scene from a note"); m.clear(); m.addEvent(MidiMessage::controllerEvent(16, 20, 0), 0); play(p, .02, m); check(near(p.scene->get(), 1), "a scene from a controller"); check(p.lastController() == 20, "for learning"); }

    // Something of everything, saved and loaded
    h.targets = { { 0, "{A}", "ReaEQ", "Freq-Band 2", 3, .2 }, { 1, "{A}", "ReaEQ", "Gain-Band 2", 4, .5 }, { 2, "{B}", "Caf\xc3\xa9 <\"&", "Wet", 0, .3 } };
    s = {}; for (auto t : { hub::Type::shape, hub::Type::shape, hub::Type::random, hub::Type::envelope, hub::Type::follower, hub::Type::note, hub::Type::controller, hub::Type::pad }) s.add(t);
    { auto& q = s.modulators[0].points[1]; q.y = q.handle1Y = q.handle2Y = .8; } s.modulators[1].steps = true; s.modulators[1].beats = 2; s.modulators[1].glide = .3; s.modulators[1].name = "Riser"; s.modulators[1].gated = true; s.modulators[1].gate.erase(480, 960); s.modulators[4].follow.floor = -33; s.modulators[6].number = 11; s.modulators[3].release = 900;
    s.routes = { route(0, 0, .2, .7), route(1, 0, .2, .4), route(1, 1, .5, .3), route(7, 2, .3, .9) }; s.routes[3].second = true; { hub::Route r; r.slot = 2; r.into = 0; r.field = hub::Field::rate; r.from = .5; r.to = .75; r.curve = -.4; s.routes.push_back(r); }
    s.name = "Verse"; h.morph = 4; check(h.copyScene(0) == 1, "second scene"); h.scenes[1].name = "Chorus"; h.scenes[1].modulators[0].points = hub::waves()[3].points; h.scenes[1].routes[0].to = .9;
    p.apply(h, "Test"); check(p.model() == h, "everything kept");
    { MemoryBlock data; p.getStateInformation(data); HubProcessor q; q.setStateInformation(data.getData(), int(data.getSize())); auto loaded = q.model(); check(loaded == h, "saved and loaded"); check(near(q.getParameters()[1]->getValue(), .5), "outputs are right before the audio starts"); q.setStateInformation("rubbish", 7); check(q.model() == h, "bad state is ignored");
      auto xml = state::save(h); Random rng(4); for (int n = 0; n < 400; ++n) { XmlElement broken(*xml); // damaged state must never give an unusable model
          for (int k = 0; k < 6; ++k) { XmlElement* e = &broken; while (e->getNumChildElements() > 0 && rng.nextInt(4)) e = e->getChildElement(rng.nextInt(e->getNumChildElements())); if (e->getNumAttributes() > 0) e->setAttribute(e->getAttributeName(rng.nextInt(e->getNumAttributes())), StringArray { "-1", "99999999999", "nan", "", "x", "1e300", "0" }[rng.nextInt(7)]); }
          const auto m = state::load(broken); check(m && !m->scenes.empty(), "damaged state"); for (const auto& x : m->scenes) for (const auto& y : x.modulators) check(hub::isValid(y.points) && !y.levels.empty(), "damaged shapes"); q.preview(*m); play(q, .03); } }
    check(p.listenTo(0, 4, "{B}").isNotEmpty() && p.listenTo(0, 4, {}).isEmpty(), "other tracks need REAPER");

    {
        std::unique_ptr<AudioProcessorEditor> made(p.createEditor()); auto& e = dynamic_cast<HubEditor&>(*made);
        const auto now = [&]() -> const hub::Scene& { return *p.model().scene(p.openScene()); };
        auto& shape = part<ShapeView>(e); auto& rack = part<RackView>(e); auto& bar = part<SceneBar>(e); auto& gates = part<GateView>(e); auto& list = part<RangeList>(e); auto& signal = part<SignalView>(e);
        const auto at = [](Component& c, double x, double y) { return Point<float>(14 + float(x) * float(c.getWidth() - 28), float(c.getHeight()) - 14 - float(y) * float(c.getHeight() - 28)); };
        e.choose(0); e.update(); check(shape.isVisible() && !signal.isVisible(), "a shape opens its editor");
        drag(shape, at(shape, .25, .8), at(shape, .5, .25)); check(near(now().modulators[0].points[1].x, .5, .005) && near(now().modulators[0].points[1].y, .25, .005), "drag a point");
        drag(shape, at(shape, 0, .5), at(shape, 0, .75)); check(near(now().modulators[0].points.front().y, .75, .01) && near(now().modulators[0].points.back().y, .75, .01), "the ends of a loop move together");
        const auto count = now().modulators[0].points.size(); shape.mouseDoubleClick(mouse(shape, at(shape, .9, .95), at(shape, .9, .95), false, 2)); check(now().modulators[0].points.size() == count + 1, "add a point");
        shape.mouseDoubleClick(mouse(shape, at(shape, .9, .95), at(shape, .9, .95), false, 2)); check(now().modulators[0].points.size() == count, "or take it away");
        shape.pencil = true; drag(shape, at(shape, 0, 0), at(shape, 1, 1)); shape.pencil = false; check(now().modulators[0].points.size() == 17 && near(hub::evaluate(now().modulators[0].points, .5), .5, .01), "draw freehand");
        e.choose(1); e.update(); drag(shape, at(shape, .01, .5), at(shape, .99, .5)); for (double v : now().modulators[1].levels) check(near(v, .5, .01), "draw every step in one go");
        e.choose(3); e.update(); check(signal.isVisible(), "an envelope has its own picture"); { const auto o = pictures::outline(now().modulators[3], signal.getLocalBounds().toFloat().reduced(14).withTrimmedBottom(16)); drag(signal, o.top, o.top.translated(60, 0)); } check(now().modulators[3].attack > 50, "drag the attack");
        e.choose(4); e.update(); { const auto y = [&](double db) { return at(signal, .3, (db + 72) / 72); }; drag(signal, y(-33), y(-50)); } check(near(now().modulators[4].follow.floor, -50, .3), "drag the floor");
        e.choose(7); e.update(); drag(signal, at(signal, .5, .5), at(signal, .25, .75)); check(near(p.knobs[7]->get(), .25, .01) && near(p.seconds[7]->get(), .75, .01), "drag the pad");
        e.choose(1); e.update(); { const float w = float(list.getWidth()), left = RangeList::rangeLeft(list.getWidth()), length = w - (w < 500 ? 120 : 136) - left; drag(list, { left + length * .4f, 68 }, { left + length * .6f, 68 }); } check(near(now().routes[1].to, .6, .01) && near(now().routes[0].to, .7), "drag a range, and only that one");
        e.choose(0); const Point<float> spot(float(rack.cardWidth()) - 38, 18); rack.mouseDown(mouse(rack, spot, spot, false)); check(!now().modulators[0].on, "switch one off"); rack.mouseDown(mouse(rack, spot, spot, false));
        e.showGates(true); e.update(); check(gates.isVisible() && !list.isVisible(), "gates take the whole width");
        { const float unit = float(gates.getWidth() - 210) / 16, y = 40 + 10; drag(gates, { 210 + unit * 2.5f, y }, { 210 + unit * 5.5f, y }, ModifierKeys::rightButtonModifier); const auto& g = now().modulators[0]; check(g.gated && !g.gate.contains(480) && !g.gate.contains(1439) && g.gate.contains(479) && g.gate.contains(1440), "right-drag erases");
          drag(gates, { 210 + unit * 3.5f, y }, { 210 + unit * 3.6f, y }); check(g.gate.contains(720) && !g.gate.contains(480) && !g.gate.contains(960), "drag draws one cell"); }
        click(bar, { 100, 10 }); check(p.openScene() == 1, "choose a scene"); click(bar, { 20, 10 }); check(p.openScene() == 0, "and back");
        drag(bar, { 41, float(bar.getHeight()) - 4 }, { 84, float(bar.getHeight()) - 4 }); check(p.scene->get() > 1.3f && p.scene->get() < 1.7f, "slide between two"); p.playScene(1);
        { auto& tiles = part<Tiles>(e); const auto before = now().modulators.size(); const auto one = now().modulators.front().slot; p.apply([&] { auto fewer = p.model(); fewer.scenes[0].remove(one); return fewer; }(), "Test");
          e.showTypes(); check(tiles.isVisible(), "types open"); click(tiles, { 212, 198 }); check(!tiles.isVisible() && now().modulators.size() == before && now().at(one)->type == hub::Type::shape && p.selected == one, "add one from its tile");
          e.showTypes(); click(tiles, { 5, 5 }); check(!tiles.isVisible(), "clicking outside closes them"); }
        { auto& picker = part<Picker>(e); e.showPage(HubEditor::shaping); e.choose(3); e.update(); const auto had = now().routes.size(); // map one modulator to others through the picker
          const auto press = [&](Point<int> spot) { auto* under = picker.getComponentAt(spot); check(under != nullptr, "something to click"); if (auto* b = dynamic_cast<TextButton*>(under)) b->onClick(); else click(*under, under->getLocalPoint(&picker, spot).toFloat()); };
          const auto map = [&] { for (auto* c : picker.getChildren()) if (auto* b = dynamic_cast<TextButton*>(c); b && b->getButtonText().startsWith("Map")) b->onClick(); };
          for (auto* c : list.getChildren()) if (auto* b = dynamic_cast<TextButton*>(c); b && b->getButtonText().contains("Map")) b->onClick();
          check(picker.isVisible() && picker.spotOf(0).x > 0, "the picker opens");
          press(picker.spotOf(0)); press(picker.spotOf(1));
          const auto first = picker.spotOf(0); press(picker.spotOfGroup(1)); check(picker.spotOf(0).x < 0 && picker.spotOf(3).x > 0, "look inside just one modulator");
          press(picker.spotOfGroup(-1)); check(picker.spotOf(0) == first, "and back to everything");
          map(); check(!picker.isVisible() && now().routes.size() == had + 2 && now().routes.back().slot == 3 && now().routes.back().output < 0, "two mapped"); }
        {   // Draw connections
            hub::Hub d; auto& a = d.scenes[0]; d.targets = { { 0, "{A}", "ReaEQ", "Freq", 3, .2 }, { 1, "{B}", "ReaVerb", "Wet", 0, .3 } };
            a.add(hub::Type::shape); a.add(hub::Type::random); a.add(hub::Type::pad); a.add(hub::Type::knob); a.routes = { route(0, 0, .2, .7), route(1, 1, .3, .1) };
            p.apply(d, "Test"); e.showPage(HubEditor::routing); e.update();
            auto& graph = part<RouteView>(e); check(graph.isVisible() && !list.isVisible() && !gates.isVisible(), "routing takes the whole width");
            check(e.nameOf(now().modulators[3]) == "Knob" && [&] { auto two = now(); two.add(hub::Type::knob); return pictures::nameOf(two, two.modulators[4]); }() == "Knob 2", "two of a kind are numbered");
            const auto settle = [&] { graph.settle(); };
            const auto wired = [&](const hub::Route& r) { return std::any_of(now().routes.begin(), now().routes.end(), [&](const auto& o) { return o.sameEnds(r); }); };
            hub::Route r;
            drag(graph, graph.portOf(1).translated(-6, 0), graph.fieldOf(0, hub::Field::depth)); r.slot = 1; r.into = 0; r.field = hub::Field::depth; check(wired(r) && graph.chosenWire() == r.id(), "drop on another modulator's depth"); settle();
            check(graph.portOf(1).x < graph.portOf(0).x, "what it moves goes to its right");
            drag(graph, graph.portOf(2, true), graph.fieldOf(1, hub::Field::rate)); r = {}; r.slot = 2; r.second = true; r.into = 1; r.field = hub::Field::rate; check(wired(r), "from the pad's up and down"); settle();
            drag(graph, graph.portOf(3).translated(-6, 0), graph.socketOf(0).translated(20, 0)); r = route(3, 0, 0, 0); check(wired(r), "onto a parameter that's moved already"); settle();
            { p.selected = 3; const auto id = r.id(); graph.mouseDown(mouse(graph, graph.middleOf(3, id), graph.middleOf(3, id), false)); check(graph.chosenWire() == id && p.selected == 3, "choose a wire"); auto& mode = part<theme::Segments>(graph); check(mode.isVisible(), "add or scale is offered"); mode.mouseDown(mouse(mode, { float(mode.getWidth()) - 5, 5 }, {}, false)); }
            { const auto& x = now().routes.back(); check(x.slot == 3 && x.scales && x.from == 0 && x.to == 1, "scale the others"); }
            { const auto carrier = now().routes[0]; drag(graph, graph.portOf(3).translated(-6, 0), graph.middleOf(0, carrier.id())); hub::Route on = carrier; on.slot = 3; on.through = 0; check(wired(on) && graph.chosenWire() == on.id(), "drop on a wire"); }
            { auto& strip = part<RangeList>(graph); e.update(); check(strip.isVisible(), "the chosen wire has its range below"); const float w = float(strip.getWidth()), left = RangeList::rangeLeft(strip.getWidth()), length = w - (w < 500 ? 120 : 136) - left; drag(strip, { left, 20 }, { left + length * .25f, 20 }); check(near(now().routes.back().from, .25, .01), "and it can be dragged"); }
            { MemoryBlock data; p.getStateInformation(data); HubProcessor q; q.setStateInformation(data.getData(), int(data.getSize())); check(q.model() == p.model(), "connections are saved"); }
            { const auto had = now().routes.size(); drag(graph, graph.portOf(1).translated(-6, 0), graph.portOf(1).translated(-30, 4)); check(now().routes.size() == had, "dropping on itself does nothing"); }
            { const auto had = now().routes.size(); graph.mouseDown(mouse(graph, graph.middleOf(0, now().routes[0].id()).translated(-3, 0), {}, false)); graph.keyPressed(KeyPress(KeyPress::deleteKey)); check(now().routes.size() < had, "remove with a key"); }
            { auto& picker = part<Picker>(e); drag(graph, graph.portOf(0).translated(-6, 0), { float(graph.getWidth()) / 2, 6 }); check(picker.isVisible(), "dropping on nothing opens the list"); picker.keyPressed(KeyPress(KeyPress::escapeKey)); }
            e.showPage(HubEditor::shaping); e.update();
        }
        Component::unfocusAllComponents();
    }
    if (argc > 1) {
        const File folder { String(argv[1]) }; folder.createDirectory();
        // A set that looks like real use
        hub::Hub d; auto& a = d.scenes[0]; a.name = "Verse";
        d.targets = { { 0, "{A}", "Pro-Q 3", "Band 2 Frequency", 3, .3 }, { 1, "{A}", "Pro-Q 3", "Output Level", 4, .7 }, { 2, "{B}", "ValhallaRoom", "Mix", 0, .25 }, { 3, "{C}", "Serum", "Macro 1", 7, 0 } };
        a.add(hub::Type::shape)->name = "Wobble"; { auto* m = a.add(hub::Type::shape); m->steps = true; m->beats = 2; m->gated = true; m->gate.clear(); for (int i : { 0, 3, 6, 8, 11, 14 }) m->gate.paint(i * 240, i * 240 + 240); } a.add(hub::Type::random)->glide = .6; { auto* m = a.add(hub::Type::envelope); m->attack = 60; m->sustain = .4; } a.add(hub::Type::follower); a.add(hub::Type::note);
        a.modulators[0].gate.erase(1920, 2880); a.modulators[0].gated = true;
        a.routes = { route(0, 0, .3, .72), route(0, 3, 0, .6), route(1, 1, .7, .45), route(3, 2, .25, .6), route(4, 0, .3, .1) }; a.routes[1].curve = .5; { hub::Route r; r.slot = 0; r.into = 1; r.field = hub::Field::rate; r.from = .5; r.to = .625; a.routes.push_back(r); }
        d.copyScene(0); d.scenes[1].name = "Chorus"; d.copyScene(0); d.scenes[2].name = "Break"; p.apply(d, "Test"); p.selected = 0;
        MidiBuffer m; m.addEvent(MidiMessage::noteOn(1, 67, uint8(90)), 0); play(p, 5.3, m, .7f);
        const auto shot = [&](const char* file, int slot, const std::function<void(HubEditor&)>& f = {}, int w = 1120, int hh = 720) { p.selected = slot; std::unique_ptr<AudioProcessorEditor> made(p.createEditor()); auto& e = dynamic_cast<HubEditor&>(*made); e.setSize(w, hh); if (f) f(e); e.update(); picture(e, folder.getChildFile(file)); };
        shot("shape.png", 0); shot("steps.png", 1); shot("random.png", 2); shot("envelope.png", 3); shot("follower.png", 4); shot("note.png", 5);
        shot("gates.png", 0, [](auto& e) { e.showGates(true); }); shot("types.png", 0, [](auto& e) { e.showTypes(); }); shot("waves.png", 0, [](auto& e) { e.showWaves(); }); shot("small.png", 0, {}, 960, 620); shot("large.png", 1, {}, 1600, 1000);
        { auto x = d; auto& y = x.scenes[0]; y.join(2, false, 0, hub::Field::depth); y.join(0, false, 1, hub::Field::phase); y.ride(5, false, y.routes[3]); y.routes.push_back(route(4, 1, 0, 1)); y.routes.back().scales = true; p.apply(x, "Test"); play(p, .5);
          shot("routing.png", 0, [](auto& e) { e.showPage(HubEditor::routing); }); shot("routing_small.png", 0, [](auto& e) { e.showPage(HubEditor::routing); }, 960, 620);
          shot("routing_wire.png", 5, [&p](auto& e) { e.showPage(HubEditor::routing); e.update(); auto& v = part<RouteView>(e); const auto q = v.middleOf(5, p.model().scenes[0].routes[p.model().scenes[0].routes.size() - 2].id()); click(v, q); });
          shot("routing_drag.png", 4, [](auto& e) { e.showPage(HubEditor::routing); e.update(); auto& v = part<RouteView>(e); const auto start = v.portOf(4).translated(-5, 0), b = v.fieldOf(0, hub::Field::depth); v.mouseDown(mouse(v, start, start, false)); v.mouseDrag(mouse(v, b, start, true)); });
          shot("list.png", 4); shot("picker.png", 3, [](auto& e) { static_cast<Workbench&>(static_cast<HubEditor&>(e)).pickFor(3, false, {}); });
          { hub::Hub many; auto& z = many.scenes[0]; for (int i = 0; i < 8; ++i) z.add(hub::Type::shape); for (int i = 0; i < 7; ++i) z.join(i, false, i + 1, hub::Field::rate); z.join(7, false, 0, hub::Field::rate); many.targets = { { 0, "{A}", "Pro-Q 3", "Band 2 Frequency", 3, .3 } }; z.routes.push_back(route(7, 0, .3, .7)); z.routes.push_back(route(2, 0, .3, .7)); p.apply(many, "Test"); shot("routing_chain.png", 0, [](auto& e) { e.showPage(HubEditor::routing); }); } }
        { hub::Hub q; q.scenes[0].add(hub::Type::pad); q.scenes[0].add(hub::Type::knob); q.scenes[0].add(hub::Type::controller); p.apply(q, "Test"); play(p, .1); shot("pad.png", 0); shot("knob.png", 1); shot("controller.png", 2); }
        HubProcessor fresh; std::unique_ptr<AudioProcessorEditor> e(fresh.createEditor()); dynamic_cast<HubEditor&>(*e).update(); picture(*e, folder.getChildFile("new.png"));
    }
    std::cout << "Plugin smoke test passed\n";
}
