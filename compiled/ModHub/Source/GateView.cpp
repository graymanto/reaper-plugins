#include "Views.h"
using namespace juce;
using theme::font;
using seq::Tick;

int GateView::rowHeight() const { return jlimit(30, 62, (getHeight() - rulerHeight) / jmax(3, int(bench.scene().modulators.size()))); }
int GateView::rowAt(int y) const { const int n = y < rulerHeight ? -1 : (y - rulerHeight) / rowHeight(); return isPositiveAndBelow(n, int(bench.scene().modulators.size())) ? n : -1; }
Tick GateView::step() const { Tick s = jmax(Tick(1), bench.scene().grid); while (xOf(double(s)) - xOf(0) < 7) s *= 2; return s; }
int GateView::edgeAt(Point<int> p, int n, int& found) const {
    const auto& s = bench.scene();
    const auto& all = s.modulators[size_t(n)].gate.all();
    for (int i = 0; i < int(all.size()); ++i) {
        if (all[size_t(i)].start >= s.length) break;
        const float a = xOf(double(all[size_t(i)].start)), b = xOf(double(jmin(all[size_t(i)].end, s.length))), reach = jlimit(2.f, 7.f, (b - a) * .25f);
        if (float(p.x) >= b - reach && float(p.x) <= b + 2) { found = i; return 1; }
        if (float(p.x) >= a - 2 && float(p.x) <= a + reach) { found = i; return -1; }
    }
    return 0;
}
void GateView::paint(Graphics& g) {
    const auto& s = bench.scene();
    const auto whole = getLocalBounds().toFloat();
    Path rounded; rounded.addRoundedRectangle(whole, 6);
    Graphics::ScopedSaveState save(g);
    g.reduceClipRegion(rounded);
    g.setColour(theme::canvas); g.fillRect(whole);
    const Tick bar = jmax(Tick(1), seq::barsToTicks(1, s.numerator, s.denominator)), beat = jmax(Tick(1), seq::ticksPerQuarter * 4 / s.denominator), cell = step();
    const bool playing = bench.plugin.playing();
    const Tick at = seq::floorMod(seq::toTick(bench.plugin.beats()), s.length);
    const float right = float(getWidth());
    for (int n = 0; n < int(s.modulators.size()); ++n) {
        const auto& m = s.modulators[size_t(n)];
        const auto r = row(n);
        const auto colour = pictures::colourOf(m.slot);
        for (Tick t = 0; t < s.length; t += bar) if ((t / bar) & 1) { g.setColour(theme::hairline.withAlpha(.6f)); g.fillRect(Rectangle<float>::leftTopRightBottom(xOf(double(t)), float(r.getY()), xOf(double(t + bar)), float(r.getBottom()))); }
        for (Tick t = 0; t <= s.length; t += cell) { g.setColour(t % bar == 0 ? theme::border.brighter(.15f) : t % beat == 0 ? theme::border.withAlpha(.8f) : theme::border.withAlpha(.4f)); g.drawVerticalLine(roundToInt(xOf(double(t))), float(r.getY()), float(r.getBottom())); }
        const float strength = m.gated ? 1.f : .28f;
        for (const auto& b : m.gate.all()) {
            if (b.start >= s.length) break;
            const float a = xOf(double(b.start)), end = xOf(double(jmin(b.end, s.length)));
            const auto box = Rectangle<float>(a + 1.5f, float(r.getY() + 6), jmax(2.f, end - a - 2.5f), float(r.getHeight() - 12));
            const bool current = playing && m.gated && at >= b.start && at < b.end;
            g.setColour(theme::control.interpolatedWith(colour, (current ? .55f : .34f) * strength)); g.fillRoundedRectangle(box, 3.5f);
            g.setColour(colour.withAlpha(strength)); g.drawRoundedRectangle(box.reduced(.5f), 3.5f, 1); g.fillRoundedRectangle(box.withHeight(3), 1.5f);
            if (box.getWidth() > 22) { g.setColour(colour.withAlpha(.7f * strength)); g.fillRoundedRectangle(box.getRight() - 7, box.getCentreY() - 7, 2.5f, 14, 1.2f); }
        }
        const auto head = r.withWidth(headerWidth);
        g.setColour(m.slot == bench.plugin.selected ? theme::control : theme::panel); g.fillRect(head);
        g.setColour(colour); g.fillRoundedRectangle(12, float(r.getY() + 8), 5, float(r.getHeight() - 16), 2.5f);
        g.setColour(theme::text); g.setFont(font(14.5f, true)); g.drawText(pictures::nameOf(m), 26, r.getY(), headerWidth - 98, r.getHeight(), Justification::centredLeft);
        theme::drawPill(g, pill(n), "Gate", m.gated, theme::accent, theme::accentDark, pill(n).contains(hover));
        g.setColour(theme::border.withAlpha(.6f)); g.drawHorizontalLine(r.getBottom() - 1, 0, right);
    }
    g.setColour(theme::panel); g.fillRect(0, 0, getWidth(), rulerHeight);
    g.setColour(theme::text); g.setFont(font(15, true)); g.drawText("Gates", 12, 0, 60, rulerHeight - 2, Justification::centredLeft);
    g.setColour(theme::dim); g.setFont(font(12)); g.drawText("When each one gets through", 62, 1, headerWidth - 66, rulerHeight - 2, Justification::centredLeft);
    const float barWidth = xOf(double(bar)) - xOf(0), beatWidth = xOf(double(beat)) - xOf(0);
    for (Tick t = 0; t < s.length; t += beat) {
        const int x = roundToInt(xOf(double(t)));
        if (t % bar == 0) { if (barWidth < 20 && (t / bar) % 4) continue; g.setColour(theme::border.brighter(.2f)); g.drawVerticalLine(x, 10, float(rulerHeight)); g.setColour(theme::text); g.setFont(font(13)); g.drawText(String(t / bar + 1), x + 5, 10, 34, 16, Justification::left); }
        else if (beatWidth > 16) { g.setColour(theme::border); g.drawVerticalLine(x, 26, float(rulerHeight)); g.setColour(theme::dim); g.setFont(font(10.5f)); g.drawText(String((t % bar) / beat + 1), x + 4, 24, 22, 14, Justification::left); }
    }
    if (playing) {
        const float x = xOf(double(at));
        g.setColour(theme::accent.brighter(.4f)); g.fillRect(x - .75f, float(rulerHeight), 1.5f, float(int(s.modulators.size()) * rowHeight()));
        Path p; p.addTriangle(x - 5, float(rulerHeight - 9), x + 5, float(rulerHeight - 9), x, float(rulerHeight)); g.fillPath(p);
    }
    g.setColour(theme::border); g.drawHorizontalLine(rulerHeight - 1, 0, right); g.drawVerticalLine(headerWidth - 1, 0, float(rulerHeight + int(s.modulators.size()) * rowHeight()));
    if (s.modulators.empty()) { g.setColour(theme::muted); g.setFont(font(15)); g.drawText("Add a modulator to gate it.", getLocalBounds().withTrimmedTop(rulerHeight), Justification::centred); }
    g.setColour(theme::border); g.drawRoundedRectangle(whole.reduced(.5f), 6, 1);
}
void GateView::change(const seq::Blocks& blocks, bool done, const String& name) { bench.editScene(name, done, [&](auto& s) { if (auto* m = s.at(slot)) { m->gate = blocks; m->gated = true; } }); }
// Works cell by cell so a fast drag never skips one.
void GateView::cells(Tick from, Tick to, bool done) {
    const Tick size = step(), length = bench.scene().length;
    const Tick a = jlimit(Tick(0), length, seq::snapDown(jmin(from, to), size)), b = jlimit(Tick(0), length, seq::snapDown(jmax(from, to), size) + size);
    if (gesture == Gesture::paint) now.paint(a, b); else now.erase(a, b);
    change(now, done, {});
}
void GateView::mouseDown(const MouseEvent& e) {
    const auto p = e.getPosition();
    const int n = rowAt(p.y);
    if (n < 0 || gesture != Gesture::none) return;
    slot = bench.scene().modulators[size_t(n)].slot;
    if (p.x < headerWidth) {
        if (pill(n).contains(p)) bench.editScene("Gate", true, [&](auto& s) { s.at(slot)->gated = !s.at(slot)->gated; });
        else if (e.mods.isPopupMenu()) showMenu(slot);
        else bench.select(slot);
        return;
    }
    bench.pin();
    before = now = bench.scene().at(slot)->gate;
    pressed = lastCell = Tick(std::floor(tickAt(float(p.x))));
    moved = false;
    if (e.mods.isPopupMenu()) { gesture = Gesture::erase; cells(pressed, pressed, false); return; }
    const int edge = edgeAt(p, n, block);
    if (edge == 0) block = before.indexAt(pressed);
    if (edge != 0) gesture = edge < 0 ? Gesture::resizeStart : Gesture::resizeEnd;
    else if (block >= 0) gesture = Gesture::move;
    else { gesture = Gesture::paint; cells(pressed, pressed, false); }
}
void GateView::mouseDrag(const MouseEvent& e) {
    if (gesture == Gesture::none) return;
    const Tick t = Tick(std::floor(tickAt(e.position.x))), length = bench.scene().length, size = e.mods.isAltDown() ? 1 : step();
    if (gesture == Gesture::paint || gesture == Gesture::erase) { cells(lastCell, t, false); lastCell = t; return; }
    if (!moved && e.getDistanceFromDragStart() < 4) return;
    moved = true;
    now = before; // always from the start, so passing over other blocks doesn't swallow them
    const auto original = before.all()[size_t(block)];
    Tick a = original.start, b = jmin(original.end, length);
    if (gesture == Gesture::move) { const Tick width = b - a; a = jlimit(Tick(0), length - width, seq::snapNearest(a + t - pressed, size)); b = a + width; }
    else if (gesture == Gesture::resizeStart) a = jlimit(Tick(0), jmax(Tick(0), b - jmin(size, b)), seq::snapNearest(t, size));
    else b = jlimit(jmin(length, a + size), length, seq::snapNearest(t, size));
    if (a < b) now.replace(block, a, b);
    change(now, false, {});
}
void GateView::mouseUp(const MouseEvent&) {
    if (gesture == Gesture::none) return;
    if (gesture == Gesture::move && !moved) { gesture = Gesture::erase; cells(pressed, pressed, false); } // a click on a block clears one cell
    change(now, true, gesture == Gesture::paint ? "Draw gate" : gesture == Gesture::erase ? "Erase gate" : "Move gate");
    gesture = Gesture::none; block = -1;
    bench.unpin();
}
void GateView::mouseMove(const MouseEvent& e) {
    hover = e.getPosition();
    const int n = rowAt(hover.y); int b = -1;
    setMouseCursor(n < 0 || hover.x < headerWidth ? MouseCursor::NormalCursor : edgeAt(hover, n, b) ? MouseCursor::LeftRightResizeCursor
        : bench.scene().modulators[size_t(n)].gate.contains(Tick(tickAt(float(hover.x)))) ? MouseCursor::DraggingHandCursor : MouseCursor::CrosshairCursor);
}
String GateView::getTooltip() {
    const auto p = getMouseXYRelative();
    const int n = rowAt(p.y);
    if (n < 0 || gesture != Gesture::none) return {};
    if (p.x < headerWidth) return pill(n).contains(p) ? "Whether the blocks are used. Without them it's always let through." : "Right-click for more";
    return "Drag to draw, right-drag to erase. Drag a block to move it or its edges. Hold Alt to leave the grid.";
}
void GateView::showMenu(int which) {
    const SafePointer<GateView> safe(this);
    const auto set = [safe, which](const String& name, std::function<void(seq::Blocks&, const hub::Scene&)> f) { return [safe, which, name, f] { if (safe) safe->bench.editScene(name, true, [&](auto& s) { if (auto* m = s.at(which)) { f(m->gate, s); m->gated = true; } }); }; };
    PopupMenu menu;
    menu.addItem("Fill", set("Fill gate", [](auto& b, const auto& s) { b.paint(0, s.length); }));
    menu.addItem("Clear", set("Clear gate", [](auto& b, const auto&) { b.clear(); }));
    menu.addItem("Invert", set("Invert gate", [](auto& b, const auto& s) { b.invert(s.length); }));
    menu.addSeparator();
    for (auto [words, every] : { std::pair { "Every other 1/4", 960 }, { "Every other 1/8", 480 }, { "Every other 1/16", 240 } }) menu.addItem(words, set(words, [size = every](auto& b, const auto& s) { b.clear(); for (Tick t = 0; t < s.length; t += size * 2) b.paint(t, jmin(s.length, t + size)); }));
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(PopupMenu::Options());
}
