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
    grid(p), keyboard(p), arpLink(*p.arp, arp), scaleLink(*p.snap, scale), latchLink(*p.latch, latch) {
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
    setResizable(true, true);
    setResizeLimits(760, 470, 1600, 1000);
    setSize(880, 530);
    refresh();
    startTimerHz(30);
}
NoteEditor::~NoteEditor() { stopTimer(); setLookAndFeel(nullptr); }

void NoteEditor::chooseKey() {
    const auto now = notes.key();
    const int r = root.getSelectedId() - 1, s = scaleName.getSelectedId() - 1;
    if (r < 0 && s < 0) return;
    notes.setKey({ r >= 0 ? r : 0, s >= 0 ? ::notes::scales[s].mask : now ? now->mask : ::notes::scales[0].mask });
}
void NoteEditor::refresh() {
    grid.tick(); keyboard.tick();
    const auto key = notes.key();
    if (!root.isPopupActive()) root.setSelectedId(key ? key->root + 1 : 0, dontSendNotification);
    if (!scaleName.isPopupActive()) scaleName.setSelectedId(key ? ::notes::scaleNumber(key->mask) + 1 : 0, dontSendNotification);
    const bool a = notes.arp->get(), s = notes.snap->get();
    if (a != arpShown) { arpShown = a; for (auto* c : std::initializer_list<Component*> { &order, &rate, &start, &latch, &steps, &octaves, &swing, &gate, &grid }) c->setAlpha(a ? 1.f : .45f); for (auto& b : lanes) b.setAlpha(a ? 1.f : .45f); }
    if (s != scaleShown) { scaleShown = s; how.setAlpha(s ? 1.f : .45f); }
}

void NoteEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    for (int i = 0; i < 4; ++i) { g.setColour(i == 2 ? solo : accent); g.fillRoundedRectangle(badge.getX() + 6 + float(i) * 6, badge.getBottom() - 10 - float(i == 3 ? 1 : i) * 6, 5, 3.5f, 1.5f); }
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("NOTE / FX", 62, 9, 220, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("Arpeggio and scale", 62, 30, 260, 16, Justification::centredLeft);
    for (auto r : { getLocalBounds().withTrimmedTop(68).withTrimmedBottom(146).reduced(14, 0), getLocalBounds().withTop(getHeight() - 134).withTrimmedBottom(14).reduced(14, 0) }) {
        g.setColour(panel); g.fillRoundedRectangle(r.toFloat(), 8); g.setColour(border); g.drawRoundedRectangle(r.toFloat().reduced(.5f), 8, 1);
    }
}
void NoteEditor::resized() {
    auto top = getLocalBounds().withTrimmedTop(68).withTrimmedBottom(146).reduced(28, 12);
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
