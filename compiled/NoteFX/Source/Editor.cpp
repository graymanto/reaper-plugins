#include "Editor.h"
using namespace juce;
using namespace theme;

ValueBar::ValueBar(RangedAudioParameter& p, String n, const String& tip) : parameter(p), name(std::move(n)), attachment(p, [this](float v) { now = parameter.convertTo0to1(v); repaint(); }) {
    setTooltip(tip + "\nDrag, hold Shift for fine control, double-click to reset.");
    setMouseCursor(MouseCursor::LeftRightResizeCursor);
    attachment.sendInitialUpdate();
}
void ValueBar::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(.5f);
    g.setColour(canvas); g.fillRoundedRectangle(r, 5);
    if (now > 0) { g.saveState(); Path clip; clip.addRoundedRectangle(r, 5); g.reduceClipRegion(clip); g.setColour(accentDark); g.fillRect(r.withWidth(r.getWidth() * now)); g.restoreState(); }
    g.setColour(isMouseOverOrDragging() ? dim : border); g.drawRoundedRectangle(r, 5, 1);
    const auto inner = getLocalBounds().reduced(9, 0);
    g.setColour(muted); g.setFont(font(13)); g.drawText(name, inner, Justification::centredLeft);
    g.setColour(theme::text); g.setFont(font(13, true)); g.drawText(parameter.getCurrentValueAsText() + parameter.getLabel(), inner, Justification::centredRight);
}
void ValueBar::mouseDown(const MouseEvent&) { from = now; attachment.beginGesture(); }
void ValueBar::mouseDrag(const MouseEvent& e) {
    if (!e.mouseWasDraggedSinceMouseDown()) return;
    attachment.setValueAsPartOfGesture(parameter.convertFrom0to1(jlimit(0.f, 1.f, from + float(e.getDistanceFromDragStartX()) / float(getWidth()) * (e.mods.isShiftDown() ? .2f : 1.f))));
}
void ValueBar::mouseDoubleClick(const MouseEvent&) { attachment.setValueAsCompleteGesture(parameter.convertFrom0to1(parameter.getDefaultValue())); }

void Switch::paintButton(Graphics& g, bool over, bool) {
    const bool on = getToggleState();
    const auto track = Rectangle<float>(0, float(getHeight()) / 2 - 9, 32, 18).reduced(.5f);
    g.setColour(on ? accentDark : canvas); g.fillRoundedRectangle(track, 9);
    g.setColour(on ? accent.withAlpha(over ? 1.f : .7f) : over ? dim : border); g.drawRoundedRectangle(track, 9, 1);
    g.setColour(on ? accent : dim); g.fillEllipse(Rectangle<float>(11, 11).withCentre({ on ? track.getRight() - 9 : track.getX() + 9, track.getCentreY() }));
    g.setColour(on ? theme::text : muted); g.setFont(font(15, true)); g.drawText(getButtonText(), getLocalBounds().withTrimmedLeft(42), Justification::centredLeft);
}

void Tab::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(.5f);
    const bool on = parameter.get(), over = isMouseOver();
    g.setColour(selected ? raised : over ? control : panel); g.fillRoundedRectangle(r, 5);
    g.setColour(selected ? dim : border); g.drawRoundedRectangle(r, 5, 1);
    const auto dot = Rectangle<float>(9, 9).withCentre({ 14, r.getCentreY() });
    if (on) { g.setColour(accent.withAlpha(.2f)); g.fillEllipse(dot.expanded(3)); g.setColour(accent); g.fillEllipse(dot); }
    else { g.setColour(over ? muted : dim); g.drawEllipse(dot.reduced(.75f), 1.5f); }
    g.setColour(on || selected ? theme::text : muted); g.setFont(font(13.5f, true)); g.drawText(name, getLocalBounds().withTrimmedLeft(26).withTrimmedRight(4), Justification::centredLeft);
}
void Tab::mouseUp(const MouseEvent& e) {
    if (!contains(e.getPosition()) || e.mods.isPopupMenu()) return;
    if (e.getMouseDownX() < 25) { parameter.beginChangeGesture(); parameter = !parameter.get(); parameter.endChangeGesture(); }
    else if (chosen) chosen();
}

namespace {
struct Preset { const char* name; std::array<int, notes::maxVoices> steps, semitones; };
constexpr Preset presets[] {
    { "Octave", { 7 }, { 12 } }, { "Fifth", { 4 }, { 7 } }, { "Fifth and octave", { 4, 7 }, { 7, 12 } }, { "Triad", { 2, 4 }, { 4, 7 } },
    { "Minor triad", {}, { 3, 7 } }, { "Seventh", { 2, 4, 6 }, { 4, 7, 11 } }, { "Minor seventh", {}, { 3, 7, 10 } }, { "Dominant seventh", {}, { 4, 7, 10 } },
    { "Ninth", { 2, 4, 6, 8 }, { 4, 7, 11, 14 } }, { "Minor ninth", {}, { 3, 7, 10, 14 } }, { "Added ninth", { 2, 4, 8 }, { 4, 7, 14 } }, { "Sixth", { 2, 4, 5 }, { 4, 7, 9 } },
    { "Suspended second", { 1, 4 }, { 2, 7 } }, { "Suspended fourth", { 3, 4 }, { 5, 7 } }, { "Fourths", { 3, 6, 9 }, { 5, 10, 15 } }, { "Open triad", { 4, 9 }, { 7, 16 } } };
}

void KeyboardView::tick() {
    std::array<bool, 128> next;
    for (int p = 0; p < 128; ++p) next[size_t(p)] = processor.sounding(p);
    const auto nextKey = processor.key();
    const bool nextOn = processor.snap->get();
    if (next == lit && nextKey == key && nextOn == on) return;
    lit = next; key = nextKey; on = nextOn;
    repaint();
}
void KeyboardView::paint(Graphics& g) {
    const auto black = [](int p) { const int n = p % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; };
    int whites = 0;
    for (int p = low; p <= high; ++p) whites += !black(p);
    const float w = float(getWidth()) / float(whites), h = float(getHeight());
    for (bool blacks : { false, true }) {
        int white = 0;
        for (int p = low; p <= high; ++p) {
            if (black(p) != blacks) { if (!black(p)) ++white; continue; }
            const auto r = blacks ? Rectangle<float>(float(white) * w - w * .31f, 0, w * .62f, h * .6f) : Rectangle<float>(float(white++) * w, 0, w, h).reduced(.75f, 0);
            const bool inKey = on && key && key->has(p), isRoot = inKey && (p - key->root) % 12 == 0;
            auto fill = blacks ? workspace : raised;
            if (on && key) fill = inKey ? blacks ? accentDark : accentDark.brighter(.12f) : blacks ? workspace : control;
            if (lit[size_t(p)]) fill = accent;
            g.setColour(fill); g.fillRoundedRectangle(r, 2.5f);
            if (blacks) { g.setColour(border); g.drawRoundedRectangle(r, 2.5f, 1); }
            if (isRoot) { g.setColour(lit[size_t(p)] ? workspace : accent); g.fillEllipse(Rectangle<float>(5, 5).withCentre({ r.getCentreX(), r.getBottom() - 8 })); }
        }
    }
}

NoteEditor::NoteEditor(NoteProcessor& p) : AudioProcessorEditor(p), notes(p),
    steps(*p.steps, "Steps", "How many steps before the pattern starts again"), octaves(*p.octaves, "Octaves", "Repeats the notes this many octaves up"),
    swing(*p.swing, "Swing", "Plays every second step later"), gate(*p.gate, "Length", "Scales the length of every step"),
    grid(p), keyboard(p), view(p),
    odds(*p.odds, "Notes that play", "How many of the notes get through"), vary(*p.vary, "Vary velocity", "Makes some notes louder and some quieter, by up to this much"), bars(*p.bars, "Pattern of bars", "How many bars before the pattern of bars starts again"),
    invert(*p.invert, "Inversion", "Moves this many of the lowest notes up an octave"), added(*p.added, "Added notes", "How loud the added notes are, against the key you play"),
    gap(*p.gap, "Time between notes", "How long each note of the chord waits for the one before"), fade(*p.fade, "Fade", "How much quieter the last note is than the first"),
    echoes(*p.echoes, "Echoes", "How many times a note comes back"), keep(*p.keep, "Level", "How loud each echo is, against the one before"), echoShift(*p.echoShift, "Shift", "Moves each echo along the scale, or in semitones when Scale is off"),
    arpLink(*p.arp, arp), scaleLink(*p.snap, scale), latchLink(*p.latch, latch) {
    setLookAndFeel(&look);
    const auto choice = [this](ComboBox& box, AudioParameterChoice& parameter, const String& tip) {
        box.addItemList(parameter.choices, 1); box.setTooltip(tip);
        choices.push_back(std::make_unique<ComboBoxParameterAttachment>(parameter, box));
        addAndMakeVisible(box);
    };
    choice(order, *p.order, "The order the held notes play in");
    choice(rate, *p.rate, "The length of a step");
    choice(start, *p.start, "With the song: a step always falls in the same place in the bar.\nWith the first note: the pattern starts again when you play.");
    choice(how, *p.how, "What happens to a note outside the scale");
    choice(source, *p.source, "Project: one key, shared by every Note FX in the project and saved with it.\nOwn: a key for this one alone.");
    root.setTooltip("The key"); scaleName.setTooltip("The scale");
    for (int i = 0; i < 12; ++i) root.addItem(::notes::noteNames[i], i + 1);
    for (int i = 0; i < ::notes::scaleCount; ++i) scaleName.addItem(::notes::scales[i].name, i + 1);
    root.setTextWhenNothingSelected("Key"); scaleName.setTextWhenNothingSelected("Choose a scale for the project");
    root.onChange = scaleName.onChange = [this] { chooseKey(); };
    latch.setTooltip("Keeps playing after you let go, until the next chord");
    latch.setClickingTogglesState(true);
    arp.setTooltip("Plays held notes one after another. Off, notes pass straight through."); scale.setTooltip("Keeps every note in the key");
    for (auto* c : std::initializer_list<Component*> { &root, &scaleName, &latch, &arp, &scale, &steps, &octaves, &swing, &gate, &grid, &keyboard }) addAndMakeVisible(c);
    for (int i = 0; i < StepGrid::laneCount; ++i) {
        auto& b = lanes[size_t(i)];
        b.setButtonText(StepGrid::laneName(StepGrid::Lane(i))); b.setRadioGroupId(1); b.setClickingTogglesState(true);
        b.onClick = [this, i] { if (lanes[size_t(i)].getToggleState()) grid.show(StepGrid::Lane(i)); };
        addAndMakeVisible(b);
    }
    lanes[0].setToggleState(true, dontSendNotification);

    choice(who, *p.who, "Whole chords: notes played together play or drop out together.\nEach note: every note takes its own chance.");
    choice(chordSteps, *p.chordSteps, "Steps of the scale: the chord changes shape to stay in the key, or in C major if no key is set.\nSemitones: every key plays the same shape.");
    choice(way, *p.way, "The order the notes of a chord play in");
    choice(echoTime, *p.echoTime, "The time between echoes");
    preset.setTextWhenNothingSelected("Your own chord"); preset.setTooltip("Common chords"); preset.onChange = [this] { choosePreset(); };
    addAndMakeVisible(preset);
    const auto link = [this](AudioParameterBool& parameter, Button& b, const String& tip) { b.setTooltip(tip); addAndMakeVisible(b); switches.push_back(std::make_unique<ButtonParameterAttachment>(parameter, b)); };
    link(*p.chance, chance, "Lets only some notes through"); link(*p.chord, chord, "Adds notes to every key you play"); link(*p.strum, strum, "Spreads the notes of a chord out in time"); link(*p.echo, echo, "Repeats notes, each time quieter");
    for (auto* c : std::initializer_list<Component*> { &view, &odds, &vary, &bars, &invert, &added, &gap, &fade, &echoes, &keep, &echoShift }) addAndMakeVisible(c);
    pages = { std::vector<Component*> { &chance, &who, &odds, &vary, &bars }, { &chord, &preset, &chordSteps, &invert, &added }, { &arp, &order, &rate, &start, &latch, &steps, &octaves, &swing, &gate, &grid }, { &strum, &way, &gap, &fade }, { &echo, &echoTime, &echoes, &keep, &echoShift } };
    for (auto& b : lanes) pages[ModuleView::arpeggio].push_back(&b);
    AudioParameterBool* const on[] { p.chance, p.chord, p.arp, p.strum, p.echo };
    const char* const names[] { "Chance", "Chord", "Arpeggio", "Strum", "Echo" };
    for (int i = 0; i < ModuleView::moduleCount; ++i) {
        auto& t = tabs[size_t(i)] = std::make_unique<Tab>(*on[i], names[i]);
        t->chosen = [this, i] { show(ModuleView::Module(i)); };
        addAndMakeVisible(*t);
    }
    show(ModuleView::Module(p.page.load()));
    setResizable(true, true);
    setResizeLimits(760, 470, 1600, 1000);
    setSize(880, 530);
    refresh();
    startTimerHz(30);
}
NoteEditor::~NoteEditor() { stopTimer(); setLookAndFeel(nullptr); }

void NoteEditor::show(ModuleView::Module m) {
    if (m == page) return;
    page = m; notes.page = m;
    for (int i = 0; i < ModuleView::moduleCount; ++i) {
        for (auto* c : pages[size_t(i)]) c->setVisible(i == m);
        tabs[size_t(i)]->selected = i == m; tabs[size_t(i)]->repaint();
    }
    view.setVisible(m != ModuleView::arpeggio); view.show(m);
    repaint();
}
void NoteEditor::choosePreset() {
    const int id = preset.getSelectedId();
    if (id <= 0) return;
    const auto& chosen = notes.chordSteps->getIndex() == 0 ? presets[id - 1].steps : presets[id - 1].semitones;
    for (size_t i = 0; i < chosen.size(); ++i) { auto* v = notes.voices[i]; if (v->get() == chosen[i]) continue; v->beginChangeGesture(); *v = chosen[i]; v->endChangeGesture(); }
}

void NoteEditor::chooseKey() {
    const auto now = notes.key();
    const int r = root.getSelectedId() - 1, s = scaleName.getSelectedId() - 1;
    if (r < 0 && s < 0) return;
    notes.setKey({ r >= 0 ? r : 0, s >= 0 ? ::notes::scales[s].mask : now ? now->mask : ::notes::scales[0].mask });
}
void NoteEditor::refresh() {
    grid.tick(); keyboard.tick(); view.tick();
    if (int(page) != notes.page.load()) show(ModuleView::Module(notes.page.load())); // a preset or an undo
    if (!preset.isPopupActive()) {
        const bool inScale = notes.chordSteps->getIndex() == 0;
        std::array<int, ::notes::maxVoices> now; for (size_t i = 0; i < now.size(); ++i) now[i] = notes.voices[i]->get();
        if (preset.getNumItems() == 0 || presetsInScale != inScale) { presetsInScale = inScale; preset.clear(dontSendNotification); for (int i = 0; i < int(std::size(presets)); ++i) if (!inScale || presets[i].steps[0] != 0) preset.addItem(presets[i].name, i + 1); }
        int id = 0; for (int i = 0; i < int(std::size(presets)); ++i) if ((inScale ? presets[i].steps : presets[i].semitones) == now) id = i + 1;
        preset.setSelectedId(id, dontSendNotification);
    }
    const auto key = notes.key();
    if (!root.isPopupActive()) root.setSelectedId(key ? key->root + 1 : 0, dontSendNotification);
    if (!scaleName.isPopupActive()) scaleName.setSelectedId(key ? ::notes::scaleNumber(key->mask) + 1 : 0, dontSendNotification);
    const bool on[] { notes.chance->get(), notes.chord->get(), notes.arp->get(), notes.strum->get(), notes.echo->get() };
    const auto dimmed = [](Component& c, bool lit) { const float a = lit ? 1.f : .45f; if (!approximatelyEqual(c.getAlpha(), a)) c.setAlpha(a); };
    for (size_t i = 0; i < pages.size(); ++i) for (size_t c = 1; c < pages[i].size(); ++c) dimmed(*pages[i][c], on[i]);
    dimmed(view, on[page]); dimmed(how, notes.snap->get());
}

void NoteEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    for (int i = 0; i < 4; ++i) { g.setColour(i == 2 ? solo : accent); g.fillRoundedRectangle(badge.getX() + 6 + float(i) * 6, badge.getBottom() - 10 - float(i == 3 ? 1 : i) * 6, 5, 3.5f, 1.5f); }
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("NOTE / FX", 62, 9, 130, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("Plays with your notes", 62, 30, 140, 16, Justification::centredLeft);
    for (auto r : { mainPanel(), getLocalBounds().withTop(getHeight() - 134).withTrimmedBottom(14).reduced(14, 0) }) {
        g.setColour(panel); g.fillRoundedRectangle(r.toFloat(), 8); g.setColour(border); g.drawRoundedRectangle(r.toFloat().reduced(.5f), 8, 1);
    }
}
void NoteEditor::resized() {
    auto strip = getLocalBounds().withHeight(55).withTrimmedLeft(206).withTrimmedRight(14).withSizeKeepingCentre(getWidth() - 220, 30);
    strip = strip.removeFromRight(jmin(strip.getWidth(), 590));
    for (size_t i = 0; i < tabs.size(); ++i) { const int w = (strip.getWidth() + 6) / int(tabs.size() - i); tabs[i]->setBounds(strip.removeFromLeft(w - 6)); strip.removeFromLeft(6); }
    // A switch and lists, a row of bars, then the picture. The arpeggio adds its own buttons.
    const auto lay = [this](std::initializer_list<Component*> lists, std::initializer_list<Component*> bars_, Button& power) {
        auto area = mainPanel().reduced(14, 12), line = area.removeFromTop(28);
        power.setBounds(line.removeFromLeft(130));
        const auto fill = [](Rectangle<int> r, std::initializer_list<Component*> items) { int left = int(items.size()); for (auto* c : items) { const int w = (r.getWidth() + 8) / left--; c->setBounds(r.removeFromLeft(w - 8)); r.removeFromLeft(8); } };
        fill(line, lists); area.removeFromTop(8); fill(area.removeFromTop(26), bars_); area.removeFromTop(12);
        view.setBounds(area);
    };
    lay({ &who }, { &odds, &vary, &bars }, chance); lay({ &preset, &chordSteps }, { &invert, &added }, chord); lay({ &way }, { &gap, &fade }, strum); lay({ &echoTime }, { &echoes, &keep, &echoShift }, echo);

    auto top = mainPanel().reduced(14, 12);
    auto row = top.removeFromTop(28);
    arp.setBounds(row.removeFromLeft(130));
    latch.setBounds(row.removeFromRight(70)); row.removeFromRight(8);
    const int each = (row.getWidth() - 16) / 3;
    order.setBounds(row.removeFromLeft(each)); row.removeFromLeft(8); rate.setBounds(row.removeFromLeft(each)); row.removeFromLeft(8); start.setBounds(row);
    top.removeFromTop(8);
    row = top.removeFromTop(26);
    const int bar = (row.getWidth() - 24) / 4;
    for (auto* c : { &steps, &octaves, &swing, &gate }) { c->setBounds(row.removeFromLeft(bar)); row.removeFromLeft(8); }
    top.removeFromTop(12);
    auto side = top.removeFromLeft(84); top.removeFromLeft(12);
    const int h = jmin(32, (side.getHeight() - 5 * 5) / 6);
    for (auto& b : lanes) { b.setBounds(side.removeFromTop(h)); side.removeFromTop(5); }
    grid.setBounds(top);
    auto bottom = getLocalBounds().withTop(getHeight() - 134).withTrimmedBottom(14).reduced(28, 12);
    row = bottom.removeFromTop(28);
    scale.setBounds(row.removeFromLeft(130));
    how.setBounds(row.removeFromRight(130)); row.removeFromRight(8);
    source.setBounds(row.removeFromLeft(100)); row.removeFromLeft(8); root.setBounds(row.removeFromLeft(74)); row.removeFromLeft(8); scaleName.setBounds(row.removeFromLeft(jmin(240, row.getWidth())));
    bottom.removeFromTop(10);
    keyboard.setBounds(bottom);
}
