#include "ChordPanel.h"
using namespace juce;
using namespace theme;
using chords::Pad;

ChordPanel::ChordPanel(PadProcessor& p) : pads(p),
    voicing({ "Close", "Drop 2", "Drop 3", "Spread", "Shell" }, "Close: as near together as they go.\nDrop 2 and Drop 3: the second or third note from the top goes down an octave.\nSpread: every other note goes up an octave.\nShell: leaves the fifth out of a seventh chord.", [this](int n) { apply([n](Pad& q) { q.voicing = n; }, true); }),
    inversion({ "Root", "1st", "2nd", "3rd" }, "Which note is lowest. Used when Keep hands still is off, as that chooses for you.", [this](int n) { apply([n](Pad& q) { q.inversion = n; }, true); }),
    octave({ "-2", "-1", "0", "+1", "+2" }, "Moves this chord by octaves", [this](int n) { apply([n](Pad& q) { q.octave = n - 2; }, true); }) {
    for (int i = 0; i < 12; ++i) {
        auto& c = roots[size_t(i)];
        c.setTooltip("The note the chord is built on"); c.up = [this] { pads.hush(); };
        c.down = [this, i] { apply([i](Pad& q) { if (q.bass == q.root) q.bass = i; q.root = i; q.count = 0; }, true); };
        addAndMakeVisible(c);
    }
    for (int i = 0; i < chords::typeCount; ++i) {
        auto& c = kinds[size_t(i)];
        c.setTooltip(chords::types[size_t(i)].name); c.up = [this] { pads.hush(); };
        c.down = [this, i] { apply([i](Pad& q) { q.type = i; q.count = 0; }, true); };
        addAndMakeVisible(c);
    }
    bass.setTooltip("Adds a low note below the chord"); bass.onChange = [this] { const int n = bass.getSelectedId() - 2; apply([n](Pad& q) { q.bass = n; }, false); };
    learn.setTooltip("Then play the chord you want on this key"); learn.onClick = [this] { pads.learn(pads.learning() >= 0 ? -1 : pads.selected); };
    remove.setTooltip("Leaves this key without a chord"); remove.onClick = [this] { pads.change(pads.selected, {}, "Chord Pads: Remove chord"); };
    for (auto* c : std::initializer_list<Component*> { &voicing, &inversion, &octave, &bass, &learn, &remove }) addAndMakeVisible(c);
    for (auto* c : std::initializer_list<Component*> { &voicing, &inversion, &octave }) c->addMouseListener(this, false);
}
void ChordPanel::apply(const std::function<void(Pad&)>& f, bool listen) {
    auto p = pads.pad(pads.selected);
    if (!p.on()) p = chords::built(pads.selected, 0);
    f(p);
    pads.change(pads.selected, p);
    if (listen) pads.hear(pads.pad(pads.selected), pads.selected);
    tick();
}
void ChordPanel::tick() {
    const auto now = pads.settings(); const auto key = pads.key(); const int k = pads.selected;
    const bool same = seenChange == pads.changes() && seenPad == k && seenSet == pads.set() && seenKey == key && seenLearn == pads.learning() && seen.hands.still == now.hands.still && seen.hands.centre == now.hands.centre && seen.hands.transpose == now.hands.transpose;
    if (same || bass.isPopupActive()) return;
    seenChange = pads.changes(); seenPad = k; seenSet = pads.set(); seenKey = key; seenLearn = pads.learning(); seen = now;
    const auto& p = pads.pad(k);
    for (int i = 0; i < 12; ++i) roots[size_t(i)].set(chords::spell(i, key), p.root == i);
    for (int i = 0; i < chords::typeCount; ++i) kinds[size_t(i)].set(i == chords::maj ? "Major" : i == chords::min ? "Minor" : String(chords::types[size_t(i)].suffix), p.on() && !p.learned() && p.type == i);
    voicing.choose(p.voicing); inversion.choose(jmin(p.inversion, 3)); octave.choose(p.octave + 2);
    const bool built = p.on() && !p.learned();
    voicing.setEnabled(built); octave.setEnabled(built); bass.setEnabled(built); inversion.setEnabled(built && !now.hands.still);
    for (auto* c : std::initializer_list<Component*> { &voicing, &inversion, &octave, &bass }) c->setAlpha(c->isEnabled() ? 1.f : .4f);
    bass.clear(dontSendNotification); bass.addItem("No bass note", 1);
    for (int i = 0; i < 12; ++i) bass.addItem(String("Bass ") + chords::spell(i, key) + (i == p.root ? " (root)" : ""), i + 2);
    bass.setSelectedId(p.bass + 2, dontSendNotification);
    learn.setToggleState(pads.learning() >= 0, dontSendNotification); learn.setButtonText(pads.learning() >= 0 ? "Play it" : "Learn"); remove.setEnabled(p.on());
    title = p.on() ? String(chords::nameOf(p, key, now.hands.transpose)) : "No chord";
    if (p.on()) { StringArray names; for (int n : chords::play(p, now.hands)) names.add(chords::spell(n, key) + String(n / 12 - 1)); about = (p.learned() ? "As you played it: " : "") + names.joinIntoString("  "); }
    else about = "Choose one below, or press Learn and play it";
    repaint();
}
void ChordPanel::paint(Graphics& g) {
    auto r = getLocalBounds().removeFromTop(30);
    const auto badge = r.removeFromLeft(42).withSizeKeepingCentre(42, 24);
    g.setColour(canvas); g.fillRoundedRectangle(badge.toFloat(), 4); g.setColour(border); g.drawRoundedRectangle(badge.toFloat().reduced(.5f), 4, 1);
    g.setColour(muted); g.setFont(font(12.5f, true)); g.drawText(keyName(pads.selected), badge, Justification::centred);
    r.removeFromLeft(10);
    g.setColour(theme::text); g.setFont(font(20, true)); const int w = jmin(170, roundToInt(GlyphArrangement::getStringWidth(font(20, true), title)) + 14);
    g.drawText(title, r.removeFromLeft(w), Justification::centredLeft);
    r.removeFromRight(getWidth() - learn.getX() + 8);
    g.setColour(muted); g.setFont(font(13)); g.drawText(about, r, Justification::centredLeft);
    g.setFont(font(12)); const auto write = [&](const char* words, const Component& first) { g.drawText(words, 0, first.getY(), aside - 6, first.getHeight(), Justification::centredLeft); };
    write("Root", roots[0]); for (const auto& f : chords::families) write(f.name, kinds[size_t(f.types[0])]);
}
void ChordPanel::resized() {
    auto r = getLocalBounds(), line = r.removeFromTop(30);
    remove.setBounds(line.removeFromRight(74).reduced(0, 2)); line.removeFromRight(6); learn.setBounds(line.removeFromRight(66).reduced(0, 2));
    r.removeFromTop(8);
    auto bottom = r.removeFromBottom(26); r.removeFromBottom(10);
    const int count = int(std::size(chords::families)), high = (r.getHeight() - 6 - count * 5) / (count + 1);
    const auto row = [](Rectangle<int> l, auto* items, int n) { for (int i = 0; i < n; ++i) { const int w = (l.getWidth() + 5) / (n - i); items[i].setBounds(l.removeFromLeft(w - 5)); l.removeFromLeft(5); } };
    row(r.removeFromTop(high).withTrimmedLeft(aside), roots.data(), 12); r.removeFromTop(11);
    for (const auto& f : chords::families) {
        auto l = r.removeFromTop(high).withTrimmedLeft(aside); r.removeFromTop(5);
        for (int i = 0; i < 9; ++i) { const int w = (l.getWidth() + 5) / (9 - i); if (i < f.count) kinds[size_t(f.types[size_t(i)])].setBounds(l.removeFromLeft(w - 5)); else l.removeFromLeft(w - 5); l.removeFromLeft(5); }
    }
    bass.setBounds(bottom.removeFromRight(118)); bottom.removeFromRight(8);
    const int all = voicing.width() + inversion.width() + octave.width(), space = bottom.getWidth() - 16;
    voicing.setBounds(bottom.removeFromLeft(voicing.width() * space / all)); bottom.removeFromLeft(8);
    inversion.setBounds(bottom.removeFromLeft(inversion.width() * space / all)); bottom.removeFromLeft(8);
    octave.setBounds(bottom);
}

void NextList::tick() {
    const auto k = pads.workingKey();
    if (seenChange == pads.changes() && seenPad == pads.selected && seenSet == pads.set() && k == key) return;
    seenChange = pads.changes(); seenPad = pads.selected; seenSet = pads.set(); key = k;
    const auto& p = pads.pad(pads.selected);
    list = chords::suggest(p, key);
    after = p.on() ? "After " + String(chords::nameOf(p, key)) : "To start with";
    repaint();
}
int NextList::free() const {
    for (int k = pads.selected + (pads.pad(pads.selected).on() ? 1 : 0); k < 128; ++k) if (!isBlack(k) && !pads.pad(k).on()) return k;
    return -1;
}
String NextList::getTooltip() {
    const auto at = getMouseXYRelative(); const int r = rowAt(at);
    if (r < 0) return {};
    if (onPlus(at)) { const int k = free(); return k < 0 ? "Every key above is taken" : "Put it on " + keyName(k) + ", and carry on from there"; }
    return "Click to hear it, or drag it onto a key";
}
void NextList::paint(Graphics& g) {
    auto head = getLocalBounds().removeFromTop(24);
    g.setColour(theme::text); g.setFont(font(15, true)); g.drawText(after, head, Justification::centredLeft);
    const int number = notes::scaleNumber(key.mask);
    g.setColour(dim); g.setFont(font(12)); g.drawText(String(chords::spell(key.root, key)) + " " + (number >= 0 ? String(notes::scales[number].name).toLowerCase() : "own scale") + (pads.key() ? "" : ", by its chords"), head, Justification::centredRight);
    for (int i = 0; i < rows(); ++i) {
        const auto& s = list[size_t(i)];
        auto r = Rectangle<int>(0, top + i * high, getWidth(), high - 3);
        g.setColour(i == hovered ? raised : control); g.fillRoundedRectangle(r.toFloat(), 4);
        g.setColour(s.inKey ? lanes[0] : lanes[1]); g.fillRoundedRectangle(r.removeFromLeft(3).toFloat(), 1.5f);
        auto plus = r.removeFromRight(28);
        g.setColour(i == hovered && overPlus ? accent : i == hovered ? muted : dim); const auto c = plus.toFloat().getCentre();
        g.fillRect(Rectangle<float>(9, 1.5f).withCentre(c)); g.fillRect(Rectangle<float>(1.5f, 9).withCentre(c));
        r.removeFromLeft(9);
        g.setColour(theme::text); g.setFont(font(14, true)); g.drawText(chords::nameOf(s.pad, key), r.removeFromLeft(62), Justification::centredLeft);
        g.setColour(muted); g.setFont(font(12)); g.drawText(s.why, r, Justification::centredLeft);
    }
}
void NextList::mouseDown(const MouseEvent& e) {
    pressed = rowAt(e.getPosition());
    if (pressed < 0) return;
    const auto pad = list[size_t(pressed)].pad;
    pads.hear(pad);
    if (!onPlus(e.getPosition())) return;
    pressed = -1;
    if (const int k = free(); k >= 0) { pads.selected = k; if (k >= pads.first + PadKeys::shown) pads.first = jmin(96, pads.first + 12); pads.change(k, pad, "Chord Pads: Place chord"); }
}
void NextList::mouseDrag(const MouseEvent& e) {
    auto* box = DragAndDropContainer::findParentDragContainerFor(this);
    if (!box || pressed < 0 || pressed >= int(list.size()) || box->isDragAndDropActive() || e.getDistanceFromDragStart() < 6) return;
    pads.hush();
    box->startDragging(pack({ -1, list[size_t(pressed)].pad }), this, chip(String(chords::nameOf(list[size_t(pressed)].pad, key))));
}

Rectangle<float> NoteKeys::area(int k) const {
    int all = 0, before = 0; for (int p = low; p <= high; ++p) if (!isBlack(p)) { ++all; before += p < k; }
    const float w = float(getWidth()) / float(all), h = float(getHeight());
    return isBlack(k) ? Rectangle<float>(float(before) * w - w * .31f, 0, w * .62f, h * .6f) : Rectangle<float>(float(before) * w, 0, w, h).reduced(.75f, 0);
}
void NoteKeys::tick() {
    std::array<bool, 128> next; for (int p = 0; p < 128; ++p) next[size_t(p)] = pads.sounding(p);
    const auto s = pads.settings(); const auto n = chords::play(pads.pad(pads.selected), s.hands); const int c = s.hands.still ? s.hands.centre : -1;
    if (next == lit && n == chord && c == centre) return;
    lit = next; chord = n; centre = c; repaint();
}
void NoteKeys::paint(Graphics& g) {
    for (bool black : { false, true }) for (int p = low; p <= high; ++p) {
        if (isBlack(p) != black) continue;
        const auto r = area(p); const bool in = chord.has(p);
        g.setColour(lit[size_t(p)] ? accent : in ? accentDark.brighter(black ? .1f : .25f) : black ? workspace : raised); g.fillRoundedRectangle(r, 2.5f);
        if (black || in) { g.setColour(in ? accent : border); g.drawRoundedRectangle(r.reduced(.5f), 2.5f, 1); }
        if (p % 12 == 0) { g.setColour(lit[size_t(p)] ? workspace : dim); g.setFont(font(9.5f)); g.drawText("C" + String(p / 12 - 1), r.withTop(r.getBottom() - 13), Justification::centred, false); }
    }
    if (centre >= 0) { const auto r = area(centre); Path t; t.addTriangle(r.getCentreX() - 4, 0, r.getCentreX() + 4, 0, r.getCentreX(), 6); g.setColour(solo); g.fillPath(t); }
}
void NoteKeys::mouseDown(const MouseEvent& e) {
    int k = -1; for (bool black : { false, true }) for (int p = low; p <= high; ++p) if (isBlack(p) == black && area(p).contains(e.position)) k = p;
    if (k < 0) return;
    const int by = pads.transpose->get();
    chords::Notes n; for (int p : chord) if (p != k) n.add(p - by);
    if (!chord.has(k)) { if (chord.count >= chords::maxNotes) return; n.add(k - by); }
    const auto pad = chords::learn(n);
    pads.change(pads.selected, pad, "Chord Pads: Change notes");
    if (pad.on()) pads.hear(pad, pads.selected);
}
