#include "GrooveView.h"
using namespace juce;
using namespace theme;

void GrooveView::tick() {
    const float t = float(processor.timing->get()) * .01f, v = float(processor.velocity->get()) * .01f;
    const double place = processor.place();
    if (drag == Drag::none && !(seen == processor.groove())) { seen = processor.groove(); repaint(); }
    if (!approximatelyEqual(t, timing) || !approximatelyEqual(v, velocity) || on != processor.on->get() || !approximatelyEqual(place, playing)) { timing = t; velocity = v; on = processor.on->get(); playing = place; repaint(); }
}

void GrooveView::paint(Graphics& g) {
    const float w = stepWidth(), bottom = float(getHeight()) - foot;
    const int perBeat = jmax(1, roundToInt(1 / seen.beats()));
    const groove::Shape shape(seen); // with the gaps filled in
    for (int beat = 0; beat * perBeat < shown(); ++beat) {
        const auto r = Rectangle<float>(float(beat * perBeat) * w, 0, float(perBeat) * w, bottom).getIntersection(getLocalBounds().toFloat());
        g.setColour(beat % 2 ? canvas.brighter(.035f) : canvas); g.fillRect(r);
        g.setColour(dim); g.setFont(font(12)); if (r.getWidth() > 14) g.drawText(String(beat + 1), Rectangle<float>(lineAt(beat * perBeat) - 20, bottom + 2, 40, foot - 2), Justification::centred);
    }
    g.setColour(border.withAlpha(.6f)); g.fillRect(0.f, yOf(100) - .5f, float(getWidth()), 1.f);

    const float bar = jlimit(3.f, 22.f, w * .34f);
    const int count = shown();
    for (int n = 0; n < count; ++n) {
        const int i = n % seen.length;
        const auto& s = seen.steps[size_t(i)];
        const float x = lineAt(n), late = shape.timing[size_t(i)];
        const bool active = i == held || (held < 0 && i == hover), now = playing >= 0 && int(playing + .5) % seen.length == i;
        const float strength = n < seen.length ? 1.f : .45f;
        g.setColour(n % perBeat == 0 ? dim.withAlpha(.8f) : border); g.fillRect(x - .5f, top - 4, 1.f, bottom - top + 4);
        const float at = x + late * w, y = yOf(s.set ? s.velocity : 100);
        const auto ink = (!on ? dim : now ? accent.brighter(.25f) : accent).withAlpha(strength);
        if (std::abs(at - x) > bar * .5f) { g.setColour(ink.withMultipliedAlpha(.13f)); g.fillRect(Rectangle<float>::leftTopRightBottom(jmin(x, at), y, jmax(x, at), bottom)); }
        const auto body = Rectangle<float>(at - bar * .5f, y, bar, jmax(3.f, bottom - y));
        if (!s.set) { // nothing was played here: it follows its neighbours
            const float dash[] { 3, 3 };
            g.setColour(ink.withMultipliedAlpha(active ? .8f : .4f)); g.drawDashedLine({ at, y, at, bottom }, dash, 2, 1.5f);
        } else {
            g.setColour(ink.withMultipliedAlpha(active || now ? .5f : .3f)); g.fillRoundedRectangle(body, 2);
            g.setColour(ink); g.fillRoundedRectangle(body.withHeight(3), 1.5f);
        }
        // Where it plays with the amounts below
        if (on && s.set && (!approximatelyEqual(timing, 1.f) || !approximatelyEqual(velocity, 1.f))) {
            const float px = x + jlimit(-.49f, .49f, late * timing) * w, py = yOf(jlimit(0., 200., 100 + (s.velocity - 100.) * velocity));
            g.setColour(solo.withAlpha(strength)); g.fillRoundedRectangle(px - bar * .5f, py - 1.25f, bar, 2.5f, 1.25f);
        }
    }
    if (playing >= 0) { const float x = float(std::fmod(playing + .5, double(seen.length))) * w; g.setColour(theme::text.withAlpha(.5f)); g.fillRect(x - .5f, 0.f, 1.f, bottom); }
    const int step = held >= 0 ? held : hover;
    if (step >= 0 && step < seen.length) {
        const auto& s = seen.steps[size_t(step)];
        const double ms = shape.timing[size_t(step)] * seen.beats() * 60000 / processor.tempoNow();
        const auto when = std::abs(ms) < .05 ? String("on the grid") : String(std::abs(ms), 1) + (ms > 0 ? " ms late" : " ms early");
        const auto label = "Step " + String(step + 1) + ":  " + when + ",  " + (s.set ? String(s.velocity) + "%" : String("nothing played"));
        g.setFont(font(13, true));
        const float width = GlyphArrangement::getStringWidth(g.getCurrentFont(), label) + 20;
        const auto box = Rectangle<float>(jlimit(2.f, jmax(2.f, float(getWidth()) - width - 2), lineAt(column) - width / 2), 1, width, 21);
        g.setColour(raised); g.fillRoundedRectangle(box, 4); g.setColour(theme::text); g.drawText(label, box, Justification::centred);
    }
}

void GrooveView::mouseMove(const MouseEvent& e) {
    const int s = stepAt(e.position.x), at = jlimit(0, shown() - 1, int(e.position.x / stepWidth()));
    if (s != hover || at != column) { hover = s; column = at; repaint(); }
}
void GrooveView::mouseDown(const MouseEvent& e) {
    seen = processor.groove();
    held = stepAt(e.position.x); column = jlimit(0, shown() - 1, int(e.position.x / stepWidth()));
    if (e.mods.isPopupMenu()) { menu(std::exchange(held, -1)); return; }
    from = seen.steps[size_t(held)];
    if (!from.set) from = { roundToInt(groove::Shape(seen).timing[size_t(held)] * 1000), 100, true };
    drag = Drag::undecided;
    repaint();
}
void GrooveView::mouseDrag(const MouseEvent& e) {
    if (drag == Drag::none || held < 0) return;
    const auto by = e.getOffsetFromDragStart();
    if (drag == Drag::undecided) { // one or the other, whichever way the mouse goes first
        if (jmax(std::abs(by.x), std::abs(by.y)) < 4) return;
        drag = std::abs(by.x) > std::abs(by.y) ? Drag::timing : Drag::velocity;
        setMouseCursor(drag == Drag::timing ? MouseCursor::LeftRightResizeCursor : MouseCursor::UpDownResizeCursor);
    }
    const float fine = e.mods.isShiftDown() ? .2f : 1.f;
    auto& s = seen.steps[size_t(held)];
    s = from;
    if (drag == Drag::timing) s.timing = jlimit(-500, 500, from.timing + roundToInt(float(by.x) * fine / jmax(40.f, stepWidth()) * 1000));
    else s.velocity = jlimit(0, 200, from.velocity - roundToInt(float(by.y) * fine / (float(getHeight()) - top - foot) * 200));
    processor.setGroove(seen);
    repaint();
}
void GrooveView::mouseUp(const MouseEvent&) {
    const auto was = std::exchange(drag, Drag::none);
    held = -1;
    setMouseCursor(MouseCursor::PointingHandCursor);
    if (was == Drag::timing || was == Drag::velocity) processor.finishEdit("Edit step");
    repaint();
}
void GrooveView::mouseDoubleClick(const MouseEvent& e) {
    if (e.mods.isPopupMenu()) return;
    const int step = stepAt(e.position.x);
    drag = Drag::none; held = -1;
    change([step](int i, groove::Step& s) { if (i == step) s = {}; }, "Reset step");
}
void GrooveView::change(const std::function<void(int, groove::Step&)>& each, const String& what) {
    auto next = processor.groove();
    for (int i = 0; i < next.length; ++i) each(i, next.steps[size_t(i)]);
    if (next == processor.groove()) return;
    processor.setGroove(next);
    processor.finishEdit(what);
    tick();
}
void GrooveView::menu(int step) {
    PopupMenu m;
    m.addItem("Reset this step", [this, step] { change([step](int i, groove::Step& s) { if (i == step) s = {}; }, "Reset step"); });
    m.addItem("Follow the steps on either side", true, !seen.steps[size_t(step)].set, [this, step] { change([step](int i, groove::Step& s) { if (i == step) s.set = !s.set; }, "Edit step"); });
    m.addSeparator();
    m.addItem("Reset all timing", [this] { change([](int, groove::Step& s) { s.timing = 0; s.set = true; }, "Reset timing"); });
    m.addItem("Reset all velocities", [this] { change([](int, groove::Step& s) { s.velocity = 100; }, "Reset velocities"); });
    m.addItem("Start on the beat", processor.groove().steps[0].set && seen.steps[0].timing != 0, false, [this, by = seen.steps[0].timing] { change([by](int, groove::Step& s) { s.timing -= by; }, "Start on the beat"); });
    m.showMenuAsync(PopupMenu::Options().withMousePosition());
}
