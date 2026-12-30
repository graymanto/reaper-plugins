#include "Editor.h"
using namespace juce;
using namespace theme;

namespace {
std::optional<cs::Curve> copied; // so a shape can go from one CurveShaper to another
template <class P, class V> void choose(P* p, V v) { p->beginChangeGesture(); *p = v; p->endChangeGesture(); }
// Only this plugin's own edits, or the buttons could undo something elsewhere in the project, or adding the plugin itself.
bool isOurs(const String& step) { return step.startsWith("CurveShaper: ") || (step.startsWith("Edit FX parameter") && step.contains("CurveShaper")); }
constexpr int gridChoices[] { 3, 4, 6, 8, 12, 16, 24, 32, 64 };
}

// ---- The small parts ----

void ChoiceBar::paint(Graphics& g) {
    drawBar(g, getLocalBounds(), {}, {}, 0, isMouseOver());
    const auto inner = getLocalBounds().withTrimmedLeft(9).withTrimmedRight(24);
    g.setColour(muted); g.setFont(font(13)); g.drawText(name, inner, Justification::centredLeft);
    const int used = name.isEmpty() ? 0 : GlyphArrangement::getStringWidthInt(font(13), name) + 8;
    g.setColour(theme::text); g.setFont(font(13, true)); g.drawText(words(), inner.withTrimmedLeft(used), name.isEmpty() ? Justification::centredLeft : Justification::centredRight);
    const auto c = Point<float>(float(getWidth()) - 14, float(getHeight()) / 2);
    Path arrow; arrow.startNewSubPath(c.x - 4, c.y - 2); arrow.lineTo(c.x, c.y + 2); arrow.lineTo(c.x + 4, c.y - 2);
    g.setColour(muted); g.strokePath(arrow, PathStrokeType(1.5f));
}
void ChoiceBar::mouseDown(const MouseEvent&) {
    PopupMenu m; fill(m);
    m.setLookAndFeel(&getLookAndFeel());
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMinimumWidth(getWidth()));
}

void LaneTabs::paint(Graphics& g) {
    for (int n = 0; n < cs::curveCount; ++n) {
        const auto& l = processor.lanes[size_t(n)];
        const auto r = tab(n).toFloat();
        const bool on = n == processor.shown;
        const auto moved = std::count_if(processor.targets().begin(), processor.targets().end(), [n](const auto& t) { return t.curve == n; });
        const bool used = moved > 0 || l.volume();
        const auto colour = pictures::colourOf(n).withMultipliedAlpha(used || on ? 1.f : .45f);
        g.setColour(on ? control : n == hover ? panel.brighter(.04f) : panel); g.fillRoundedRectangle(r, 6);
        g.setColour(on ? pictures::colourOf(n).withAlpha(.7f) : border); g.drawRoundedRectangle(r.reduced(.5f), 6, on ? 1.4f : 1.f);
        const auto shape = Rectangle<float>(r.getX() + 9, r.getY() + 9, jmin(66.f, r.getWidth() * .3f), r.getHeight() - 18);
        pictures::small(g, l.shape.read(), shape, colour);
        if (l.active && used) { const float x = shape.getX() + shape.getWidth() * l.atPhase; g.setColour(theme::text.withAlpha(.5f)); g.drawVerticalLine(roundToInt(x), shape.getY(), shape.getBottom()); }
        const auto words = r.withTrimmedLeft(shape.getWidth() + 20).withTrimmedRight(6);
        g.setColour(on || used ? theme::text : muted); g.setFont(font(14, true)); g.drawText("Curve " + String(n + 1), words.withHeight(r.getHeight() / 2 + 2).withTrimmedTop(6), Justification::centredLeft);
        StringArray parts;
        if (used || !(l.shape.read() == cs::Curve())) parts.add(pictures::lengthWords(l));
        if (l.volume()) parts.add("volume");
        if (moved > 0) parts.add(String(moved) + (moved == 1 ? " target" : " targets"));
        g.setColour(dim); g.setFont(font(12)); g.drawText(parts.isEmpty() ? String("Not used") : parts.joinIntoString(String::fromUTF8("  \xc2\xb7  ")), words.withTop(r.getCentreY()).withTrimmedBottom(5), Justification::centredLeft);
    }
}
void LaneTabs::mouseDown(const MouseEvent& e) { onChoose(at(e.x)); if (e.mods.isPopupMenu()) onMenu(at(e.x)); }

void ShapeChooser::open(Point<int> corner, Colour c) {
    const int rows = (int(cs::presets().size()) + columns - 1) / columns;
    card = Rectangle<int>(corner.x, corner.y, columns * wide + 12, rows * high + 12).constrainedWithin(getLocalBounds().reduced(8));
    colour = c; hover = -1; setVisible(true); toFront(true);
}
int ShapeChooser::at(Point<int> p) const { for (int n = 0; n < int(cs::presets().size()); ++n) if (tile(n).contains(p)) return n; return -1; }
void ShapeChooser::paint(Graphics& g) {
    g.fillAll(workspace.withAlpha(.35f));
    g.setColour(panel); g.fillRoundedRectangle(card.toFloat(), 8); g.setColour(border); g.drawRoundedRectangle(card.toFloat().reduced(.5f), 8, 1);
    for (int n = 0; n < int(cs::presets().size()); ++n) {
        const auto r = tile(n).toFloat();
        g.setColour(n == hover ? control : canvas); g.fillRoundedRectangle(r, 5); g.setColour(n == hover ? colour.withAlpha(.6f) : border); g.drawRoundedRectangle(r.reduced(.5f), 5, 1);
        pictures::small(g, cs::curveOf(cs::presets()[size_t(n)]), r.reduced(12, 0).withTrimmedTop(11).withTrimmedBottom(26), colour);
        g.setColour(n == hover ? theme::text : muted); g.setFont(font(12.5f)); g.drawText(cs::presets()[size_t(n)].name, r.withTop(r.getBottom() - 22), Justification::centred);
    }
}
void ShapeChooser::mouseDown(const MouseEvent& e) {
    const int n = at(e.getPosition());
    if (n < 0 && card.contains(e.getPosition())) return;
    setVisible(false);
    if (n >= 0) onChoose(cs::presets()[size_t(n)]);
}

// ---- The editor ----

CurveEditor::CurveEditor(CurveProcessor& p) : AudioProcessorEditor(p), processor_(p), tabs(p), graph(p),
    tools({ "Edit", "Draw", "Line" }, "Edit moves points and bends the curve. Draw is freehand. Line replaces a part with a straight one.", [this](int n) { graph.use(Graph::Tool(n)); }),
    grid("Grid", "How many parts the cycle is divided in", [this] { return String(processor_.view.grid); }, [this](PopupMenu& m) {
        for (int n : gridChoices) m.addItem(String(n) + " parts", true, processor_.view.grid == n, [this, n] { processor_.view.grid = n; grid.repaint(); }); }),
    words { "Moves", "The value when the curve is at the bottom", "The value when the curve is at the top, and while nothing plays", "No curve moves anything yet.",
        "Choose Map parameters, or turn on Learn and move a control. Or switch on Volume above.", "That one can't be mapped: it's already automated or mapped, or it's inside a container on another track.",
        "This parameter already has automation or modulation, so CurveShaper is leaving it alone." }, targets(*this, words) {
    setLookAndFeel(&look);
    undoButton.onClick = [this] { undo(false); }; redoButton.onClick = [this] { undo(true); };
    shapes.setTooltip("Start from a ready-made shape");
    shapes.onClick = [this] { chooser.open({ shapes.getX(), shapes.getBottom() + 6 }, pictures::colourOf(processor_.shown)); };
    chooser.onChoose = [this](const auto& preset) { graph.replace(cs::curveOf(preset), "Shape: " + String(preset.name)); };
    invert.setTooltip("Turn the curve upside down"); invert.onClick = [this] { auto c = graph.now(); cs::invert(c); graph.replace(c, "Invert"); };
    waveform.setClickingTogglesState(true); waveform.setToggleState(p.view.waveform, dontSendNotification); waveform.onClick = [this] { processor_.view.waveform = waveform.getToggleState(); };
    waveform.setTooltip("Show the track's sound behind the curve, as it was before any volume shaping.\nWhen a sound starts the curve, that sound is shown too, in a lighter shade.");
    snap.setClickingTogglesState(true); snap.setToggleState(p.view.snap, dontSendNotification); snap.onClick = [this] { processor_.view.snap = snap.getToggleState(); };
    snap.setTooltip("Keep points on the grid. Hold Alt to leave it for a moment.");
    volume.setTooltip("Shape this track's volume with the curve, sample by sample. The top is full volume and the bottom is silence.");
    tabs.onChoose = [this](int n) { show(n); }; tabs.onMenu = [this](int n) { laneMenu(n); };
    for (auto* c : std::initializer_list<Component*> { &undoButton, &redoButton, &tabs, &tools, &shapes, &invert, &waveform, &snap, &grid, &graph, &volume, &targets }) addAndMakeVisible(c);
    addChildComponent(chooser); addChildComponent(picker);
    setWantsKeyboardFocus(true);
    setResizable(true, true);
    setResizeLimits(800, 580, 2200, 1500);
    build();
    setSize(980, 720);
    processor_.link.searchAgain(); processor_.refreshHost();
    update();
    startTimerHz(30);
}
CurveEditor::~CurveEditor() { stopTimer(); setLookAndFeel(nullptr); }

int CurveEditor::signature() { auto& l = lane(); return processor_.shown * 100 + l.trigger->getIndex() * 10 + l.timing->getIndex(); }
void CurveEditor::show(int n) {
    if (n == processor_.shown || graph.busy()) return;
    processor_.shown = n;
    graph.show(n); build(); update(); repaint();
}
void CurveEditor::build() {
    built = signature();
    auto& l = lane();
    volumeLink.reset(); first.clear(); second.clear(); firstShares.clear(); threshold = nullptr;
    const auto put = [this](int share, auto part) { auto* raw = part.get(); addAndMakeVisible(raw); first.push_back(std::move(part)); firstShares.push_back(share); return raw; };
    const auto bar = [](RangedAudioParameter& p, const char* name, const char* tip) { return std::make_unique<ValueBar>(p, name, tip); };
    const int trigger = l.trigger->getIndex();
    const auto pick = [](AudioParameterChoice* p, PopupMenu& m, const char* name, int n) { m.addItem(name, true, p->getIndex() == n, [p, n] { choose(p, n); }); };

    put(24, std::make_unique<ChoiceBar>("Starts", "What sets the curve going", [&l] { static const char* words[] { "With the song", "Right away", "On a MIDI note", "On a MIDI CC", "On a sound" }; return String(words[l.trigger->getIndex()]); },
        [this, &l, pick](PopupMenu& m) {
            pick(l.trigger, m, "With the song, in step with the beat", 0); pick(l.trigger, m, "Right away, and runs freely", 1); m.addSeparator();
            pick(l.trigger, m, "On a MIDI note", 2); pick(l.trigger, m, "On a MIDI CC", 3); m.addItem("On a sound in the sidechain", true, l.trigger->getIndex() == CurveProcessor::sidechain, [this, &l] {
                if (l.trigger->getIndex() == CurveProcessor::sidechain) return;
                // Once for each hit, over a picture of it, is what this is nearly always for.
                processor_.edit("Start on a sound", [&] { choose(l.trigger, int(CurveProcessor::sidechain)); if (l.playback->getIndex() == 0) choose(l.playback, 1); processor_.view.waveform = true; }); }); }));
    if (trigger == CurveProcessor::midiNote) put(17, std::make_unique<ChoiceBar>("Note", "The note that starts the curve", [&l] { return l.note->getCurrentValueAsText(); }, [this, &l](PopupMenu& m) {
        const auto name = [](int n) { return MidiMessage::getMidiNoteName(n, true, true, 4); };
        const auto item = [&l](PopupMenu& to, const String& words, int v) { to.addItem(words, true, l.note->get() == v, [&l, v] { choose(l.note, v); }); };
        item(m, "Any note", 0);
        if (const int n = processor_.lastNote; n >= 0) item(m, "The last one played: " + name(n), n + 1); else m.addItem("Play a note to choose it here", false, false, nullptr);
        m.addSeparator();
        for (int octave = 0; octave < 11; ++octave) { PopupMenu notes; for (int n = octave * 12; n < jmin(128, octave * 12 + 12); ++n) item(notes, name(n), n + 1); m.addSubMenu(name(octave * 12) + " to " + name(jmin(127, octave * 12 + 11)), notes, true, nullptr, l.note->get() > octave * 12 && l.note->get() <= octave * 12 + 12); } }));
    if (trigger == CurveProcessor::midiCC) put(15, bar(*l.cc, "CC", "The controller that starts the curve, whenever it sends anything above 0"));
    if (trigger == CurveProcessor::sidechain) {
        put(24, std::make_unique<ChoiceBar>("Hears", "The track that starts the curve. Choose one and the send is made for you.", [this] { return message.isNotEmpty() ? message : processor_.heard().isEmpty() ? String("Nothing yet") : processor_.heard(); }, [this](PopupMenu& m) { chooseSource(m); }));
        threshold = put(20, bar(*l.threshold, "Above", "How loud the sound has to be. The line below shows how loud it is.\nIt has to fall to half of this before it can start the curve again."));
    }
    if (trigger != CurveProcessor::song) {
        auto* s = put(13, std::make_unique<Segments>(StringArray { "Hz", "Tempo" }, "Whether the length follows the tempo of the song", [&l](int n) { choose(l.timing, n); }));
        s->choose(l.timing->getIndex());
    }
    if (l.inTempo()) put(18, std::make_unique<ChoiceBar>("Length", "How long one cycle lasts", [&l] { return pictures::lengthWords(l); }, [this, &l](PopupMenu& m) {
        const auto item = [&](PopupMenu& to, int choice, int feel) { to.addItem(pictures::lengthWords(choice, feel), true, l.beats->getIndex() == choice && l.feel->getIndex() == feel, [this, &l, choice, feel] { processor_.edit("Length", [&] { choose(l.beats, choice); choose(l.feel, feel); }); }); };
        for (int i = 0; i < 10; ++i) item(m, i, 0);
        PopupMenu triplets, dotted; for (int i = 0; i < 6; ++i) item(triplets, i, 1); for (int i = 0; i < 10; ++i) item(dotted, i, 2);
        m.addSeparator(); m.addSubMenu("Triplet", triplets, true, nullptr, l.feel->getIndex() == 1); m.addSubMenu("Dotted", dotted, true, nullptr, l.feel->getIndex() == 2); }));
    else put(18, bar(*l.rate, "Rate", "How many cycles a second"));
    playback = put(24, std::make_unique<Segments>(StringArray { "Loop", "Once", "Ping-pong" }, trigger == CurveProcessor::song ? "Whether the curve turns round at each end. With the song it always repeats." : "What happens at the end of the curve: start again, stay there, or turn round",
        [&l](int n) { choose(l.playback, n); }));
    playback->choose(l.playback->getIndex());

    for (auto [p, name, tip] : { std::tuple { l.depth, "Depth", "How far below the top the curve can pull. At 0% it stays at the top." }, std::tuple { l.offset, "Offset", "Moves the whole curve up or down" },
        std::tuple { l.phase, "Phase", "Starts the curve further along" }, std::tuple { l.smooth, "Smooth", "Rounds off sudden changes, which also avoids clicks" } }) { second.push_back(bar(*p, name, tip)); addAndMakeVisible(second.back().get()); }
    // The parameter has two choices, so it acts as a switch.
    volumeLink = std::make_unique<ButtonParameterAttachment>(*l.mode, volume);
    if (picker.isVisible()) picker.toFront(false);
    if (chooser.isVisible()) chooser.toFront(false);
    if (getWidth() > 0) resized();
}
void CurveEditor::update() {
    if (built != signature()) build();
    if (playback) playback->choose(lane().playback->getIndex());
    volumeLink->sendInitialUpdate(); // an undo doesn't tell it
    waveform.setToggleState(processor_.view.waveform, dontSendNotification);
    graph.tick(); tabs.repaint(); targets.tick();
    if (const bool shaping = std::any_of(processor_.lanes.begin(), processor_.lanes.end(), [](const auto& l) { return l.volume(); }); shaping != saidVolume) {
        saidVolume = shaping;
        words.nothing = shaping ? "Only the volume, so far." : "No curve moves anything yet.";
        words.hint = shaping ? "To move other controls too, choose Map parameters, or turn on Learn and move one." : "Choose Map parameters, or turn on Learn and move a control. Or switch on Volume above.";
        targets.setWords(words);
    }
    if (message.isNotEmpty() && Time::getMillisecondCounter() > messageUntil) message.clear();
    for (auto& c : first) c->repaint();
    level = jmax(level * .85f, processor_.sideLevel.exchange(0));
    if (threshold) repaint(threshold->getBounds());
    if (++ticks % 6 != 1) return;
    for (auto* b : { &undoButton, &redoButton }) {
        const auto name = processor_.link.nextUndo(b == &redoButton);
        b->setVisible(processor_.link.connected()); b->setEnabled(isOurs(name)); b->setTooltip(b->isEnabled() ? name : String());
    }
}
void CurveEditor::undo(bool redo) {
    if (graph.busy() || !isOurs(processor_.link.nextUndo(redo))) return;
    MessageManager::callAsync([safe = SafePointer<CurveEditor>(this), redo] { if (safe) safe->processor_.link.undo(redo); }); // REAPER loads our state again while it does this
}
bool CurveEditor::keyPressed(const KeyPress& k) {
    const bool redo = k == KeyPress('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0);
    if (!redo && k != KeyPress('z', ModifierKeys::commandModifier, 0)) return false;
    undo(redo);
    return true;
}
void CurveEditor::laneMenu(int n) {
    const SafePointer<CurveEditor> safe(this);
    const auto shape = processor_.lanes[size_t(n)].shape.read();
    PopupMenu m;
    m.addSectionHeader("Curve " + String(n + 1));
    m.addItem("Copy shape", [shape] { copied = shape; });
    m.addItem("Paste shape", copied.has_value(), false, [safe] { if (safe && copied) safe->graph.replace(*copied, "Paste shape"); });
    m.addSeparator();
    m.addItem("Reset shape and settings", [safe, n] {
        if (!safe) return;
        auto& p = safe->processor_;
        p.edit("Reset curve " + String(n + 1), [&] { p.preview(n, cs::Curve()); for (auto* q : p.lanes[size_t(n)].all()) if (q->getValue() != q->getDefaultValue()) { q->beginChangeGesture(); q->setValueNotifyingHost(q->getDefaultValue()); q->endChangeGesture(); } });
    });
    m.setLookAndFeel(&look);
    m.showMenuAsync(PopupMenu::Options().withMousePosition());
}
void CurveEditor::chooseSource(PopupMenu& m) {
    const SafePointer<CurveEditor> safe(this);
    const auto listen = [safe](const String& guid) { if (!safe) return; safe->message = safe->processor_.listenTo(guid); safe->messageUntil = Time::getMillisecondCounter() + 5000; };
    const auto now = processor_.link.listening();
    const auto tracks = processor_.link.tracks();
    m.addSectionHeader("Start the curve with the sound of");
    if (tracks.empty()) m.addItem(processor_.link.connected() ? "There are no other tracks" : "This needs REAPER", false, false, nullptr);
    for (const auto& t : tracks) {
        PopupMenu::Item item(t.name + (t.feedsBack ? "  (hears this track)" : ""));
        item.setEnabled(!t.feedsBack).setTicked(std::any_of(now.begin(), now.end(), [&](const auto& o) { return o.guid == t.guid; })).setAction([listen, guid = t.guid] { listen(guid); });
        if (!t.colour.isTransparent()) item.setColour(t.feedsBack ? dim : t.colour.interpolatedWith(theme::text, .35f));
        m.addItem(item);
    }
}

// ---- The parameters it moves ----

const cs::Target* CurveEditor::target(int id) const { for (const auto& t : processor_.targets()) if (t.output == id) return &t; return nullptr; }
std::vector<RangeList::Row> CurveEditor::ranges() {
    std::vector<RangeList::Row> rows;
    for (const auto& t : processor_.targets()) {
        String note;
        if (t.distant()) note << String::fromUTF8("  \xc2\xb7  on ") << processor_.distant.trackName(t);
        rows.push_back({ t.output, t.guid, t.fx, t.name, t.param, t.from, t.to, t.bend, double(processor_.lanes[size_t(t.curve)].value), -1, processor_.stateOf(t), pictures::colourOf(t.curve), note });
    }
    return rows;
}
String CurveEditor::say(const RangeList::Row& r, double value) { const auto* t = target(r.id); return t && t->distant() ? processor_.distant.describe(*t, value) : processor_.link.describe(r.guid, r.param, value); }
bool CurveEditor::present(const RangeList::Row& r) { const auto* t = target(r.id); return t && (t->distant() ? processor_.distant.stateOf(*t) != ReaperLink::State::missing : processor_.link.find(r.guid) != nullptr); }
void CurveEditor::openEffect(const RangeList::Row& r) { if (const auto* t = target(r.id)) { if (t->distant()) processor_.distant.open(*t); else processor_.link.open(r.guid); } }
void CurveEditor::addToMenu(const RangeList::Row& r, PopupMenu& m) {
    const auto* t = target(r.id);
    if (!t) return;
    const SafePointer<CurveEditor> safe(this);
    PopupMenu by;
    for (int n = 0; n < cs::curveCount; ++n) by.addItem("Curve " + String(n + 1), true, t->curve == n, [safe, id = r.id, n] {
        if (!safe) return;
        auto next = safe->processor_.targets();
        for (auto& o : next) if (o.output == id) o.curve = n;
        safe->processor_.apply(next, "Move with curve " + String(n + 1));
    });
    m.addSeparator(); m.addSubMenu("Moved by", by);
    // The first version set every parameter this way, even one it could have linked.
    if (t->distant() && processor_.link.find(r.guid)) m.addItem("Use REAPER's own link", [safe, id = r.id] {
        if (!safe) return;
        auto next = safe->processor_.targets(); int param = -1;
        if (const auto* o = safe->target(id)) param = safe->processor_.distant.parameter(*o);
        for (auto& o : next) if (o.output == id && param >= 0) { o.param = param; o.track.clear(); o.ident.clear(); }
        safe->processor_.apply(next, "Link parameter");
    });
}
cs::Targets CurveEditor::with(const RangeList::Row& r) const {
    auto next = processor_.targets();
    for (auto& t : next) if (t.output == r.id) { t.from = r.from; t.to = r.to; t.bend = r.curve; }
    return next;
}
void CurveEditor::removeRange(int id) {
    auto next = processor_.targets();
    std::erase_if(next, [id](const auto& t) { return t.output == id; });
    processor_.apply(next, "Remove parameter");
}
bool CurveEditor::mapRange(const std::string& guid, int parameter) {
    auto next = processor_.targets();
    if (!processor_.map(next, processor_.shown, guid, parameter)) return false;
    processor_.apply(next, "Map parameter");
    return true;
}
bool CurveEditor::mapElsewhere() {
    auto next = processor_.targets();
    if (!processor_.mapDistant(next, processor_.shown)) return false;
    processor_.apply(next, "Map parameter");
    return true;
}
void CurveEditor::openPicker() {
    processor_.refreshHost();
    const auto& have = processor_.targets();
    Picker::Request request { "Map to curve " + String(processor_.shown + 1), "The effects beside this one. For one on another track, use Learn.", "Search effects and parameters", "Map", "", {}, cs::maxTargets - int(have.size()), {}, {} };
    std::vector<std::pair<std::string, int>> places;
    for (const auto& fx : processor_.link.chain()) {
        if (fx.self) continue;
        const auto guid = fx.guid.toStdString(); const auto place = String(fx.index + 1).paddedLeft('0', 2);
        request.groups.push_back({ "Effects", place, fx.name, {} });
        for (const auto& p : processor_.link.parameters(fx)) {
            Picker::Row row { place, p.name, fx.name, {}, false, int(request.groups.size()) - 1 };
            if (std::any_of(have.begin(), have.end(), [&](const auto& t) { return t.guid == guid && t.param == p.index; })) row.reason = "Already mapped";
            else if (p.taken) row.reason = "Already automated";
            request.rows.push_back(std::move(row)); places.push_back({ guid, p.index });
        }
    }
    request.done = [this, places](const std::vector<int>& picked) {
        processor_.refreshHost();
        auto next = processor_.targets();
        for (int i : picked) processor_.map(next, processor_.shown, places[size_t(i)].first, places[size_t(i)].second);
        processor_.apply(next, picked.size() == 1 ? "Map parameter" : "Map parameters"); targets.scrollToEnd();
    };
    picker.open(std::move(request));
}

// ---- Layout ----

void CurveEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    const Point<float> a(badge.getX() + 6, badge.getBottom() - 9), b(badge.getX() + 14, badge.getY() + 9), c(badge.getRight() - 6, badge.getBottom() - 11);
    Path curve; curve.startNewSubPath(a); curve.quadraticTo(a.x + 6, a.y, b.x, b.y); curve.quadraticTo(b.x + 9, b.y, c.x, c.y);
    g.setColour(accent); g.strokePath(curve, PathStrokeType(2, PathStrokeType::curved, PathStrokeType::rounded));
    for (auto p : { a, b, c }) { g.setColour(accentDark); g.fillEllipse(Rectangle<float>(7, 7).withCentre(p)); g.setColour(solo); g.drawEllipse(Rectangle<float>(5.5f, 5.5f).withCentre(p), 1.6f); }
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("CURVE / SHAPER", 62, 9, 250, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("Moves controls with curves you draw", 62, 30, 300, 16, Justification::centredLeft);
}
void CurveEditor::paintOverChildren(Graphics& g) { // how loud the sidechain is, along the bottom of the threshold
    if (!threshold || picker.isVisible() || chooser.isVisible()) return;
    const auto r = threshold->getBounds().toFloat().reduced(4, 0);
    const float at = lane().threshold->convertTo0to1(jlimit(.001f, 1.f, level));
    g.setColour(level >= lane().threshold->get() ? solo : dim); g.fillRoundedRectangle(r.getX(), r.getBottom() - 4, r.getWidth() * at, 2, 1);
}
void CurveEditor::resized() {
    picker.setBounds(getLocalBounds()); chooser.setBounds(getLocalBounds());
    redoButton.setBounds(getWidth() - 76, 13, 62, 30); undoButton.setBounds(getWidth() - 144, 13, 62, 30);
    auto area = getLocalBounds().withTrimmedTop(68).reduced(14, 0).withTrimmedBottom(14);
    tabs.setBounds(area.removeFromTop(50)); area.removeFromTop(10);
    auto bar = area.removeFromTop(28); area.removeFromTop(8);
    const auto left = [&bar](Component& c, int w) { c.setBounds(bar.removeFromLeft(w)); bar.removeFromLeft(8); };
    const auto right = [&bar](Component& c, int w) { c.setBounds(bar.removeFromRight(w)); bar.removeFromRight(8); };
    left(tools, 190); left(shapes, 78); left(invert, 70);
    right(grid, 92); right(snap, 60); right(waveform, 92);
    // Two targets fit below. More room goes to the graph first.
    const int below = 2 * 28 + 8 + 10, list = jlimit(48 + RangeList::rowHeight + 1, 48 + RangeList::rowHeight * 4, (area.getHeight() - below) * 38 / 100);
    graph.setBounds(area.removeFromTop(area.getHeight() - below - list - 8)); area.removeFromTop(8);
    auto row = area.removeFromTop(28); area.removeFromTop(8);
    int shares = 0; for (int s : firstShares) shares += s;
    const int width = row.getWidth() + 8;
    for (size_t i = 0; i < first.size(); ++i) { const int w = i + 1 == first.size() ? row.getWidth() : width * firstShares[i] / shares - 8; first[i]->setBounds(row.removeFromLeft(w)); row.removeFromLeft(8); }
    row = area.removeFromTop(28); area.removeFromTop(10);
    volume.setBounds(row.removeFromRight(110)); row.removeFromRight(12);
    int count = int(second.size()); for (auto& c : second) { const int w = (row.getWidth() + 8) / count--; c->setBounds(row.removeFromLeft(w - 8)); row.removeFromLeft(8); }
    targets.setBounds(area);
}
