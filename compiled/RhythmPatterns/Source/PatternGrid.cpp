#include "PatternGrid.h"
using namespace juce;
using namespace theme;
using rhythm::rowCount;

Rectangle<float> PatternGrid::cell(int row, int step) const {
    const float w = float(getWidth() - side) / float(processor.pattern().length), last = 64.f, gap = 8.f, h = (float(getHeight()) - last - gap) / (processor.isLine() ? 10.f : 11.f); // no strokes with one note
    const float y = row < strokes ? h * float(row) : row == strokes ? h * float(rowCount) + gap : float(getHeight()) - last + 4;
    return { float(side) + w * float(step), y, w, row == levels ? last - 4 : h };
}
int PatternGrid::stepAt(int x) const { return x < side ? -1 : jlimit(0, processor.pattern().length - 1, (x - side) * processor.pattern().length / jmax(1, getWidth() - side)); }
PatternGrid::Place PatternGrid::at(Point<int> p) const {
    Place r; r.step = stepAt(p.x);
    for (int row = 0; row <= levels; ++row) { if (row == strokes && processor.isLine()) continue; const auto c = cell(row, 0); if (float(p.y) >= c.getY() && float(p.y) < c.getBottom()) r.row = row; }
    if (r.row < 0 || r.step < 0) return { r.row, -1 };
    if (r.row < rowCount) if (const int b = processor.pattern().blockAt(r.row, r.step); b >= 0) { const auto end = cell(r.row, b + processor.pattern().steps[size_t(b)].rows[size_t(r.row)].length - 1); r.edge = float(p.x) > end.getRight() - jmin(8.f, end.getWidth() * .3f); }
    return r;
}
void PatternGrid::tick() {
    const auto s = processor.settings(); const auto next = s.line ? rhythm::voicesOf(processor.lead(), s.follow, s.bassOctave) : rhythm::voicesOf(processor.heldChord(), s.guitar, s.bassOctave);
    const int step = processor.playingPattern() == processor.chosen() ? processor.playingStep() : -1;
    if (seen == processor.changes() && seenNumber == processor.chosen() && step == playing && next.pitch == voices.pitch && s.guitar == guitar) return;
    seen = processor.changes(); seenNumber = processor.chosen(); playing = step; guitar = s.guitar; voices = next;
    repaint();
}
void PatternGrid::paint(Graphics& g) {
    const auto& p = processor.pattern();
    const double beat = rhythm::rates[p.rate].beats;
    const auto onBeat = [&](int step) { const double b = step * beat; return std::abs(b - std::round(b)) < 1e-6; };
    for (int row = 0; row <= levels; ++row) {
        if (row == strokes && p.line) continue;
        const auto first = cell(row, 0);
        for (int s = 0; s < p.length; ++s) {
            const auto c = cell(row, s).reduced(1, 1);
            const bool odd = int(std::floor(s * beat + 1e-6)) % 2 != 0;
            g.setColour(s == playing ? raised : odd ? canvas.brighter(.035f) : canvas); g.fillRoundedRectangle(c, 3);
            if (hovered.row == row && hovered.step == s && drag == Drag::none) { g.setColour(raised.withAlpha(.6f)); g.fillRoundedRectangle(c, 3); }
        }
        const auto label = first.withX(0).withWidth(float(side) - 10).toNearestInt();
        g.setColour(row < rowCount ? rowColour(row, p.line).withAlpha(.9f) : muted); g.setFont(font(12.5f, true));
        g.drawText(row < rowCount ? (p.line ? rhythm::lineNames : rhythm::rowNames)[row] : row == strokes ? "Stroke" : "Level", label, Justification::centredLeft);
        if (row < rowCount && (row > 0 || p.line) && voices.pitch[size_t(row)] >= 0) { g.setColour(dim); g.setFont(font(11.5f)); g.drawText(MidiMessage::getMidiNoteName(voices.pitch[size_t(row)], true, true, 4), label, Justification::centredRight); }
    }
    for (int s = 1; s < p.length; ++s) if (onBeat(s)) { const float x = cell(0, s).getX(); g.setColour(border.withAlpha(.8f)); g.fillRect(x - .5f, 0.f, 1.f, float(getHeight())); }
    for (int row = 0; row < rowCount; ++row) for (int s = 0; s < p.length; ++s) {
        const auto& block = p.steps[size_t(s)].rows[size_t(row)];
        if (!block.length) continue;
        const auto r = cell(row, s).getUnion(cell(row, jmin(p.length, s + block.length) - 1)).reduced(1.5f, 1.5f);
        const bool lit = playing >= s && playing < s + block.length;
        const auto colour = rowColour(row, p.line).withMultipliedBrightness(lit ? 1.15f : 1.f);
        const float strength = jlimit(.35f, 1.f, float(p.steps[size_t(s)].level) / 120.f);
        g.setColour(colour.withAlpha((lit ? .75f : .42f) * strength)); g.fillRoundedRectangle(r, 3);
        if (block.muted) { g.setColour(workspace.withAlpha(.6f)); g.fillRoundedRectangle(r.reduced(1), 2.5f); g.setColour(colour); const auto x = Rectangle<float>(7, 7).withCentre(r.withWidth(jmin(r.getWidth(), cell(row, s).getWidth())).getCentre()); g.drawLine({ x.getTopLeft(), x.getBottomRight() }, 1.5f); g.drawLine({ x.getTopRight(), x.getBottomLeft() }, 1.5f); }
        g.setColour(colour); g.drawRoundedRectangle(r, 3, 1); if (!block.muted) g.fillRoundedRectangle(r.withWidth(3), 1.5f);
        if (hovered.row == row && hovered.edge && p.blockAt(row, hovered.step) == s) { g.setColour(theme::text); g.fillRoundedRectangle(r.withLeft(r.getRight() - 3).reduced(0, 2), 1.5f); }
    }
    for (int s = 0; s < p.length; ++s) {
        const auto& step = p.steps[size_t(s)];
        const bool any = std::any_of(step.rows.begin(), step.rows.end(), [](const rhythm::Cell& c) { return c.length > 0; }), whole = step.rows[rhythm::all].length > 0;
        auto c = cell(strokes, s); const auto m = c.getCentre(); const float h = jmin(6.f, c.getHeight() * .28f);
        if (!p.line) {
        g.setColour(whole ? s == playing ? accent : muted : dim.withAlpha(.35f));
        if (step.stroke == rhythm::together) { if (whole) g.fillRoundedRectangle(Rectangle<float>(8, 2).withCentre(m), 1); }
        else { const float way = step.stroke == rhythm::down ? 1.f : -1.f; g.drawArrow({ m.x, m.y - h * way, m.x, m.y + h * way }, 1.5f, 6, 5); }
        }
        c = cell(levels, s).reduced(1);
        const float full = c.getHeight() * float(step.level) / 150.f; auto bar = c.withTop(c.getBottom() - full);
        g.setColour(accent.withAlpha(any ? .28f : .07f)); g.fillRoundedRectangle(bar, 2);
        g.setColour(accent.withAlpha(any ? 1.f : .25f)); g.fillRect(bar.withHeight(2));
        if (hovered.row == levels && hovered.step == s) { g.setColour(theme::text); g.setFont(font(11, true)); g.drawText(String(step.level) + "%", c.expanded(10, 0).withHeight(14), Justification::centred, false); }
    }
}
String PatternGrid::getTooltip() {
    const auto p = at(getMouseXYRelative());
    if (processor.isLine() && p.row >= 0 && p.row < rowCount) {
        const String how = "\nClick to add, drag to make it longer, click again to remove. Right-click for more.";
        if (p.row == rhythm::note) return "The note you hold, or the root if you hold a chord." + how;
        if (p.row == rhythm::octaveUp || p.row == rhythm::octaveBelow) return "An octave from the note you hold." + how;
        return "Counted up the scale from the note you hold" + String(p.row == rhythm::fifthBelow ? ", then an octave down" : "") + ".\nSteps, below, says which scale." + how;
    }
    switch (p.row) {
        case rhythm::all: return "The whole chord, strummed the way the arrow below it points.\nClick to add, drag to make it longer, click again to remove. Right-click for more.";
        case rhythm::octave: return "The root, an octave above the bass";
        case rhythm::fifth: return "The fifth of the chord, next to the bass";
        case rhythm::bass: return "The root of the chord, as a bass note";
        case strokes: return "Click for a downstroke, an upstroke or all notes together";
        case levels: return "How hard the step is played. Drag across to draw, double-click to reset.";
        case -1: return {};
        default: return guitar ? "String " + String(rhythm::note1 - p.row + 1) + " of the guitar, counted from the lowest" : "Note " + String(rhythm::note1 - p.row + 1) + " of the chord, counted from the lowest.\nAfter the last note it starts again, an octave up.";
    }
}
void PatternGrid::mouseMove(const MouseEvent& e) {
    const auto p = at(e.getPosition());
    if (p == hovered) return;
    hovered = p; setMouseCursor(p.edge ? MouseCursor::LeftRightResizeCursor : p.row == levels && p.step >= 0 ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor); repaint();
}
void PatternGrid::mouseDown(const MouseEvent& e) {
    from = at(e.getPosition()); drag = Drag::none; changed = false; before = now = processor.pattern();
    if (from.row < 0 || from.step < 0) return;
    if (e.mods.isPopupMenu()) { menu(from); return; }
    if (from.row == strokes) { auto& s = now.steps[size_t(from.step)].stroke; s = (s + 1) % rhythm::strokeCount; processor.change(now, "Rhythm Patterns: Change stroke"); return; }
    if (from.row == levels) { drag = Drag::level; mouseDrag(e); return; }
    if (const int b = now.blockAt(from.row, from.step); b < 0) { now.put(from.row, from.step, 1, e.mods.isAltDown()); drag = Drag::length; changed = true; processor.show(now); before = now; }
    else if (from.edge) { from.step = b; drag = Drag::length; }
    else { from.step = b; drag = Drag::press; }
}
void PatternGrid::mouseDrag(const MouseEvent& e) {
    if (drag == Drag::none) return;
    const int step = jmax(0, stepAt(jmax(side, e.x)));
    if (drag == Drag::level) {
        const auto c = cell(levels, 0); const int v = jlimit(10, 150, roundToInt((c.getBottom() - e.position.y) / c.getHeight() * 150));
        for (int s = from.step;; s += step > s ? 1 : -1) { now.steps[size_t(s)].level = v; if (s == step) break; } // a fast drag skips steps
        from.step = hovered.step = step; hovered.row = levels; changed = true; processor.show(now); return;
    }
    if (drag == Drag::press) { if (e.getDistanceFromDragStartX() == 0 || stepAt(e.getMouseDownX()) == step) return; drag = Drag::move; }
    const auto block = before.steps[size_t(from.step)].rows[size_t(from.row)];
    now = before;
    if (drag == Drag::length) now.put(from.row, from.step, jmax(1, step - from.step + 1), block.muted);
    else { now.steps[size_t(from.step)].rows[size_t(from.row)] = {}; now.put(from.row, jlimit(0, now.length - 1, from.step + step - stepAt(e.getMouseDownX())), block.length, block.muted); }
    changed = true; processor.show(now);
}
void PatternGrid::mouseUp(const MouseEvent&) {
    const auto was = std::exchange(drag, Drag::none);
    if (was == Drag::press) { now.steps[size_t(from.step)].rows[size_t(from.row)] = {}; processor.change(now, "Rhythm Patterns: Remove note"); }
    else if (changed) processor.change(now, was == Drag::level ? "Rhythm Patterns: Draw levels" : "Rhythm Patterns: Draw notes");
    hovered = {}; repaint();
}
void PatternGrid::mouseDoubleClick(const MouseEvent& e) {
    const auto p = at(e.getPosition());
    if (p.row != levels || p.step < 0) return;
    drag = Drag::none; now = processor.pattern(); now.steps[size_t(p.step)].level = 100; processor.change(now, "Rhythm Patterns: Reset level");
}
void PatternGrid::menu(const Place& p) {
    PopupMenu m; m.setLookAndFeel(&getLookAndFeel());
    const auto set = [this](auto f, const char* what) { return [this, f, what] { auto next = processor.pattern(); f(next); processor.change(next, what); }; };
    if (p.row == levels) {
        const int level = processor.pattern().steps[size_t(p.step)].level;
        m.addItem("Set every step to " + String(level) + "%", set([level](auto& n) { for (auto& s : n.steps) s.level = level; }, "Rhythm Patterns: Set levels"));
        m.addItem("Reset every level", set([](auto& n) { for (auto& s : n.steps) s.level = 100; }, "Rhythm Patterns: Reset levels"));
    } else {
        if (p.row < rowCount) {
            if (const int b = processor.pattern().blockAt(p.row, p.step); b >= 0) {
                const int row = p.row; const bool isMuted = processor.pattern().steps[size_t(b)].rows[size_t(row)].muted;
                m.addItem("Muted: short and quiet", true, isMuted, set([b, row](auto& n) { auto& c = n.steps[size_t(b)].rows[size_t(row)]; c.muted = !c.muted; }, "Rhythm Patterns: Mute note"));
                m.addItem("Hold it until the next one", set([b, row](auto& n) { int k = b + 1; while (k < n.length && !n.steps[size_t(k)].rows[size_t(row)].length) ++k; n.steps[size_t(b)].rows[size_t(row)].length = uint8(k - b); }, "Rhythm Patterns: Hold note"));
                m.addItem("Remove", set([b, row](auto& n) { n.steps[size_t(b)].rows[size_t(row)] = {}; }, "Rhythm Patterns: Remove note"));
                m.addSeparator();
            }
            const int row = p.row;
            m.addItem("Empty this row", set([row](auto& n) { for (auto& s : n.steps) s.rows[size_t(row)] = {}; }, "Rhythm Patterns: Empty row"));
        }
        if (!processor.isLine()) {
        m.addItem("Strokes down and up in turn", set([](auto& n) { int k = 0; for (auto& s : n.steps) s.stroke = k++ % 2 ? rhythm::up : rhythm::down; }, "Rhythm Patterns: Set strokes"));
        m.addItem("All notes together, without strokes", set([](auto& n) { for (auto& s : n.steps) s.stroke = rhythm::together; }, "Rhythm Patterns: Set strokes"));
        }
    }
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMousePosition());
}
