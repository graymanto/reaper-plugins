#include "BandPanel.h"
using namespace juce;
using namespace theme;

BandPanel::BandPanel(DynEqProcessor& p, Graph& g) : processor(p), graph(g) {
    power.setTooltip("Switches this band on or off");
    power.onClick = [this] { if (auto* b = now()) DynEqProcessor::put(b->state, power.getToggleState() ? 2 : 1); };
    group.setTooltip("Bands in the same group share their frequency and Q, on any track of the project"); group.onClick = [this] { chooseGroup(); };
    remove.setTooltip("Removes this band, and any send that was made only for it. Delete does the same."); remove.onClick = [this] { if (band >= 0) { processor.remove(band); if (onSelect) onSelect(); } };
    source.setTooltip("What moves this band. Choose another track and the send is made for you."); source.onClick = [this] { chooseSource(); };
    listen.setTooltip("Plays only what this band hears, to find the right spot. Never in a render."); listen.onClick = [this] { processor.listen(processor.listeningTo() == band ? -1 : band); tick(); };
    fitButton.setTooltip("Sets the threshold to suit what is playing"); fitButton.onClick = [this] { fit(); };
    for (auto* c : std::initializer_list<Component*> { &power, &types, &meter, &group, &remove, &source, &listen, &fitButton }) addChildComponent(c);
}
BandPanel::~BandPanel() { processor.listen(-1); }
BandParameters* BandPanel::now() const { return band >= 0 ? &processor.bands[size_t(band)] : nullptr; }

void BandPanel::show() {
    band = processor.selected >= 0 && processor.bands[size_t(processor.selected)].used() ? processor.selected : -1;
    if (processor.listeningTo() >= 0 && processor.listeningTo() != band) processor.listen(band); // listening moves along
    for (auto* bar : { &freq, &gain, &q, &range, &ratio, &attack, &release }) bar->reset();
    for (auto* s : { &slope, &ears, &when }) s->reset();
    type = -1;
    if (auto* b = now()) {
        type = b->type->getIndex();
        const bool cut = type >= 3, bell = type == 0;
        const auto bar = [this](std::unique_ptr<ValueBar>& to, RangedAudioParameter* p, const char* name, const char* tip) { addAndMakeVisible(*(to = std::make_unique<ValueBar>(*p, name, tip))); };
        bar(freq, b->freq, "Frequency", "Where in the sound this band works");
        if (cut) addAndMakeVisible(*(slope = std::make_unique<Segments>(StringArray { "12 dB", "24 dB", "48 dB" }, "How steeply it cuts, for each octave", [b](int n) { DynEqProcessor::put(b->slope, float(n)); })));
        else {
            bar(gain, b->gain, "Gain", "Turns this range up or down all the time");
            bar(q, b->q, "Q", bell ? "How narrow it is. Higher is narrower" : "How sharply it turns");
            bar(range, b->range, "Range", "The most that sound moves the gain. Below 0 turns it down");
            bar(ratio, b->ratio, "Ratio", "How strongly it moves past the threshold. At 2:1, half of what is over");
            bar(attack, b->attack, "Attack", "How fast it starts to move"); bar(release, b->release, "Release", "How long it takes to go back, for a fall of 20 dB");
            addAndMakeVisible(*(ears = std::make_unique<Segments>(StringArray { "Its range", "Everything" }, "Whether only this band's own frequencies move it, or all of the sound", [b](int n) { DynEqProcessor::put(b->ears, float(n)); })));
            addAndMakeVisible(*(when = std::make_unique<Segments>(StringArray { "Louder", "Quieter" }, "Whether it moves when the sound is louder than the threshold, or quieter", [b](int n) { DynEqProcessor::put(b->when, float(n)); })));
        }
    }
    const bool any = band >= 0, moves = any && type < 3;
    for (auto* c : std::initializer_list<Component*> { &power, &types, &group, &remove }) c->setVisible(any);
    for (auto* c : std::initializer_list<Component*> { &meter, &source, &listen, &fitButton }) c->setVisible(moves);
    resized(); tick(); repaint();
}
void BandPanel::tick() {
    if (const int n = processor.selected; n >= 0 && !processor.bands[size_t(n)].used()) processor.selected = -1; // undone, or removed elsewhere
    if (processor.selected != band || (now() && now()->type->getIndex() != type)) { show(); return; }
    auto* b = now();
    processor.otherInput = b && type < 3 ? b->hears->getIndex() - 1 : -1;
    if (!b) return;
    power.setToggleState(b->isOn(), dontSendNotification);
    const auto words = [](Button& t, const String& s) { if (t.getButtonText() != s) t.setButtonText(s); };
    words(group, b->group->get() > 0 ? "Group " + String(b->group->get()) : String("No group"));
    words(source, processor.sourceName(b->hears->getIndex()));
    listen.setToggleState(processor.listeningTo() == band, dontSendNotification);
    group.setToggleState(b->group->get() > 0, dontSendNotification);
    if (slope) slope->choose(b->slope->getIndex());
    if (ears) ears->choose(b->ears->getIndex());
    if (when) when->choose(b->when->getIndex());
    types.repaint(); meter.repaint();
}
void BandPanel::fit() { if (auto* b = now()) { if (graph.recent(band) < -75) graph.say("Play something first, so there is a level to fit to", true); else DynEqProcessor::put(b->threshold, graph.fitting(band)); } }
void BandPanel::chooseSource() {
    auto* b = now(); if (!b) return;
    processor.refreshHost();
    PopupMenu m; const SafePointer<BandPanel> safe(this); const int n = band, source_ = b->hears->getIndex();
    const auto pick = [safe, n](const String& track) { return [safe, n, track] { if (safe) { if (const auto wrong = safe->processor.hear(n, track); wrong.isNotEmpty()) safe->graph.say(wrong, true); safe->tick(); } }; };
    m.addItem("This track", true, source_ == 0, pick({}));
    const auto heard = source_ > 0 ? processor.link.listening(source_ - 1) : std::vector<ReaperLink::Track>();
    m.addSectionHeader("Another track");
    const auto tracks = processor.link.tracks();
    if (tracks.empty()) m.addItem(processor.link.connected() ? "There are no other tracks" : "This needs REAPER", false, false, nullptr);
    for (const auto& t : tracks) {
        PopupMenu::Item item(t.name + (t.feedsBack ? "  (hears this track)" : ""));
        item.setEnabled(!t.feedsBack).setTicked(std::any_of(heard.begin(), heard.end(), [&](const auto& h) { return h.guid == t.guid; })).setAction(pick(t.guid));
        if (!t.colour.isTransparent()) item.setColour(t.feedsBack ? dim : t.colour.interpolatedWith(theme::text, .35f));
        m.addItem(item);
    }
    PopupMenu inputs; // for sends made by hand
    for (int i = 0; i < eq::maxInputs; ++i) inputs.addItem("Pins " + String(3 + i * 2) + " and " + String(4 + i * 2) + ": " + processor.sourceName(i + 1), true, source_ == i + 1, [safe, b, i] { if (safe) { safe->processor.edit("Hear a sidechain input", [&] { DynEqProcessor::put(b->hears, float(i + 1)); safe->processor.releaseUnused(); }); safe->tick(); } });
    m.addSeparator(); m.addSubMenu("A sidechain input", inputs);
    m.setLookAndFeel(&getLookAndFeel());
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(source).withMinimumWidth(source.getWidth()));
}
void BandPanel::chooseGroup() {
    auto* b = now(); if (!b) return;
    PopupMenu m; const SafePointer<BandPanel> safe(this);
    for (int g = 0; g <= 16; ++g) m.addItem(g == 0 ? String("No group") : "Group " + String(g), true, b->group->get() == g, [safe, b, g] { if (safe) { DynEqProcessor::put(b->group, float(g)); safe->tick(); } });
    m.setLookAndFeel(&getLookAndFeel());
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(group));
}

void BandPanel::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(.5f);
    g.setColour(panel); g.fillRoundedRectangle(r, 6); g.setColour(border); g.drawRoundedRectangle(r, 6, 1);
    if (band < 0) {
        g.setColour(muted); g.setFont(font(14));
        g.drawText(processor.freeBand() == 0 ? "The settings of a band show here." : "Click a band to see its settings.", getLocalBounds(), Justification::centred);
        return;
    }
    const auto c = now()->isOn() ? lanes[size_t(band)] : dim;
    g.setColour(c); g.fillEllipse(14, 13, 24, 24); g.setColour(canvas); g.setFont(font(14, true)); g.drawText(String(band + 1), 14, 13, 24, 24, Justification::centred);
    g.setColour(theme::text); g.setFont(font(15, true)); g.drawText(now()->type->getCurrentChoiceName(), 48, 13, 86, 24, Justification::centredLeft);
    g.setColour(hairline); g.fillRect(1, 49, getWidth() - 2, 1);
    if (type >= 3) { g.setColour(muted); g.setFont(font(13.5f)); g.drawText("A cut stays where it is. Choose a bell or a shelf to let sound move it.", right, Justification::centred); }
    else { g.setColour(muted); g.setFont(font(13)); g.drawText("Hears", right.withHeight(28), Justification::centredLeft); g.setColour(hairline); g.fillRect(right.getX() - 13, 50, 1, getHeight() - 51); }
}
void BandPanel::resized() {
    auto area = getLocalBounds();
    auto head = area.removeFromTop(50).reduced(14, 11);
    power.setBounds(head.withTrimmedLeft(124).withWidth(36)); types.setBounds(head.withTrimmedLeft(172).withWidth(5 * 46));
    remove.setBounds(head.removeFromRight(74)); head.removeFromRight(8); group.setBounds(head.removeFromRight(88));
    area = area.reduced(14, 12);
    left = area.removeFromLeft(area.getWidth() * 31 / 100); area.removeFromLeft(26); right = area;
    const auto row = [](Rectangle<int> column, int n) { return column.withHeight(28).translated(0, n * 38); };
    if (freq) freq->setBounds(row(left, 0));
    if (gain) gain->setBounds(row(left, 1));
    if (q) q->setBounds(row(left, 2));
    if (slope) slope->setBounds(row(left, 1));
    auto a = row(right, 0); a.removeFromLeft(44);
    listen.setBounds(a.removeFromRight(68)); a.removeFromRight(8);
    if (ears) { ears->setBounds(a.removeFromRight(ears->width())); a.removeFromRight(8); }
    source.setBounds(a);
    auto m = row(right, 1);
    if (when) { when->setBounds(m.removeFromRight(when->width())); m.removeFromRight(8); }
    fitButton.setBounds(m.removeFromRight(44)); m.removeFromRight(8); meter.setBounds(m);
    auto bars = row(right, 2); int count = 4;
    for (auto* p : { range.get(), ratio.get(), attack.get(), release.get() }) if (p) { const int w = (bars.getWidth() + 8) / count--; p->setBounds(bars.removeFromLeft(w - 8)); bars.removeFromLeft(8); }
}

void BandPanel::Types::paint(Graphics& g) {
    auto* b = owner.now(); if (!b) return;
    const auto r = getLocalBounds().toFloat().reduced(.5f);
    g.setColour(canvas); g.fillRoundedRectangle(r, 5);
    for (int n = 0; n < 5; ++n) {
        const auto cell = Rectangle<int>(n * 46, 0, 46, getHeight()).toFloat(); const bool on = n == b->type->getIndex();
        if (on || n == hover) { g.setColour(on ? accentDark : control); g.fillRoundedRectangle(cell.reduced(1.5f), 4); }
        eq::Band shape; shape.type = eq::Type(n); shape.gain = 9; shape.q = n == 0 ? 1.6 : .7; shape.freq = n == 3 ? 160 : n == 4 ? 2400 : 632;
        Path p; for (float x = 0; x <= 28; x += 1) { const float y = cell.getCentreY() + (n < 3 ? 5.f : -4.f) - jmax(-12.f, float(eq::responseAt(shape, 20 * std::pow(1000, x / 28), 48000))) * (n < 3 ? 1.1f : .85f); if (x == 0) p.startNewSubPath(cell.getX() + 9, y); else p.lineTo(cell.getX() + 9 + x, y); }
        g.saveState(); g.reduceClipRegion(cell.toNearestInt().reduced(0, 4)); g.setColour(on ? accent : muted); g.strokePath(p, PathStrokeType(1.7f, PathStrokeType::curved)); g.restoreState();
    }
    g.setColour(border); g.drawRoundedRectangle(r, 5, 1);
}
void BandPanel::Types::mouseMove(const MouseEvent& e) { if (const int n = jlimit(0, 4, e.x / 46); n != hover) { hover = n; if (auto* b = owner.now()) setTooltip(b->type->choices[n]); repaint(); } }
void BandPanel::Types::mouseDown(const MouseEvent& e) { if (auto* b = owner.now()) { DynEqProcessor::put(b->type, float(jlimit(0, 4, e.x / 46))); owner.show(); } }

void BandPanel::Meter::paint(Graphics& g) {
    auto* b = owner.now(); if (!b) return;
    const auto r = getLocalBounds().toFloat().reduced(.5f); const auto c = lanes[size_t(owner.band)];
    const float level = owner.processor.level(owner.band), at = xOf(b->threshold->get()), moved = owner.processor.moved(owner.band);
    const bool below = b->when->getIndex() == 1;
    g.setColour(canvas); g.fillRoundedRectangle(r, 5);
    g.saveState(); { Path clip; clip.addRoundedRectangle(r, 5); g.reduceClipRegion(clip); }
    g.setColour(c.withAlpha(.07f)); if (below) g.fillRect(r.withRight(at)); else g.fillRect(r.withLeft(at)); // where it moves
    if (level > -80) { const float x = xOf(jmin(0.f, level)); g.setColour(c.withAlpha(.35f)); g.fillRect(r.withRight(x)); g.setColour(c); g.fillRect(x - 1, r.getY(), 2.f, r.getHeight()); }
    g.restoreState();
    g.setColour(isMouseOverOrDragging() || held ? accent : theme::text); g.fillRect(at - 1, r.getY() + 2, 2.f, r.getHeight() - 4);
    Path grip; grip.addTriangle(at - 5, r.getY() + 1, at + 5, r.getY() + 1, at, r.getY() + 7); g.fillPath(grip);
    g.setColour(border); g.drawRoundedRectangle(r, 5, 1);
    const auto words = b->range->get() == 0 ? String("Set a range to make it move") : std::abs(moved) > .05f ? (moved > 0 ? "+" : "") + String(moved, 1) + " dB" : String(below ? "Moves below " : "Moves above ") + String(b->threshold->get(), 1) + " dB";
    const float w = GlyphArrangement::getStringWidth(font(12.5f, true), words); const bool onLeft = at > float(getWidth()) / 2;
    g.setColour(std::abs(moved) > .05f ? theme::text : muted); g.setFont(font(12.5f, true));
    g.drawText(words, onLeft ? Rectangle<float>(10, 0, w + 4, float(getHeight())) : Rectangle<float>(float(getWidth()) - w - 14, 0, w + 4, float(getHeight())), Justification::centredLeft);
}
void BandPanel::Meter::mouseDown(const MouseEvent& e) { if (auto* b = owner.now()) { from = b->threshold->get(); if (std::abs(e.position.x - xOf(from)) > 9) from = (e.position.x - 8) / (float(getWidth()) - 16) * 80 - 80; held = false; } }
void BandPanel::Meter::mouseDrag(const MouseEvent& e) {
    auto* b = owner.now(); if (!b || !e.mouseWasDraggedSinceMouseDown()) return;
    if (!held) { held = true; b->threshold->beginChangeGesture(); }
    const float v = from + float(e.getDistanceFromDragStartX()) / (float(getWidth()) - 16) * 80 * (e.mods.isShiftDown() ? .2f : 1.f);
    b->threshold->setValueNotifyingHost(b->threshold->convertTo0to1(jlimit(-80.f, 0.f, v))); repaint();
}
void BandPanel::Meter::mouseUp(const MouseEvent&) { if (held) if (auto* b = owner.now()) b->threshold->endChangeGesture(); held = false; repaint(); }
