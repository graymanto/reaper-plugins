#include "Editor.h"
using namespace juce;
using namespace theme;
using Shows = WriterProcessor::Shows;

namespace { int widthOf(const String& s, float size, bool bold = false) { return int(std::ceil(GlyphArrangement::getStringWidth(font(size, bold), s))); } }

// ---- The chain ----

std::vector<ChainView::Chip> ChainView::chips() const {
    std::vector<Chip> out; const auto& list = writer.view().effects;
    const int arrow = 22, height = 30, y = (getHeight() - height) / 2, own = 104;
    std::vector<int> widths; int all = own; for (const auto& e : list) { widths.push_back(jlimit(70, 180, widthOf(e.name, 13.5f, true) + 38)); all += widths.back() + arrow; }
    // The nearest ones matter most. Those that don't fit are counted at the start.
    size_t first = 0; while (first < list.size() && all + (first ? 44 + arrow : 0) > getWidth()) all -= widths[first++] + arrow;
    int x = 0;
    if (first) { out.push_back({ { x, y, 44, height }, -2 }); x += 44 + arrow; }
    for (size_t i = first; i < list.size(); ++i) { out.push_back({ { x, y, widths[i], height }, int(i) }); x += widths[i] + arrow; }
    out.push_back({ { x, y, own, height }, -1 });
    return out;
}
int ChainView::at(Point<int> p) const { for (const auto& c : chips()) if (c.effect >= 0 && c.area.contains(p)) return c.effect; return -1; }
String ChainView::getTooltip() {
    const int n = at(getMouseXYRelative()); const auto& list = writer.view().effects;
    if (n < 0 || size_t(n) >= list.size()) return "The effects that the MIDI passes on its way to MIDI Writer. What they make is what it writes.";
    const auto& e = list[size_t(n)];
    return e.name + (e.switchedOff ? "\nOff, because its notes are written. MIDI Writer switches it on by itself to preview or write again, and Clear switches it back on." : e.on ? "" : "\nSwitched off") + "\nClick to open it.";
}
void ChainView::mouseDown(const MouseEvent& e) { if (const int n = at(e.getPosition()); n >= 0) writer.link.show(writer.view().effects[size_t(n)]); }
void ChainView::paint(Graphics& g) {
    const auto& v = writer.view(); const auto list = chips();
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& [r, n] = list[i]; const auto f = r.toFloat().reduced(.5f);
        if (i > 0) { const float x = float(r.getX()) - 11, y = float(r.getCentreY()); Path p; p.startNewSubPath(x - 2.5f, y - 4); p.lineTo(x + 1.5f, y); p.lineTo(x - 2.5f, y + 4); g.setColour(dim); g.strokePath(p, PathStrokeType(1.5f)); }
        if (n == -2) { g.setColour(muted); g.setFont(font(13)); g.drawText("+" + String(int(v.effects.size() + 2 - list.size())), r, Justification::centred); continue; }
        if (n == -1) { g.setColour(accentDark); g.fillRoundedRectangle(f, 6); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(f, 6, 1); g.setColour(accent); g.setFont(font(13.5f, true)); g.drawText("MIDI Writer", r, Justification::centred); continue; }
        const auto& e = v.effects[size_t(n)];
        g.setColour(control.brighter(n == hovered ? .07f : 0.f)); g.fillRoundedRectangle(f, 6); g.setColour(border); g.drawRoundedRectangle(f, 6, 1);
        g.setColour(e.on ? accent : e.switchedOff ? warning : dim); const auto dot = Rectangle<float>(7, 7).withCentre({ f.getX() + 14, f.getCentreY() });
        if (e.on) g.fillEllipse(dot); else g.drawEllipse(dot.reduced(.75f), 1.5f);
        g.setColour(e.on ? theme::text : muted); g.setFont(font(13.5f, true)); g.drawText(e.name, r.withTrimmedLeft(25).withTrimmedRight(8), Justification::centredLeft, true);
    }
}

// ---- The notes ----

float NotesView::xOf(double beat) const { const auto& s = writer.view().target.span; return s.length() > 0 ? float((beat - s.from) / s.length()) * float(getWidth()) : 0; }
void NotesView::tick() { const double b = writer.beat(); const int x = b < 0 ? -1 : roundToInt(xOf(b)); if (x != drawnX) { for (int old : { drawnX, x }) if (old >= 0) repaint(old - 2, 0, 5, getHeight()); drawnX = x; } }
String NotesView::getTooltip() { const auto shows = writer.view().shows; return shows == Shows::nothing ? "" : shows == Shows::original ? "The notes that go into the effects" : "Green is what comes out of the effects. Grey is what goes in."; }
void NotesView::paint(Graphics& g) {
    const auto& v = writer.view(); const auto all = getLocalBounds().toFloat();
    g.setColour(canvas); g.fillRoundedRectangle(all, 5);
    Path clip; clip.addRoundedRectangle(all, 5); g.saveState(); g.reduceClipRegion(clip);
    const auto area = all.withTrimmedTop(float(ruler));
    if (!v.target) {
        const String title = !v.inReaper ? "MIDI Writer works inside REAPER" : writer.asPlayed() ? "Play the song" : "Nothing to write yet";
        const String words = !v.inReaper ? "Put it on a track, after the effects that make the MIDI." : writer.asPlayed() ? "What comes out of the effects appears here, also what you play live. Then click Write."
            : "Select a MIDI item on this track. Or select a time range, for effects that play by themselves, such as Rhythm Patterns on the Chords track.";
        auto r = getLocalBounds().withSizeKeepingCentre(jmin(460, getWidth() - 40), 76);
        g.setColour(theme::text); g.setFont(font(17, true)); g.drawText(title, r.removeFromTop(26), Justification::centred);
        g.setColour(muted); g.setFont(font(13.5f)); g.drawFittedText(words, r, Justification::centredTop, 3);
        g.restoreState(); return;
    }
    g.setColour(panel); g.fillRect(all.withHeight(float(ruler)));
    // Bars. Not every number, if there are many.
    const float perBar = v.bars.size() > 1 ? (xOf(v.bars.back()) - xOf(v.bars.front())) / float(v.bars.size() - 1) : float(getWidth());
    int every = 1; while (perBar * float(every) < 34) every *= 2;
    for (size_t i = 0; i < v.bars.size(); ++i) {
        const int number = v.firstBar + int(i); const float x = std::max(0.f, xOf(v.bars[i])); const bool strong = (number - 1) % every == 0;
        if (!strong && perBar < 8) continue;
        g.setColour(strong ? border : hairline); g.fillRect(std::floor(x), strong ? 0.f : float(ruler), 1.f, float(getHeight()));
        if (strong || i == 0) { const float next = i + 1 < v.bars.size() ? xOf(v.bars[i + 1]) - x : 99.f; if (strong || next > 24) { g.setColour(muted); g.setFont(font(11)); g.drawText(String(number), int(x) + 5, 0, 40, ruler, Justification::centredLeft); } }
        if (perBar > 60 && i + 1 < v.bars.size()) for (int q = 1; v.bars[i] + q < v.bars[i + 1] - .01; ++q) { const float beat = xOf(v.bars[i] + q); g.setColour(hairline); if (beat > 0) g.fillRect(std::floor(beat), float(ruler), 1.f, float(getHeight())); }
    }
    for (const auto& m : v.missing) { // not played yet
        const auto r = Rectangle<float>::leftTopRightBottom(xOf(m.from), float(ruler), xOf(m.to), float(getHeight()));
        g.setColour(Colours::black.withAlpha(.18f)); g.fillRect(r);
        g.saveState(); g.reduceClipRegion(r.getSmallestIntegerContainer()); g.setColour(border.withAlpha(.35f)); for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 9) g.drawLine(x, r.getBottom(), x + r.getHeight(), r.getY(), 1); g.restoreState();
        if (r.getWidth() > 90) { g.setColour(muted); g.setFont(font(12)); g.drawText("Not played yet", r, Justification::centred); }
    }
    int low = 127, high = 0; for (const auto* part : { &v.original, &v.notes }) for (const auto& n : part->notes) { low = std::min(low, n.pitch); high = std::max(high, n.pitch); }
    if (low > high) {
        const bool playsItself = v.shows == Shows::original;
        const String words = playsItself ? "There are no notes here. That's fine for effects that play by themselves. Click Preview to see what they make." : v.shows == Shows::played ? "" : "No notes came out of the effects.";
        if (words.isNotEmpty()) { const auto r = area.toNearestInt().withSizeKeepingCentre(std::min(getWidth() - 20, widthOf(words, 13.5f) + 24), 28); g.setColour(canvas); g.fillRect(r); g.setColour(muted); g.setFont(font(13.5f)); g.drawFittedText(words, r.reduced(8, 0), Justification::centred, 2); }
    } else {
        while (high - low < 11) { high = std::min(127, high + 1); low = std::max(0, low - 1); } // never just one thick bar
        const float row = (area.getHeight() - 14) / float(high - low + 1), height = jlimit(2.f, 16.f, row - 1);
        const auto draw = [&](const writer::Part& part, bool result) {
            const Colour colour = !result ? dim : v.shows == Shows::old ? accent.withSaturation(.2f).withAlpha(.5f) : accent;
            for (const auto& n : part.notes) {
                const float x = xOf(n.start), w = std::max(2.f, xOf(n.end) - x - 1), y = area.getY() + 7 + float(high - n.pitch) * row + (row - height) * .5f;
                const Rectangle<float> r(x, y, w, height); const float strength = .45f + .55f * float(n.velocity) / 127.f;
                if (result) { g.setColour(colour.withMultipliedAlpha(strength)); g.fillRoundedRectangle(r, std::min(2.f, height * .3f)); }
                else if (v.shows == Shows::original) { g.setColour(muted.withAlpha(.35f + .5f * strength)); g.fillRoundedRectangle(r, std::min(2.f, height * .3f)); }
                else { g.setColour(colour.withAlpha(.35f)); g.fillRoundedRectangle(r, std::min(2.f, height * .3f)); }
            }
        };
        draw(v.original, false); if (v.shows != Shows::original) draw(v.notes, true);
    }
    if (drawnX >= 0) { g.setColour(theme::text.withAlpha(.8f)); g.fillRect(float(drawnX), 0.f, 1.f, float(getHeight())); }
    g.restoreState();
}

// ---- The window ----

WriterEditor::WriterEditor(WriterProcessor& p) : AudioProcessorEditor(p), writer(p), chain(p), notes(p),
    source({ "From the items", "As it was played" }, "From the items: runs the effects over your MIDI items by itself, in a moment.\nAs it was played: writes what was heard the last time the song played here, with what you played live and MIDI from other tracks.", [this](int n) { set(*writer.source, float(n)); }),
    place({ "In the item", "On another track" }, "In the item: as a new take. Your notes stay as the take before it, and the effects are switched off so they don't play twice.\nOn another track: as plain MIDI items on a track below. Nothing here changes.", [this](int n) { set(*writer.place, float(n)); }) {
    setLookAndFeel(&look);
    ring.setTooltip("Also writes what still sounds after the end of the item, such as echoes, up to four bars. The item gets longer for it, but never runs into the next one. Not for items that repeat.");
    ring.onClick = [this] { set(*writer.ring, ring.getToggleState() ? 1.f : 0.f); };
    preview.setTooltip("Shows what the effects make of these notes, without writing anything"); preview.onClick = [this] { say(writer.preview()); };
    write.onClick = [this] { say(writer.write()); };
    clear.setTooltip("Takes out what MIDI Writer wrote here, brings your notes back, and switches the effects on again. Notes you have changed since stay, as a take."); clear.onClick = [this] { say(writer.clear()); };
    write.setColour(TextButton::buttonColourId, accentDark); write.setColour(TextButton::textColourOffId, accent); write.setToggleState(true, dontSendNotification);
    for (auto* c : std::initializer_list<Component*> { &chain, &notes, &source, &place, &ring, &preview, &write, &clear }) addAndMakeVisible(c);
    setResizable(true, true); setResizeLimits(870, 400, 2000, 1200);
    setSize(880, 480);
    writer.look(); refresh();
    startTimerHz(30);
}
void WriterEditor::say(const WriterLink::Outcome& o) { message = o.words; messageGood = o.good; messageUntil = Time::getMillisecondCounter() + 9000; writer.look(); wait = 6; refresh(); repaint(); }
void WriterEditor::refresh() {
    source.choose(writer.source->getIndex()); place.choose(writer.place->getIndex()); ring.setToggleState(writer.ring->get(), dontSendNotification); // also after an undo
    notes.tick();
    if (auto o = std::exchange(writer.askedFor, {})) say(*o);
    if (message.isNotEmpty() && Time::getMillisecondCounter() > messageUntil) { message = {}; repaint(); }
    if (seen == writer.viewNumber()) return;
    seen = writer.viewNumber();
    const auto& v = writer.view(); bool off = false; for (const auto& e : v.effects) off = off || e.switchedOff;
    const bool any = bool(v.target);
    ring.setEnabled(!writer.asPlayed()); ring.setAlpha(writer.asPlayed() ? .45f : 1.f);
    preview.setEnabled(any && !writer.asPlayed()); write.setEnabled(any); clear.setEnabled(v.target.anyWritten || off);
    const bool again = any && v.target.allWritten;
    write.setButtonText(again ? "Write again" : "Write");
    write.setTooltip(again ? "Starts from your original notes again and replaces what was written, for when you have changed an effect" : "Writes what the effects make into REAPER, as ordinary MIDI you can edit");
    repaint(); chain.repaint(); notes.repaint();
}
String WriterEditor::advice(bool& warn) const {
    const auto& v = writer.view(); warn = true;
    if (!v.inReaper) return {};
    bool any = false, off = false; for (const auto& e : v.effects) { if (e.instrument) break; any = any || e.on || e.switchedOff; off = off || e.switchedOff; }
    if (v.effects.empty() || (!v.effects.empty() && v.effects[0].instrument)) return "Move MIDI Writer below the effects that make the MIDI, and above the instrument";
    if (!any) return "The effects above are switched off, so the notes come out as they went in";
    if (off && v.target.others > 0) return v.target.others == 1 ? "1 other MIDI item here isn't written, and plays without the effects" : String(v.target.others) + " other MIDI items here aren't written, and play without the effects";
    warn = false; return {};
}
void WriterEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    { const float x = badge.getX() + 8, y = badge.getY(); g.setColour(accent); g.fillRoundedRectangle(x, y + 8, 8, 4, 1.5f); g.fillRoundedRectangle(x + 6, y + 14, 12, 4, 1.5f); g.setColour(solo); g.fillRect(x, y + 24, 18.f, 2.f); } // notes, and a line under them
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("MIDI / WRITER", 62, 9, 170, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("Turns what the effects play into notes", 62, 30, 240, 16, Justification::centredLeft);
    bool warn = false; auto words = advice(warn); bool good = !warn;
    if (message.isNotEmpty()) { words = message; good = messageGood; }
    g.setColour(good ? accent : warning); g.setFont(font(13)); g.drawFittedText(words, Rectangle<int>::leftTopRightBottom(320, 8, getWidth() - 16, 48), Justification::centredRight, 2, 1.f);
    for (auto r : { chainArea(), notesArea(), bottom() }) { g.setColour(panel); g.fillRoundedRectangle(r.toFloat(), 8); g.setColour(border); g.drawRoundedRectangle(r.toFloat().reduced(.5f), 8, 1); }
    const auto& v = writer.view(); if (!v.target) return;
    auto r = caption();
    const String state = v.shows == Shows::written ? "Written" : v.shows == Shows::preview ? "Preview" : v.shows == Shows::old ? "Preview from before the last change" : v.shows == Shows::played ? "As it was played" : "Your notes";
    const bool lit = v.shows == Shows::written || v.shows == Shows::preview || v.shows == Shows::played;
    const int count = int((v.shows == Shows::original ? v.original : v.notes).notes.size());
    const auto tail = state + "   " + String(count) + (count == 1 ? " note" : " notes");
    g.setFont(font(13)); g.setColour(lit ? accent : muted); g.drawText(tail, r.removeFromRight(widthOf(tail, 13) + 4), Justification::centredRight);
    g.setFont(font(14, true)); g.setColour(theme::text); const int w = std::min(widthOf(v.target.what, 14, true) + 12, r.getWidth() * 2 / 3); g.drawText(v.target.what, r.removeFromLeft(w), Justification::centredLeft, true);
    g.setFont(font(13)); g.setColour(muted); g.drawText(v.target.where, r, Justification::centredLeft, true);
}
void WriterEditor::resized() {
    chain.setBounds(chainArea().reduced(14, 8));
    notes.setBounds(notesArea().reduced(14, 12).withTrimmedTop(24));
    auto r = bottom().reduced(14, 14);
    write.setBounds(r.removeFromRight(100)); r.removeFromRight(8); preview.setBounds(r.removeFromRight(76)); r.removeFromRight(8); clear.setBounds(r.removeFromRight(62)); r.removeFromRight(14);
    source.setBounds(r.removeFromLeft(222)); r.removeFromLeft(8); place.setBounds(r.removeFromLeft(210)); r.removeFromLeft(12); ring.setBounds(r);
}
