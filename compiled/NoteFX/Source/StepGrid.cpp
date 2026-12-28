#include "StepGrid.h"
using namespace juce;
using notes::Step;

const char* StepGrid::laneName(Lane l) { const char* names[] { "Velocity", "Length", "Shift", "Repeats", "Chance", "Turns" }; return names[l]; }
StepGrid::Range StepGrid::rangeOf(Lane l) {
    const Range ranges[] { { 1, 200, 100 }, { 5, 200, 80 }, { -12, 12, 0 }, { 1, notes::maxRepeats, 1 }, { 0, 100, 100 }, { 1, 8, 1 } };
    return ranges[l];
}
int& StepGrid::value(Step& s, Lane l) { int* all[] { &s.velocity, &s.gate, &s.shift, &s.repeats, &s.chance, &s.every }; return *all[l]; }
String StepGrid::text(const Step& s, Lane l) {
    switch (l) {
        case velocity: return String(s.velocity) + "%";
        case gate: return String(s.gate) + "%";
        case shift: return s.shift > 0 ? "+" + String(s.shift) : String(s.shift);
        case repeats: return "x" + String(s.repeats);
        case chance: return String(s.chance) + "%";
        case turn: case laneCount: break;
    }
    return s.every == 1 ? "all" : String(s.turn) + " of " + String(s.every);
}
String StepGrid::getTooltip() {
    const char* tips[] { "How loud each step is, against the velocity you play. Drag to draw.", "How long each step lasts. Above 100% it runs into the next one.",
        "Moves the step along the scale, or in semitones when Scale is off.", "Plays the step several times, faster.", "How often the step plays. The same place in the song always gives the same result.",
        "Plays the step only on some turns of the pattern, such as the 2nd of every 4. Click to choose." };
    return getMouseXYRelative().y >= bars().getBottom() ? String("Switches the step on or off") : String(tips[lane]) + "\nDouble-click to reset a step, right-click for more.";
}
Rectangle<int> StepGrid::cell(int step) const {
    const int n = seen.length, a = getWidth() * step / n, b = getWidth() * (step + 1) / n;
    return Rectangle<int>::leftTopRightBottom(a, 0, b, getHeight()).reduced(n > 16 ? 1 : 2, 0);
}
int StepGrid::stepAt(int x) const { return jlimit(0, seen.length - 1, x * seen.length / jmax(1, getWidth())); }

void StepGrid::tick() {
    const auto next = processor.pattern();
    const int now = processor.step();
    if (next == seen && now == playing) return;
    seen = next; playing = now;
    repaint();
}

void StepGrid::paint(Graphics& g) {
    using namespace theme;
    const auto area = bars();
    const auto r = rangeOf(lane);
    const auto yOf = [&](int v) { return float(area.getBottom()) - float(v - r.low) / float(r.high - r.low) * float(area.getHeight()); };
    for (int i = 0; i < seen.length; ++i) {
        const auto& s = seen.steps[size_t(i)];
        const auto c = cell(i);
        const auto bar = c.withHeight(area.getHeight()).toFloat();
        const bool now = i == playing;
        g.setColour(now ? raised : i / 4 % 2 ? canvas : canvas.brighter(.035f)); g.fillRoundedRectangle(bar, 4);
        auto copy = s;
        const int v = value(copy, lane);
        const auto ink = s.on ? now ? accent.brighter(.25f) : accent : dim;
        const auto from = lane == shift ? 0 : r.low;
        float top = yOf(jmax(v, from)), bottom = yOf(jmin(v, from));
        if (lane == turn) { top = float(area.getY()); bottom = float(area.getBottom()); }
        if (bottom - top < 3) { top -= 1.5f; bottom = top + 3; }
        g.saveState();
        Path clip; clip.addRoundedRectangle(bar, 4); g.reduceClipRegion(clip);
        if (lane == turn) { // one slice for each turn
            for (int t = 0; t < s.every; ++t) {
                const float h = bar.getHeight() / float(s.every);
                g.setColour(ink.withAlpha(t + 1 == s.turn ? .55f : .08f)); g.fillRect(bar.withY(bar.getY() + h * float(t)).withHeight(h - 2));
            }
        } else {
            g.setColour(ink.withAlpha(s.on ? .3f : .16f)); g.fillRect(bar.withTop(top).withBottom(bottom));
            g.setColour(ink); g.fillRect(bar.withHeight(2.5f).withY(lane == shift && v < 0 ? bottom - 2.5f : top));
            if (lane == repeats) for (int n = 1; n < s.repeats; ++n) { g.setColour(workspace); g.fillRect(bar.getX() + bar.getWidth() * float(n) / float(s.repeats) - .75f, top, 1.5f, bottom - top); }
        }
        g.restoreState();
        if (i == hover || v != r.normal || seen.length <= 16) {
            g.setColour(i == hover ? theme::text : s.on ? muted : dim); g.setFont(font(seen.length > 16 ? 10.5f : 12.f, i == hover));
            if (c.getWidth() >= 24 || i == hover) g.drawText(text(s, lane), c.withHeight(20).withY(4).expanded(8, 0), Justification::centred, false);
        }
        const auto button = c.withTop(getHeight() - 26).toFloat().reduced(.5f);
        g.setColour(s.on ? now ? accent : accentDark : control); g.fillRoundedRectangle(button, 4);
        g.setColour(s.on ? accent.withAlpha(.6f) : border); g.drawRoundedRectangle(button, 4, 1);
        g.setColour(s.on ? now ? Colour(0xff0c2a25) : accent : dim); g.setFont(font(12, true)); g.drawText(String(i + 1), button.toNearestInt(), Justification::centred, false);
    }
    if (lane == shift) { g.setColour(border); g.fillRect(0.f, yOf(0) - .5f, float(getWidth()), 1.f); }
}

void StepGrid::mouseMove(const MouseEvent& e) { const int s = stepAt(e.x); if (s != hover) { hover = s; repaint(); } }
void StepGrid::mouseDown(const MouseEvent& e) {
    last = -1;
    seen = processor.pattern();
    const int step = stepAt(e.x);
    if (e.mods.isPopupMenu()) { laneMenu(step); return; }
    if (e.y >= bars().getBottom()) { drag = Drag::switches; switchTo = !seen.steps[size_t(step)].on; }
    else if (lane == turn) { turnMenu(step); return; }
    else drag = Drag::values;
    paintAt(e.getPosition());
}
void StepGrid::mouseDrag(const MouseEvent& e) { if (drag != Drag::none) paintAt(e.getPosition()); }
void StepGrid::mouseUp(const MouseEvent&) { if (std::exchange(drag, Drag::none) != Drag::none) finish(); }
void StepGrid::mouseDoubleClick(const MouseEvent& e) {
    if (e.y >= bars().getBottom() || lane == turn || e.mods.isPopupMenu()) return;
    value(seen.steps[size_t(stepAt(e.x))], lane) = rangeOf(lane).normal;
    drag = Drag::none;
    finish();
}
void StepGrid::paintAt(Point<int> p) {
    const int step = stepAt(p.x);
    const auto r = rangeOf(lane);
    const int v = jlimit(r.low, r.high, r.low + roundToInt(float(bars().getBottom() - p.y) / float(bars().getHeight()) * float(r.high - r.low)));
    // Fast drags skip steps, so fill in from the last one.
    const int from = last < 0 ? step : last, way = step < from ? -1 : 1;
    for (int i = from;; i += way) {
        auto& s = seen.steps[size_t(i)];
        if (drag == Drag::switches) s.on = switchTo; else value(s, lane) = v;
        if (i == step) break;
    }
    last = hover = step;
    processor.setPattern(seen);
    repaint();
}
void StepGrid::finish() { seen.tidy(); processor.setPattern(seen); processor.finishEdit(); repaint(); }

void StepGrid::turnMenu(int step) {
    PopupMenu menu;
    const auto now = seen.steps[size_t(step)];
    menu.addItem("Every time", true, now.every == 1, [this, step] { auto& s = seen.steps[size_t(step)]; s.every = s.turn = 1; finish(); });
    for (int every : { 2, 3, 4, 8 }) {
        PopupMenu sub;
        for (int t = 1; t <= every; ++t) sub.addItem(String(t) + " of " + String(every), true, now.every == every && now.turn == t, [this, step, every, t] { auto& s = seen.steps[size_t(step)]; s.every = every; s.turn = t; finish(); });
        menu.addSubMenu("One in " + String(every), sub, true, nullptr, now.every == every);
    }
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(cell(step).withHeight(bars().getHeight()))));
}
void StepGrid::laneMenu(int step) {
    PopupMenu menu;
    const String name = String(laneName(lane)).toLowerCase();
    const auto each = [this](auto change) { return [this, change] { for (int i = 0; i < seen.length; ++i) change(i, seen.steps[size_t(i)]); finish(); }; };
    const auto source = seen.steps[size_t(step)];
    const auto l = lane;
    menu.addItem("Set every step to this " + name, each([source, l](int, Step& s) { auto from = source; value(s, l) = value(from, l); if (l == turn) s.turn = from.turn; }));
    menu.addItem("Reset " + name, each([l](int, Step& s) { value(s, l) = rangeOf(l).normal; if (l == turn) s.turn = 1; }));
    menu.addSeparator();
    PopupMenu rhythm;
    const int n = seen.length;
    rhythm.addItem("Every step", each([](int, Step& s) { s.on = true; }));
    rhythm.addItem("Every other step", each([](int i, Step& s) { s.on = i % 2 == 0; }));
    rhythm.addItem("Off the beat", each([](int i, Step& s) { s.on = i % 4 == 2; }));
    for (int hits : { 3, 5, 7, 9, 11 }) if (hits < n) rhythm.addItem(String(hits) + " spread over " + String(n), each([hits, n](int i, Step& s) { s.on = i * hits % n < hits; }));
    menu.addSubMenu("Rhythm", rhythm);
    menu.addItem("Shift left", [this, n] { std::rotate(seen.steps.begin(), seen.steps.begin() + 1, seen.steps.begin() + n); finish(); });
    menu.addItem("Shift right", [this, n] { std::rotate(seen.steps.begin(), seen.steps.begin() + n - 1, seen.steps.begin() + n); finish(); });
    menu.addSeparator();
    menu.addItem("Reset all steps", [this] { seen.steps.fill({}); finish(); });
    menu.showMenuAsync(PopupMenu::Options().withMousePosition());
}
