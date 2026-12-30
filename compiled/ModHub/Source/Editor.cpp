#include "Editor.h"
using namespace juce;
using namespace theme;
using hub::Type;

namespace {
String milliseconds(double v) { return v >= 1000 ? String(v / 1000, 2) + " s" : v < .05 ? String("0 ms") : (v < 10 ? String(v, 1) : String(roundToInt(v))) + " ms"; }
String percent(double v) { return String(roundToInt(v * 100)) + "%"; }
String hertz(double v) { return v <= 20.5 || v >= 19900 ? String("Off") : v >= 1000 ? String(v / 1000, 1) + " kHz" : String(roundToInt(v)) + " Hz"; }
String decibels(double v) { return String(roundToInt(v)) + " dB"; }
String note(int n) { return MidiMessage::getMidiNoteName(n, true, true, 4); }
struct Choice { const char* name; seq::Tick ticks; };
constexpr Choice gridChoices[] { { "1/4", 960 }, { "1/8", 480 }, { "1/8 triplet", 320 }, { "1/16", 240 }, { "1/16 triplet", 160 }, { "1/32", 120 } };
constexpr int halfBars[] { 1, 2, 4, 8, 16, 32 }; // gate lengths
// A row's id says which route it is, so it survives edits.
// A button with a small picture of the shape it chooses.
class WaveButton final : public Button {
public:
    WaveButton(hub::Points p, Colour c) : Button("wave"), points(std::move(p)), colour(c), wave(hub::waveOf(points)) { setTooltip("Choose a shape to start from. You can draw on any of them."); }
    void paintButton(Graphics& g, bool over, bool down) override {
        const auto r = getLocalBounds().toFloat().reduced(.5f);
        g.setColour(control.brighter(over || down ? .06f : 0.f)); g.fillRoundedRectangle(r, 5); g.setColour(border); g.drawRoundedRectangle(r, 5, 1);
        g.setColour(colour); g.strokePath(pictures::curve(points, r.withWidth(34).reduced(7, 8)), PathStrokeType(1.6f));
        g.setColour(theme::text); g.setFont(font(13.5f)); g.drawText(wave < 0 ? "Drawn" : hub::waves()[size_t(wave)].name, getLocalBounds().withTrimmedLeft(38).withTrimmedRight(18), Justification::centredLeft);
        const Point<float> c(r.getRight() - 13, r.getCentreY()); Path arrow; arrow.startNewSubPath(c.x - 4, c.y - 2); arrow.lineTo(c.x, c.y + 2); arrow.lineTo(c.x + 4, c.y - 2); g.setColour(muted); g.strokePath(arrow, PathStrokeType(1.5f));
    }
private:
    const hub::Points points; const Colour colour; const int wave;
};
}

HubEditor::HubEditor(HubProcessor& p) : AudioProcessorEditor(p), Workbench(p), powerLink(*p.on, power),
    pages({ "Edit", "Routing", "Gates" }, "Edit the chosen modulator, see what moves what, or draw when each of them gets through", [this](int n) { showPage(n); }),
    list(*this, {}) {
    setLookAndFeel(&look);
    tooltips.setInterceptsMouseClicks(false, false); // one must never swallow a click
    power.setTooltip("Off, everything ModHub moves goes back to rest");
    menu.setTooltip("How scenes change");
    menu.onClick = [this] { showMenu(); };
    rack.onAdd = [this] { showTypes(); };
    rack.onRename = [this](int slot) { if (const auto* m = scene().at(slot)) rename("Rename " + pictures::kindOf(*m), utf8(m->name), [this, slot](const auto& s) { editScene("Rename modulator", true, [&](auto& x) { if (auto* y = x.at(slot)) y->name = s; }); }); };
    scenes.onRename = [this](int number) { rename("Rename scene " + String(number + 1), utf8(plugin.model().scene(number)->name), [this, number](const auto& s) { auto next = plugin.model(); if (auto* x = next.scene(number)) x->name = s; plugin.apply(next, "Rename scene"); changed(); }); };
    int id = 0; for (int n : halfBars) gateLength.addItem(n == 1 ? "1/2 bar" : String(n / 2) + (n == 2 ? " bar" : " bars"), ++id);
    id = 0; for (const auto& c : gridChoices) gateGrid.addItem(c.name, ++id);
    gateLength.setTooltip("How long the gates run before they repeat"); gateGrid.setTooltip("What drawing snaps to");
    gateLength.onChange = [this] {
        const int half = halfBars[size_t(jmax(0, gateLength.getSelectedId() - 1))]; const auto [top, under] = plugin.meter();
        editScene("Gate length", true, [&](auto& s) {
            const auto length = seq::barsToTicks(half, top, under) / 2, old = s.length;
            if (length == old) return;
            if (length > old) for (auto& m : s.modulators) { const auto drawn = m.gate.all(); m.gate.erase(old, length); for (auto from = old; from < length; from += old) for (const auto& b : drawn) if (b.start < old) m.gate.paint(from + b.start, jmin(length, from + jmin(b.end, old))); } // more of the same
            s.length = length; s.numerator = top; s.denominator = under;
        });
    };
    gateGrid.onChange = [this] { editScene("Gate grid", true, [&](auto& s) { s.grid = gridChoices[size_t(jmax(0, gateGrid.getSelectedId() - 1))].ticks; }); };
    gateFade = std::make_unique<NumberBar>("Fade", "Softens the edges of the gates", NumberBar::Value { [this] { return std::sqrt(scene().gateFade / 500); }, [this](double v, bool done) { editScene("Gate fade", done, [&](auto& s) { s.gateFade = v * v * 500; }); }, [this] { return milliseconds(scene().gateFade); }, std::sqrt(10. / 500) });
    for (auto* c : std::initializer_list<Component*> { &power, &scenes, &menu, &rack, &pages, &list }) addAndMakeVisible(c);
    for (auto* c : std::initializer_list<Component*> { &shape, &signal, &routes, &gates, &gateLength, &gateGrid, gateFade.get(), &picker, &tiles }) addChildComponent(c);
    setResizable(true, true);
    setResizeLimits(960, 620, 2200, 1500);
    setSize(1120, 720);
    plugin.link.searchAgain(); plugin.refreshHost();
    update();
    startTimerHz(30);
}
HubEditor::~HubEditor() { stopTimer(); tools.clear(); bars.clear(); setLookAndFeel(nullptr); }

void HubEditor::update() {
    powerLink.sendInitialUpdate(); // an undo doesn't tell it
    if (plugin.revision() != seen || number() != shownNumber) changed();
    if (stale && !isMouseButtonDownAnywhere()) { stale = false; built = signature(); build(); for (auto& c : bars) c->repaint(); }
    if (page == routing) routes.tick();
    if (page == shaping) list.tick();
    repaint(0, 0, getWidth(), 60);
    for (auto* c : std::initializer_list<Component*> { &scenes, &rack, &shape, &signal, &gates }) if (c->isVisible()) c->repaint();
    if (learnController) if (const int heard = plugin.lastController(); heard >= 0 && heard != controllerBefore) { learnController = false; edit("Controller", true, [&](auto& m) { m.number = heard; }); changed(); }
    if (message.isNotEmpty() && Time::getMillisecondCounter() > messageUntil) message.clear();
    if (source) {
        const auto* m = chosen();
        const auto words = message.isNotEmpty() ? message : m && m->sidechain ? "Listening to: " + (plugin.heardFrom().isEmpty() ? String("nothing sent") : plugin.heardFrom()) : String("Listening to: This track");
        if (source->getButtonText() != words) { source->setButtonText(words); source->setColour(TextButton::textColourOffId, message.isNotEmpty() ? warning : theme::text); }
    }
}
// Something in the model or the choice of modulator is different.
void HubEditor::changed() {
    seen = plugin.revision(); shownNumber = number();
    const auto& s = scene();
    if (!s.at(plugin.selected) && !s.modulators.empty()) plugin.selected = s.modulators.front().slot;
    const auto* now = chosen();
    shape.setVisible(page == shaping && now && now->type == Type::shape); signal.setVisible(page == shaping && now && now->type != Type::shape);
    if (signature() != built) stale = true; // rebuilt from the timer, because this may be one of the controls calling
    for (auto& c : bars) c->repaint();
    const auto [top, under] = std::pair { s.numerator, s.denominator };
    int length = 0; for (int n = 0; n < int(std::size(halfBars)); ++n) if (seq::barsToTicks(halfBars[n], top, under) / 2 == s.length) length = n + 1;
    gateLength.setSelectedId(length, dontSendNotification); if (!length) gateLength.setText(String(double(s.length) / 960, 2) + " beats", dontSendNotification);
    int grid = 0; for (int n = 0; n < int(std::size(gridChoices)); ++n) if (gridChoices[n].ticks == s.grid) grid = n + 1;
    gateGrid.setSelectedId(grid, dontSendNotification); gateFade->repaint();
    const auto* m = chosen();
    list.setUsable(m != nullptr);
    list.setWords({ m ? nameOf(*m) + " moves" : String("Moves"), "Where it is when the modulator is at 0%", "Where it is at 100%. Put it on the left to go down.",
        m ? "Nothing yet." : "Add a modulator first.", m ? "Choose Map parameters, or turn on Learn and move a control." : "Then choose what it moves here.",
        "That's in another chain. ModHub only moves the effects beside it.", "This parameter already has automation or modulation, so ModHub is leaving it alone." });
    rack.repaint(); scenes.repaint();
}
void HubEditor::select(int slot) {
    if (plugin.selected != slot) { plugin.selected = slot; learnController = second = false; }
    changed(); rack.showSelected();
}
String HubEditor::signature() const {
    const auto* m = chosen();
    if (!m) return "none" + String(page);
    String s; s << number() << "/" << m->slot << "/" << int(m->type) << "/" << m->channel << "/" << shape.grid << "/" << page << "/";
    for (bool b : { m->steps, m->sync, m->fromNotes, m->once, m->fromSound, m->sidechain, m->follow.rms, learnController, second, shape.pencil }) s << (b ? "1" : "0");
    if (m->type == Type::shape && !m->steps) for (const auto& p : m->points) s << "," << String(p.x, 4) << ":" << String(p.y, 3) << ":" << int(p.shape) << String(p.tension, 2);
    return s;
}
void HubEditor::showPage(int next) {
    page = next; pages.choose(next); list.stopLearning();
    gates.setVisible(page == gating); routes.setVisible(page == routing); list.setVisible(page == shaping);
    if (page == routing) { plugin.refreshHost(); routes.settle(); }
    changed();
}

// ---- Controls ----

void HubEditor::bar(const String& name, const String& tip, NumberBar::Value v) { bars.push_back(std::make_unique<NumberBar>(name, tip, std::move(v))); addAndMakeVisible(*bars.back()); }
void HubEditor::scale(const String& name, const String& tip, double hub::Modulator::* field, double low, double high, double centre, double start, String (*words)(double)) {
    // Bends the scale so that centre is in the middle.
    const double bend = std::log(.5) / std::log((centre - low) / (high - low));
    const auto to = [=](double v) { return std::pow(jlimit(0.0, 1.0, (v - low) / (high - low)), bend); };
    bar(name, tip, { [this, field, to] { const auto* m = chosen(); return m ? to(m->*field) : 0.0; },
        [this, field, name, low, high, bend](double v, bool done) { edit(name, done, [&](auto& m) { m.*field = low + (high - low) * std::pow(v, 1 / bend); }); },
        [this, field, words] { const auto* m = chosen(); return m ? words(m->*field) : String(); }, to(start) });
}
void HubEditor::whole(const String& name, const String& tip, int hub::Modulator::* field, int low, int high, int start, std::function<String(int)> words) {
    bar(name, tip, { [this, field, low, high] { const auto* m = chosen(); return m ? double(m->*field - low) / (high - low) : 0.0; },
        [this, field, name, low, high](double v, bool done) { edit(name, done, [&](auto& m) { m.*field = low + roundToInt(v * (high - low)); if (m.high <= m.low) { if (field == &hub::Modulator::low) m.low = m.high - 1; else m.high = m.low + 1; } }); },
        [this, field, words] { const auto* m = chosen(); return m ? words(m->*field) : String(); }, double(start - low) / (high - low) });
}
void HubEditor::build() {
    const auto* m = chosen();
    const bool editing = m && page == shaping;
    pages.setVisible(m || page != shaping);
    gateLength.setVisible(page == gating); gateGrid.setVisible(page == gating); gateFade->setVisible(page == gating);
    tools.clear(); bars.clear(); source.reset();
    if (!editing) { resized(); return; }

    const auto tool = [this](std::unique_ptr<Component> c, int width) { c->setSize(width, 28); addAndMakeVisible(*c); tools.push_back(std::move(c)); };
    const auto segments = [&](StringArray names, const String& tip, int now, std::function<void(int)> f) { auto s = std::make_unique<Segments>(std::move(names), tip, std::move(f)); s->choose(now); const int w = s->width(); tool(std::move(s), w); };
    const auto button = [&](const String& name, const String& tip, bool lit, int width, std::function<void()> f) { auto b = std::make_unique<TextButton>(name); b->setTooltip(tip); b->setToggleState(lit, dontSendNotification); b->onClick = std::move(f); tool(std::move(b), width); };
    const auto listenTo = [&] {
        source = std::make_unique<TextButton>(); source->setTooltip("The sound to follow. Choose another track and the send is made for you."); source->onClick = [this] { chooseSource(); };
        addAndMakeVisible(*source);
    };
    const auto runs = [&] {
        segments({ "With the song", "Free", "From notes" }, "With the song: locked to the bars, so it always plays the same.\nFree: keeps its own time, even when stopped.\nFrom notes: starts again with each note.",
            m->fromNotes ? 2 : m->sync ? 0 : 1, [this](int n) { edit("Timing", true, [n](auto& x) { x.fromNotes = n == 2; if (n < 2) x.sync = n == 0; }); });
        if (m->fromNotes) {
            button("Tempo", "Follow the song's tempo, or run in Hz", m->sync, 62, [this] { edit("Timing", true, [](auto& x) { x.sync = !x.sync; }); });
            if (m->type == Type::shape) button("Once", "Stop at the end, until the next note", m->once, 54, [this] { edit("Once", true, [](auto& x) { x.once = !x.once; }); });
        }
    };
    const auto rate = [&] {
        constexpr int last = int(std::size(pictures::divisions)) - 1;
        if (m->sync) bar("Every", "How long one cycle takes", { [this] { const auto* x = chosen(); return x ? 1 - double(pictures::divisionOf(x->beats)) / last : 0.0; },
            [this](double v, bool done) { edit("Rate", done, [&](auto& x) { x.beats = pictures::divisions[roundToInt((1 - v) * last)].beats; }); }, [this] { const auto* x = chosen(); return x ? pictures::rateOf(*x) : String(); }, 1 - 13. / last });
        else bar("Rate", "Cycles a second", { [this] { const auto* x = chosen(); return x ? std::log(x->hz / .02) / std::log(1000.0) : 0.0; }, [this](double v, bool done) { edit("Rate", done, [&](auto& x) { x.hz = .02 * std::pow(1000.0, v); }); }, [this] { const auto* x = chosen(); return x ? pictures::rateOf(*x) : String(); }, std::log(50.0) / std::log(1000.0) });
    };
    const auto channel = [&] { whole("Channel", "Which MIDI channel to hear", &hub::Modulator::channel, 0, 16, 0, [](int n) { return n == 0 ? String("Any") : String(n); }); };
    const auto finish = [&] {
        scale("Smooth", "Slows down every change", &hub::Modulator::smooth, 0, 2000, 150, 0, milliseconds);
        scale("Depth", "How far it moves everything in its list. Another modulator can move this too.", &hub::Modulator::depth, 0, 1, .5, 1, percent);
    };
    switch (m->type) {
        case Type::shape:
            segments({ "Curve", "Steps" }, "Draw a curve, or set steps", m->steps, [this](int n) { edit(n ? "Steps" : "Curve", true, [n](auto& x) { x.steps = n == 1; }); });
            if (!m->steps) {
                auto w = std::make_unique<WaveButton>(m->points, pictures::colourOf(m->slot)); w->onClick = [this] { showWaves(); }; tool(std::move(w), 128);
                button("Pencil", "Draw freehand", shape.pencil, 62, [this] { shape.pencil = !shape.pencil; changed(); });
                button(shape.grid == 0 ? String("Grid off") : "Grid 1/" + String(shape.grid), "What points snap to across", false, 76, [this] { chooseGrid(); });
            }
            runs(); rate();
            if (m->steps) {
                bar("Steps", "How many steps in a cycle", { [this] { const auto* x = chosen(); return x ? double(x->levels.size() - 1) / (hub::maxSteps - 1) : 0.0; }, [this](double v, bool done) { edit("Step count", done, [&](auto& x) { const auto old = x.levels; x.levels.resize(size_t(1 + roundToInt(v * (hub::maxSteps - 1)))); for (size_t i = old.size(); i < x.levels.size(); ++i) x.levels[i] = old[i % old.size()]; }); }, [this] { const auto* x = chosen(); return x ? String(x->levels.size()) : String(); }, 15. / 31 });
                scale("Glide", "Slides from each step to the next", &hub::Modulator::glide, 0, 1, .5, 0, percent);
            }
            bar("Phase", "Where in the cycle it starts", { [this] { const auto* x = chosen(); return x ? x->phase : 0.0; }, [this](double v, bool done) { edit("Phase", done, [&](auto& x) { x.phase = v; }); }, [this] { const auto* x = chosen(); return x ? String(roundToInt(x->phase * 360)) + String::fromUTF8("\xc2\xb0") : String(); }, 0 });
            finish(); break;
        case Type::random:
            runs(); button("New pattern", "Other random values. The same pattern always plays the same.", false, 96, [this] { edit("New pattern", true, [](auto& x) { x.seed = x.seed % 9999 + 1; }); });
            rate(); scale("Glide", "0% jumps to each value, 100% drifts between them", &hub::Modulator::glide, 0, 1, .5, 0, percent); finish(); break;
        case Type::envelope:
            segments({ "From notes", "From sound" }, "What starts it", m->fromSound, [this](int n) { edit("Envelope source", true, [n](auto& x) { x.fromSound = n == 1; if (n == 1) { x.follow.attack = 0; x.follow.release = 60; } }); });
            if (m->fromSound) { listenTo(); scale("Starts at", "How loud the sound has to get", &hub::Modulator::threshold, -60, 0, -30, -24, decibels); }
            scale("Attack", "How long it takes to rise", &hub::Modulator::attack, 0, 10000, 400, 5, milliseconds); scale("Decay", "How long it takes to fall to the sustain", &hub::Modulator::decay, 0, 10000, 500, 200, milliseconds);
            scale("Sustain", "Where it waits until the note ends", &hub::Modulator::sustain, 0, 1, .5, .5, percent); scale("Release", "How long it takes to fall away", &hub::Modulator::release, 0, 10000, 500, 300, milliseconds);
            if (!m->fromSound) { scale("Velocity", "How far softer notes lower it", &hub::Modulator::byVelocity, 0, 1, .5, 0, percent); channel(); }
            scale("Depth", "How far it moves everything in its list. Another modulator can move this too.", &hub::Modulator::depth, 0, 1, .5, 1, percent); break;
        case Type::follower: {
            listenTo();
            segments({ "Peak", "RMS" }, "Peak follows every hit. RMS follows loudness, and moves more smoothly.", m->follow.rms, [this](int n) { edit("Detect", true, [n](auto& x) { x.follow.rms = n == 1; }); });
            button("Fit", "Sets 0% and 100% to suit the last few seconds", false, 44, [this] {
                std::vector<double> levels; const int end = plugin.written();
                for (int n = jmax(0, end - HubProcessor::columns + 8); n < end; ++n) levels.push_back(double(plugin.column(plugin.selected, n).level));
                double low = 0, high = 0;
                if (env::fitRange(std::move(levels), low, high)) edit("Fit", true, [&](auto& x) { x.follow.floor = low; x.follow.ceiling = high; });
            });
            const auto follow = [&](const char* name, const char* tip, double env::Settings::* f, double low, double high, double centre, double start, String (*words)(double)) {
                const double bend = std::log(.5) / std::log((centre - low) / (high - low));
                const auto to = [=](double v) { return std::pow(jlimit(0.0, 1.0, (v - low) / (high - low)), bend); };
                bar(name, tip, { [this, f, to] { const auto* x = chosen(); return x ? to(x->follow.*f) : 0.0; }, [this, f, name, low, high, bend](double v, bool done) { edit(name, done, [&](auto& x) { x.follow.*f = low + (high - low) * std::pow(v, 1 / bend); }); }, [this, f, words] { const auto* x = chosen(); return x ? words(x->follow.*f) : String(); }, to(start) });
            };
            follow("Attack", "How fast it rises", &env::Settings::attack, 0, 500, 40, 5, milliseconds); follow("Hold", "How long it waits before it falls", &env::Settings::hold, 0, 1000, 100, 0, milliseconds); follow("Release", "How long it takes to fall by 20 dB", &env::Settings::release, 5, 4000, 250, 200, milliseconds);
            follow("Low cut", "Leaves out what is below this. The sound itself isn't changed.", &env::Settings::lowCut, 20, 20000, 640, 20, hertz); follow("High cut", "Leaves out what is above this. The sound itself isn't changed.", &env::Settings::highCut, 20, 20000, 640, 20000, hertz);
            scale("Depth", "How far it moves everything in its list. Another modulator can move this too.", &hub::Modulator::depth, 0, 1, .5, 1, percent); break;
        }
        case Type::note: whole("Lowest", "The note that gives 0%", &hub::Modulator::low, 0, 127, 36, note); whole("Highest", "The note that gives 100%", &hub::Modulator::high, 0, 127, 96, note); channel(); finish(); break;
        case Type::controller:
            button(learnController ? "Move a controller..." : "Learn", "Move a knob or wheel on your keyboard to choose it", learnController, learnController ? 146 : 62, [this] { learnController = !learnController; controllerBefore = -1; if (learnController) controllerBefore = plugin.lastController(); changed(); });
            whole("Controller", "Its MIDI number. 1 is the mod wheel.", &hub::Modulator::number, 0, 119, 1, [](int n) { const char* name = MidiMessage::getControllerName(n); return String(n) + (n == 1 ? String("  Mod wheel") : name && n < 12 ? "  " + String(name) : String()); });
            channel(); finish(); break;
        case Type::velocity: case Type::pressure: case Type::bend: channel(); finish(); break;
        case Type::pad:
            segments({ "Map left to right", "Map up and down" }, "Which way of the pad new parameters follow", second, [this](int n) { second = n == 1; changed(); });
            finish(); break;
        case Type::knob: finish(); break;
    }
    resized();
}
void HubEditor::chooseGrid() {
    PopupMenu m;
    for (int n : { 0, 4, 6, 8, 12, 16, 24, 32, 64 }) m.addItem(n == 0 ? String("Off") : "1/" + String(n), true, shape.grid == n, [safe = SafePointer<HubEditor>(this), n] { if (safe) { safe->shape.grid = n; safe->changed(); } });
    m.setLookAndFeel(&look); m.showMenuAsync(PopupMenu::Options());
}
void HubEditor::chooseSource() {
    if (!source) return;
    const auto* m = chosen();
    const SafePointer<HubEditor> safe(this);
    const auto listen = [safe, slot = plugin.selected, scene = number()](const String& guid) { return [safe, slot, scene, guid] { if (safe) { if (const auto wrong = safe->plugin.listenTo(scene, slot, guid); wrong.isNotEmpty()) safe->say(wrong); safe->changed(); } }; };
    PopupMenu menu_;
    menu_.addItem("This track", true, !m->sidechain, listen({}));
    menu_.addSectionHeader("Another track, for every follower in this ModHub");
    const auto now = plugin.link.listening(), tracks = plugin.link.tracks();
    if (tracks.empty()) menu_.addItem("There are no other tracks", false, false, nullptr);
    for (const auto& t : tracks) {
        PopupMenu::Item item(t.name + (t.feedsBack ? "  (hears this track)" : ""));
        item.setEnabled(!t.feedsBack).setTicked(m->sidechain && std::any_of(now.begin(), now.end(), [&](const auto& x) { return x.guid == t.guid; })).setAction(listen(t.guid));
        if (!t.colour.isTransparent()) item.setColour(t.feedsBack ? dim : t.colour.interpolatedWith(theme::text, .35f));
        menu_.addItem(item);
    }
    menu_.setLookAndFeel(&look);
    menu_.showMenuAsync(PopupMenu::Options().withTargetComponent(*source));
}
void HubEditor::say(const String& words) { message = words; messageUntil = Time::getMillisecondCounter() + 5000; }
void HubEditor::showMenu() {
    PopupMenu m;
    const auto set = [this](const String& name, std::function<void(hub::Hub&)> f) { return [safe = SafePointer<HubEditor>(this), name, f] { if (!safe) return; auto next = safe->plugin.model(); f(next); safe->plugin.apply(next, name); safe->changed(); safe->resized(); }; };
    m.addSectionHeader("Glide to the next scene");
    for (auto [label, beats] : { std::pair { "At once", 0.0 }, { "1/4", 1.0 }, { "1/2", 2.0 }, { "4 beats", 4.0 }, { "8 beats", 8.0 }, { "16 beats", 16.0 }, { "32 beats", 32.0 } })
        m.addItem(label, true, plugin.model().morph == beats, set("Scene glide", [length = beats](auto& h) { h.morph = length; }));
    m.addSeparator();
    m.addItem("Change scenes with MIDI channel 16 (C2 to D#3, or CC 20)", true, plugin.model().scenesFromMidi, set("Scenes from MIDI", [](auto& h) { h.scenesFromMidi = !h.scenesFromMidi; }));
    m.setLookAndFeel(&look); m.showMenuAsync(PopupMenu::Options().withTargetComponent(menu));
}
void HubEditor::rename(const String& title, const String& now, std::function<void(const std::string&)> done) {
    renamed = std::move(done);
    renaming = std::make_unique<TextEditor>(title);
    renaming->setFont(font(15)); renaming->setText(now, false); renaming->setIndents(9, 7); renaming->setTextToShowWhenEmpty(title, dim);
    addAndMakeVisible(*renaming); renaming->selectAll(); renaming->grabKeyboardFocus();
    const auto finish = [this](bool keep) { if (!renaming) return; const auto words = renaming->getText().trim().toStdString(); MessageManager::callAsync([safe = SafePointer<HubEditor>(this)] { if (safe) { safe->renaming.reset(); safe->repaint(); } }); if (auto f = std::exchange(renamed, {}); f && keep) f(words); };
    renaming->onReturnKey = [finish] { finish(true); }; renaming->onFocusLost = [finish] { finish(true); }; renaming->onEscapeKey = [finish] { finish(false); };
    resized();
}

// ---- Adding ----

void HubEditor::addModulator(Type type, std::function<void(hub::Modulator&)> f) {
    int slot = -1;
    editScene("Add " + String(hub::typeNames[int(type)]).toLowerCase(), true, [&](auto& s) { if (auto* m = s.add(type)) { if (f) f(*m); slot = m->slot; } });
    if (slot >= 0) { if (page == gating) showPage(shaping); select(slot); }
}
void HubEditor::showTypes() {
    using G = Graphics; using R = Rectangle<float>;
    const auto wave = [](int n) { return [n](G& g, R r, float t, Colour c) { const auto& p = hub::waves()[size_t(n)].points; const float x = std::fmod(t / 2, 1.f); pictures::stroke(g, pictures::curve(p, r.reduced(0, 4)), r, c); if (t > 0) { r = r.reduced(0, 4); pictures::dot(g, { r.getX() + r.getWidth() * x, r.getBottom() - r.getHeight() * float(hub::evaluate(p, double(x))) }, c, 6); } }; };
    const auto line = [](float (*f)(float)) { return [f](G& g, R r, float t, Colour c) { r = r.reduced(0, 3); Path p; for (int i = 0; i <= 90; ++i) { const Point<float> at(r.getX() + r.getWidth() * float(i) / 90, r.getBottom() - r.getHeight() * jlimit(0.f, 1.f, f(float(i) / 90 * 3 + t))); if (i == 0) p.startNewSubPath(at); else p.lineTo(at); } pictures::stroke(g, p, r, c); }; };
    std::vector<Tiles::Tile> all;
    const auto add = [&](const char* group, const char* title, const char* words, auto draw, Type type, std::function<void(hub::Modulator&)> f = {}) { all.push_back({ group, title, words, draw, [this, type, f] { addModulator(type, f); } }); };
    add("Shapes", "LFO", "Repeats a shape you choose", wave(0), Type::shape);
    add("Shapes", "Curve", "Starts flat, ready to draw", [](G& g, R r, float, Colour c) { r = r.reduced(4, 5); const Point<float> p[] { r.getBottomLeft(), { r.getX() + r.getWidth() * .3f, r.getY() + 4 }, { r.getX() + r.getWidth() * .62f, r.getCentreY() + 5 }, r.getTopRight() }; Path l; l.startNewSubPath(p[0]); l.quadraticTo({ p[0].x + 5, p[1].y }, p[1]); l.lineTo(p[2]); l.quadraticTo({ p[3].x - 8, p[2].y }, p[3]); g.setColour(c); g.strokePath(l, PathStrokeType(1.8f)); for (auto q : p) { const auto e = R(7, 7).withCentre(q); g.setColour(theme::canvas); g.fillEllipse(e); g.setColour(c); g.drawEllipse(e, 1.5f); } }, Type::shape, [](auto& m) { cs::Point a, b; a.y = b.y = a.handle1Y = a.handle2Y = b.handle1Y = b.handle2Y = .5; b.x = 1; m.points = { a, b }; });
    add("Shapes", "Steps", "A row of levels in time", [](G& g, R r, float t, Colour c) { pictures::steps(g, { 1, .3, .6, .3, .85, .2, .5, .7 }, r, c, t > 0 ? int(t * 4) % 8 : -1); }, Type::shape, [](auto& m) { m.steps = true; });
    add("Shapes", "Random", "New values, jumping or gliding", [](G& g, R r, float t, Colour c) { r = r.reduced(0, 3); Path p; const int shift = int(t * 4); for (int i = 0; i < 10; ++i) { const float y = r.getBottom() - r.getHeight() * std::fmod(std::abs(std::sin(float(i + shift) * 12.9898f) * 437.585f), 1.f), x = r.getX() + r.getWidth() * float(i) / 10; if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y); p.lineTo(x + r.getWidth() / 10, y); } g.setColour(c); g.strokePath(p, PathStrokeType(1.8f)); }, Type::random);
    add("Shapes", "Envelope", "Rises and falls with each note", [](G& g, R r, float, Colour c) { hub::Modulator m; m.attack = 80; m.decay = 300; m.release = 400; const auto p = pictures::envelope(pictures::outline(m, r.reduced(2, 4))); g.setColour(c); g.strokePath(p, PathStrokeType(1.8f, PathStrokeType::curved, PathStrokeType::rounded)); }, Type::envelope);
    add("Sound", "Follower", "How loud a track is", line([](float x) { const float b = std::fmod(x, 1.f); return std::exp(-b * 3.5f) * (std::fmod(std::floor(x), 2.f) < 1 ? 1.f : .6f); }), Type::follower);
    add("Sound", "Hit envelope", "Starts when a track gets loud", line([](float x) { const float b = std::fmod(x, 1.5f); return b < .15f ? b / .15f : b < .8f ? .75f : jmax(0.f, .75f - (b - .8f) * 2); }), Type::envelope, [](auto& m) { m.fromSound = true; m.follow.attack = 0; m.follow.release = 60; m.sustain = 0; m.decay = 300; });
    add("Notes", "Note", "High notes give more", [](G& g, R r, float t, Colour c) { pictures::keys(g, r.withTrimmedTop(r.getHeight() * .2f), c, t > 0 ? .5f + .45f * std::sin(t * 2) : .6f); }, Type::note);
    add("Notes", "Velocity", "Harder notes give more", [](G& g, R r, float t, Colour c) { pictures::steps(g, { .4, .9, .55, .7, .3, 1 }, r.reduced(18, 0), c, t > 0 ? int(t * 3) % 6 : -1); }, Type::velocity);
    add("Notes", "Pressure", "Leaning on held keys", line([](float x) { return jmax(0.f, .5f + .5f * std::sin(x * 2.2f)) * (.6f + .4f * std::sin(x * 9)); }), Type::pressure);
    add("Notes", "Controller", "The mod wheel or any CC", [](G& g, R r, float t, Colour c) { for (int i = 0; i < 4; ++i) { const float x = r.getX() + r.getWidth() * (float(i) + .5f) / 4, v = .5f + .4f * std::sin(float(i) * 1.7f + t * 2); g.setColour(theme::raised); g.fillRoundedRectangle(x - 2, r.getY(), 4, r.getHeight(), 2); g.setColour(c); g.fillRoundedRectangle(x - 9, r.getBottom() - r.getHeight() * v - 3, 18, 6, 3); } }, Type::controller);
    add("Notes", "Pitch bend", "The pitch wheel", line([](float x) { return .5f + .5f * std::sin(x * 1.6f) * std::cos(x * .7f); }), Type::bend);
    add("By hand", "Knob", "One control to turn", [](G& g, R r, float t, Colour c) { const float a = MathConstants<float>::pi * 1.25f, b = MathConstants<float>::pi * 2.75f, v = a + (b - a) * (t > 0 ? .5f + .5f * std::sin(t * 2) : .65f), radius = r.getHeight() * .46f; const auto m = r.getCentre(); Path p, q; p.addCentredArc(m.x, m.y, radius, radius, 0, a, b, true); q.addCentredArc(m.x, m.y, radius, radius, 0, a, v, true); g.setColour(theme::raised); g.strokePath(p, PathStrokeType(4)); g.setColour(c); g.strokePath(q, PathStrokeType(4)); g.drawLine({ m, m.getPointOnCircumference(radius * .6f, v) }, 2); }, Type::knob);
    add("By hand", "XY pad", "Two at once, across and up", [](G& g, R r, float t, Colour c) { r = r.withSizeKeepingCentre(r.getHeight() * 1.6f, r.getHeight()); g.setColour(c.withAlpha(.12f)); g.fillRoundedRectangle(r, 3); g.setColour(c.withAlpha(.6f)); g.drawRoundedRectangle(r, 3, 1); pictures::dot(g, { r.getX() + r.getWidth() * (.6f + .25f * std::sin(t * 2)), r.getY() + r.getHeight() * (.4f + .3f * std::sin(t * 1.3f)) }, c); }, Type::pad);
    tiles.open("Add a modulator", std::move(all), 5, { 166, 92 });
}
void HubEditor::showWaves() {
    const auto* m = chosen();
    if (!m) return;
    const int now = hub::waveOf(m->points); const auto colour = pictures::colourOf(m->slot);
    std::vector<Tiles::Tile> all;
    for (int n = 0; n < int(hub::waves().size()); ++n) all.push_back({ {}, hub::waves()[size_t(n)].name, {}, [n, colour](Graphics& g, Rectangle<float> r, float, Colour) { pictures::stroke(g, pictures::curve(hub::waves()[size_t(n)].points, r.reduced(4, 3)), r, colour); },
        [this, n] { edit("Shape", true, [n](auto& x) { x.points = hub::waves()[size_t(n)].points; }); }, n == now });
    tiles.open("Shapes", std::move(all), 5, { 112, 76 });
}

// ---- What it moves ----

std::vector<RangeList::Row> HubEditor::ranges() {
    std::vector<RangeList::Row> rows;
    const auto& s = scene();
    const auto* m = chosen();
    if (!m) return rows;
    const auto now = plugin.now(m->slot);
    for (const auto& r : s.routes) if (r.slot == m->slot) {
        RangeList::Row row;
        row.id = r.id(); row.from = r.from; row.to = r.to; row.curve = r.curve; row.source = double(r.second ? now.second : now.value); row.colour = pictures::colourOf(m->slot);
        if (m->type == Type::pad) row.note = r.second ? "  -  up and down" : "  -  left to right";
        StringArray others;
        for (const auto& o : s.routes) if (o.slot != r.slot && o.sameTarget(r)) if (const auto* x = s.at(o.slot)) others.add(nameOf(*x));
        if (r.scales) row.note << (s.hasOthers(r) ? "  -  scales " + others.joinIntoString(", ") : String("  -  nothing here to scale yet"));
        else if (!others.isEmpty()) row.note << "  -  with " << others.joinIntoString(", ");
        if (r.rides()) {
            row.name = "Amount"; row.fx = placeOf(r).toStdString();
        } else if (r.output >= 0) {
            const auto* t = plugin.model().target(r.output);
            if (!t) continue;
            row.guid = t->guid; row.fx = t->fx; row.name = t->name; row.param = t->param; row.state = plugin.stateOf(t->output); if (!r.scales) row.value = double(plugin.outputValue(t->output));
        } else {
            const auto* x = s.at(r.into);
            if (!x) continue;
            row.name = hub::fieldNames[int(r.field)]; row.fx = nameOf(*x).toStdString() + ", in ModHub"; row.param = -1; row.state = ReaperLink::State::ok;
        }
        rows.push_back(std::move(row));
    }
    return rows;
}
String HubEditor::say(const RangeList::Row& row, double v) {
    const auto* r = routeOf(row.id);
    if (!r || r->rides() || r->scales) return percent(v);
    if (r->output >= 0) return plugin.link.describe(row.guid, row.param, v);
    const auto field = r->field;
    if (field == hub::Field::rate) { const double f = hub::rateFactor(v); return f >= .995 ? String(f, f < 9.95 ? 1 : 0) + "x" : String(f, 2) + "x"; }
    return field == hub::Field::phase ? String(roundToInt(v * 360)) + String::fromUTF8("\xc2\xb0") : percent(v);
}
void HubEditor::setRow(const RangeList::Row& row, const String& name, bool done) { editScene(name, done, [&](auto& s) { for (auto& r : s.routes) if (r.slot == plugin.selected && r.id() == row.id) { r.from = row.from; r.to = row.to; r.curve = row.curve; } }); }
void HubEditor::removeRange(int id) { editScene("Remove parameter", true, [&](auto& s) { std::erase_if(s.routes, [&](const auto& r) { return r.slot == plugin.selected && r.id() == id; }); }); }
const hub::Route* HubEditor::routeOf(int id) const { for (const auto& r : scene().routes) if (r.slot == plugin.selected && r.id() == id) return &r; return nullptr; }
bool HubEditor::mapRange(const std::string& guid, int parameter) {
    const auto* m = chosen();
    auto next = plugin.model();
    if (!m || !plugin.map(next, number(), m->slot, second && m->type == Type::pad, guid, parameter)) return false;
    plugin.apply(next, "Map parameter"); changed();
    return true;
}
void HubEditor::addToMenu(const RangeList::Row& row, PopupMenu& menu_) {
    const auto* m = chosen();
    const auto* route = routeOf(row.id);
    if (!m || !route) return;
    if (route->scales || scene().hasOthers(*route)) menu_.addItem(route->scales ? "Add to the others" : "Scale the others", [safe = SafePointer<HubEditor>(this), id = row.id, slot = m->slot, on = !route->scales] { if (safe) safe->setScales(slot, id, on); });
    if (m->type != Type::pad) return;
    const bool up = route->second;
    menu_.addItem(up ? "Follow left to right" : "Follow up and down", [safe = SafePointer<HubEditor>(this), id = row.id] { if (safe) safe->editScene("Pad direction", true, [&](auto& s) {
        for (auto& r : s.routes) if (r.slot == safe->plugin.selected && r.id() == id) {
            auto t = r; t.second = !t.second;
            if (std::any_of(s.routes.begin(), s.routes.end(), [&](const auto& o) { return o.sameEnds(t); })) break;
            for (auto& o : s.routes) if (o.isOn(r)) o.throughSecond = t.second; // what moves its amount goes with it
            r = t; break;
        }
    }); });
}
void HubEditor::pickFor(int slot, bool secondWay, const std::string& inside) {
    plugin.refreshHost();
    const auto& s = scene();
    const auto* m = s.at(slot);
    if (!m) return;
    const bool up = secondWay && m->type == Type::pad;
    Picker::Request request { "What should " + nameOf(*m) + " move?", "The effects beside this one, and ModHub's other modulators.", "Search", "Map", "", {}, hub::maxTargets, {}, {} };
    struct Place { std::string guid; int param = -1; hub::Route route; }; // an effect's parameter, or something in ModHub
    std::vector<Place> places;
    const auto has = [&](hub::Route r) { r.slot = slot; r.second = up; return std::any_of(s.routes.begin(), s.routes.end(), [&](const auto& o) { return o.sameEnds(r); }) ? String("Already mapped") : String(); };
    for (const auto& x : s.modulators) {
        if (x.slot == slot) continue;
        request.groups.push_back({ "Modulators", {}, nameOf(x), pictures::colourOf(x.slot) });
        const int group = int(request.groups.size()) - 1;
        const char* const about[] { "How fast it runs", "How far it moves everything in its list", "Where in its cycle it is" };
        for (int f = 0; f < hub::fieldCount; ++f) if (hub::hasField(x.type, hub::Field(f))) {
            hub::Route r; r.into = x.slot; r.field = hub::Field(f);
            request.rows.push_back({ {}, hub::fieldNames[f], about[f], has(r), false, group }); places.push_back({ {}, -1, r });
        }
        for (const auto& o : s.routes) if (o.slot == x.slot && !o.rides()) {
            auto r = o; r.through = o.slot; r.throughSecond = o.second;
            request.rows.push_back({ {}, "Amount to " + placeOf(o), x.type == Type::pad ? String("How much of this one gets through, ") + (o.second ? "up and down" : "left to right") : String("How much of this one gets through"), has(r), false, group }); places.push_back({ {}, -1, r });
        }
    }
    for (const auto& fx : plugin.link.chain()) {
        if (fx.self) continue;
        const auto guid = fx.guid.toStdString(); const auto number_ = String(fx.index + 1).paddedLeft('0', 2);
        request.groups.push_back({ "Effects", number_, fx.name, {} });
        if (guid == inside) request.group = int(request.groups.size()) - 1;
        for (const auto& p : plugin.link.parameters(fx)) {
            Picker::Row row { number_, p.name, fx.name, {}, false, int(request.groups.size()) - 1 };
            const auto& targets = plugin.model().targets;
            const auto t = std::find_if(targets.begin(), targets.end(), [&](const auto& x) { return x.guid == guid && x.param == p.index; });
            if (t != targets.end()) { hub::Route r; r.output = t->output; row.reason = has(r); }
            else if (p.taken) row.reason = "Already automated";
            request.rows.push_back(std::move(row)); places.push_back({ guid, p.index, {} });
        }
    }
    request.done = [this, places, up, slot, scene_ = number()](const std::vector<int>& picked) {
        plugin.refreshHost();
        auto next = plugin.model();
        for (int i : picked) {
            const auto& p = places[size_t(i)];
            if (p.param >= 0) { plugin.map(next, scene_, slot, up, p.guid, p.param); continue; }
            auto* to = next.scene(scene_);
            if (!to) continue;
            if (!p.route.rides()) { to->join(slot, up, p.route.into, p.route.field); continue; }
            auto on = p.route; on.slot = p.route.through; on.second = p.route.throughSecond; on.through = -1; on.throughSecond = false;
            to->ride(slot, up, on);
        }
        plugin.apply(next, picked.size() == 1 ? "Map parameter" : "Map parameters"); changed(); list.scrollToEnd();
    };
    picker.open(std::move(request));
}

// ---- Layout ----

void HubEditor::mouseUp(const MouseEvent& e) { if (page == shaping && !chosen() && panel.contains(e.getPosition())) showTypes(); }
void HubEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(theme::panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    const auto hubAt = badge.getCentre();
    for (int i = 0; i < 3; ++i) { const auto end = hubAt.getPointOnCircumference(11, float(i) * MathConstants<float>::twoPi / 3); g.setColour(accent.withAlpha(.55f)); g.drawLine({ hubAt, end }, 1.6f); g.setColour(i == 0 ? solo : accent); g.fillEllipse(Rectangle<float>(6.5f, 6.5f).withCentre(end)); }
    g.setColour(accent); g.fillEllipse(Rectangle<float>(9, 9).withCentre(hubAt));
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("MOD / HUB", 62, 9, 130, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("Moves anything with anything", 62, 30, 180, 16, Justification::centredLeft);
    g.setColour(dim); g.drawText("Scene", scenes.getX() - 48, 14, 42, 20, Justification::centredRight);
    if (page == shaping && !chosen()) {
        g.setColour(theme::canvas); g.fillRoundedRectangle(panel.toFloat(), 6); g.setColour(border); g.drawRoundedRectangle(panel.toFloat().reduced(.5f), 6, 1);
        g.setColour(muted); g.setFont(font(15)); g.drawText("Nothing is moving yet.", panel.withSizeKeepingCentre(panel.getWidth(), 24).translated(0, -13), Justification::centred);
        g.setColour(dim); g.setFont(font(13)); g.drawText("Click to add a modulator, then choose what it moves.", panel.withSizeKeepingCentre(panel.getWidth(), 20).translated(0, 11), Justification::centred);
    }
}
void HubEditor::resized() {
    picker.setBounds(getLocalBounds()); tiles.setBounds(getLocalBounds());
    power.setBounds(getWidth() - 82, 13, 68, 30);
    menu.setBounds(getWidth() - 190, 13, 96, 28);
    const auto glide = plugin.model().morph; menu.setButtonText(glide <= 0 ? String("Glide off") : "Glide " + (glide < 4 ? String(glide <= 1 ? "1/4" : "1/2") : String(int(glide)) + " beats"));
    scenes.setBounds(306, 13, getWidth() - 306 - 202, 39);
    auto area = getLocalBounds().withTrimmedTop(68).reduced(14, 0).withTrimmedBottom(14);
    rack.setBounds(area.removeFromTop(jlimit(134, 190, area.getHeight() / 4))); area.removeFromTop(12);
    if (renaming) renaming->setBounds(Rectangle<int>(300, 36).withCentre({ getWidth() / 2, 150 }));
    auto right = area; right.removeFromLeft(area.getWidth() * 56 / 100 + 12);
    list.setBounds(right);
    if (page == shaping) area.setWidth(area.getWidth() * 56 / 100);
    panel = area;
    auto top = area.removeFromTop(28); area.removeFromTop(8);
    pages.setBounds(top.removeFromLeft(pages.width())); top.removeFromLeft(12);
    if (page == routing) { routes.setBounds(area); return; }
    if (page == gating) {
        gateLength.setBounds(top.removeFromLeft(100)); top.removeFromLeft(6); gateGrid.setBounds(top.removeFromLeft(112)); top.removeFromLeft(6); gateFade->setBounds(top.removeFromLeft(150));
        gates.setBounds(area); return;
    }
    // Tools that don't fit beside the tabs go on a second row.
    int needed = 0; for (auto& t : tools) needed += t->getWidth() + 6;
    if (source) { source->setBounds(top.removeFromLeft(jlimit(150, 260, top.getWidth() - needed))); top.removeFromLeft(6); }
    bool wrapped = false;
    for (auto& t : tools) {
        if (t->getWidth() > top.getWidth() && !wrapped) { wrapped = true; top = area.removeFromTop(28); area.removeFromTop(8); }
        t->setBounds(top.removeFromLeft(jmin(top.getWidth(), t->getWidth()))); top.removeFromLeft(6);
    }
    const int perRow = bars.size() == 5 || bars.size() == 6 ? 3 : 4, rows = (int(bars.size()) + perRow - 1) / jmax(1, perRow);
    auto below = area.removeFromBottom(rows * 32); area.removeFromBottom(2);
    for (int r = 0; r < rows; ++r) {
        auto line = below.removeFromTop(32).withTrimmedTop(6);
        const int first = r * perRow, count = jmin(perRow, int(bars.size()) - first), w = (line.getWidth() + 6) / count;
        for (int i = 0; i < count; ++i) bars[size_t(first + i)]->setBounds(line.getX() + i * w, line.getY(), i + 1 == count ? line.getRight() - line.getX() - i * w : w - 6, line.getHeight());
    }
    shape.setBounds(area); signal.setBounds(area);
}
