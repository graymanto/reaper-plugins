#include "NotePicker.h"
using namespace juce;
using namespace theme;

Rectangle<float> NoteKeys::key(int pitch) const {
    int whites = 0, before = 0;
    for (int p = low; p <= high; ++p) if (!black(p)) { ++whites; before += p < pitch; }
    const float w = float(getWidth()) / float(whites), h = float(getHeight());
    if (black(pitch)) return { float(before) * w - w * .33f, 0, w * .66f, h * .6f };
    return Rectangle<float>(float(before) * w, 0, w, h).reduced(.75f, 0);
}
int NoteKeys::noteAt(Point<float> at) const {
    for (bool blacks : { true, false }) for (int p = low; p <= high; ++p) if (black(p) == blacks && key(p).expanded(blacks ? 0.f : 1.f, 0).contains(at)) return p;
    return -1;
}
void NoteKeys::tick(const std::bitset<128>& heard) {
    bool changed = false;
    for (size_t i = 0; i < 128; ++i) { const int was = glow[i]; if (heard[i]) glow[i] = 6; else if (was > 0) --glow[i]; changed |= was != glow[i]; }
    if (const auto now = processor.filter().notes; now != seen) { seen = now; changed = true; }
    if (changed) repaint();
}
void NoteKeys::paint(Graphics& g) {
    for (bool blacks : { false, true }) for (int p = low; p <= high; ++p) {
        if (black(p) != blacks) continue;
        const auto r = key(p);
        const bool on = seen[size_t(p)];
        auto fill = on ? accent : blacks ? workspace : raised;
        if (glow[size_t(p)] > 0) fill = fill.interpolatedWith(solo, float(glow[size_t(p)]) / 6.f * (on ? .7f : .9f));
        if (p == hover) fill = fill.brighter(blacks ? .3f : .15f);
        g.setColour(fill); g.fillRoundedRectangle(r, 2.5f);
        if (blacks) { g.setColour(border); g.drawRoundedRectangle(r, 2.5f, 1); }
        if (p % 12 == 0 && r.getWidth() > 9) { g.setColour(on ? workspace : dim); g.setFont(font(10)); g.drawText(String(p / 12 - 1), r.withTop(r.getBottom() - 14), Justification::centred, false); }
    }
    if (hover >= 0) {
        const auto label = String(groove::noteName(hover)) + "  " + String(hover);
        const auto box = Rectangle<float>(66, 18).withCentre({ jlimit(33.f, float(getWidth()) - 33, key(hover).getCentreX()), float(getHeight()) - 10 });
        g.setColour(control); g.fillRoundedRectangle(box, 4); g.setColour(dim); g.drawRoundedRectangle(box.reduced(.5f), 4, 1);
        g.setColour(theme::text); g.setFont(font(12, true)); g.drawText(label, box, Justification::centred, false);
    }
}
void NoteKeys::mouseDown(const MouseEvent& e) {
    const int n = noteAt(e.position);
    dragging = n >= 0 && !e.mods.isPopupMenu();
    if (!dragging) return;
    turnOn = !processor.filter().notes[size_t(n)];
    mouseDrag(e);
}
void NoteKeys::mouseDrag(const MouseEvent& e) {
    const int n = noteAt(e.position);
    if (!dragging || n < 0) return;
    hover = n;
    auto f = processor.filter(); f.notes.set(size_t(n), turnOn); processor.setFilter(f);
    seen = f.notes;
    repaint();
}
void NoteKeys::mouseUp(const MouseEvent&) { if (std::exchange(dragging, false)) processor.finishEdit("Choose notes", false); }

NotePicker::NotePicker(GrooveProcessor& p) : processor(p), keys(p) {
    channel.addItem("All channels", 1);
    for (int i = 1; i <= 16; ++i) channel.addItem("Channel " + String(i), i + 1);
    channel.setTooltip("Changes notes on one MIDI channel only");
    channel.onChange = [this] { auto f = processor.filter(); if (const int c = channel.getSelectedId() - 1; c >= 0 && c != f.channel) { f.channel = c; processor.setFilter(f); processor.finishEdit("Choose channel", false); } };
    learn.setClickingTogglesState(true); learn.setTooltip("Adds the notes you play, or that the track plays, until you click it again");
    everything.setTooltip("Applies the groove to every note again"); everything.onClick = [this] { close(); auto f = processor.filter(); if (f.notes.any()) { f.notes.reset(); processor.setFilter(f); processor.finishEdit("Choose notes", false); } };
    takeThese.setClickingTogglesState(true); takeThese.setToggleState(true, dontSendNotification); takeThese.setTooltip("Take from item listens to these notes only.\nOff, it uses every note in the item. Audio items are always used whole.");
    for (auto* c : std::initializer_list<Component*> { &channel, &learn, &everything, &takeThese, &keys }) addAndMakeVisible(c);
}
String NotePicker::describe(const groove::Filter& f) {
    String words = "All notes";
    if (const auto n = int(f.notes.count()); n > 3) words = String(n) + " notes";
    else if (n > 0) { StringArray names; for (int p = 0; p < 128; ++p) if (f.notes[size_t(p)]) names.add(String(groove::noteName(p))); words = names.joinIntoString(", "); }
    return f.channel > 0 ? words + ", ch " + String(f.channel) : words;
}
void NotePicker::tick() {
    const auto heard = processor.heard();
    if (learn.getToggleState() && isVisible()) {
        auto f = processor.filter();
        if (const auto with = f.notes | heard; with != f.notes) { f.notes = with; processor.setFilter(f); processor.finishEdit("Learn notes", false); }
    }
    keys.tick(heard);
    const auto f = processor.filter();
    if (!channel.isPopupActive()) channel.setSelectedId(f.channel + 1, dontSendNotification);
    everything.setEnabled(f.notes.any()); takeThese.setEnabled(f.any());
    const String next = learn.getToggleState() ? "Play the notes to add" : f.notes.none() ? "Click the notes to change, or Learn them" : "The other notes are left as they are";
    if (next != hint) { hint = next; repaint(); }
}
void NotePicker::paint(Graphics& g) { g.setColour(learn.getToggleState() ? warning : dim); g.setFont(font(12.5f)); g.drawText(hint, hintArea, Justification::centredLeft); }
void NotePicker::resized() {
    auto area = getLocalBounds(), row = area.removeFromTop(26);
    channel.setBounds(row.removeFromLeft(118)); row.removeFromLeft(8); learn.setBounds(row.removeFromLeft(62)); row.removeFromLeft(8); everything.setBounds(row.removeFromLeft(76)); row.removeFromLeft(12);
    takeThese.setBounds(row.removeFromRight(118)); row.removeFromRight(8); hintArea = row;
    area.removeFromTop(8); keys.setBounds(area);
}
