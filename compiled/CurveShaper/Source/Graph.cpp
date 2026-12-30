#include "Graph.h"
#include <numeric>
using namespace juce;
using theme::font;

Colour pictures::colourOf(int lane) { return theme::lanes[size_t(lane) % std::size(theme::lanes)]; }
String pictures::lengthWords(int choice, int feel) {
    const double beats = cs::lengthOf(choice, cs::Feel(feel));
    if (beats >= 2.5) return (std::abs(beats - std::round(beats)) < .01 ? String(roundToInt(beats)) : String(beats, 2)) + " beats";
    static const char* names[] { "1/64", "1/32", "1/16", "1/8", "1/4", "1/2" };
    return String(names[jlimit(0, 5, choice)]) + (feel == 1 ? " triplet" : feel == 2 ? " dotted" : "");
}
String pictures::lengthWords(const CurveProcessor::Lane& l) { return l.inTempo() ? lengthWords(l.beats->getIndex(), l.feel->getIndex()) : l.rate->getCurrentValueAsText(); }
Path pictures::path(const cs::Curve& c, Rectangle<float> r, double from, double to) {
    Path line;
    const auto at = [&](double x, double y) { return Point<float>(r.getX() + r.getWidth() * float((x - from) / (to - from)), r.getBottom() - r.getHeight() * float(y)); };
    line.startNewSubPath(at(from, c.evaluate(from)));
    for (int i = c.segment(from); i < c.count - 1; ++i) {
        const auto &a = c.points[size_t(i)], &b = c.points[size_t(i) + 1];
        if (a.x >= to) break;
        const double left = jmax(a.x, from), right = jmin(b.x, to);
        if (a.shape == cs::Shape::step) { line.lineTo(at(right, a.y)); if (b.x <= to) line.lineTo(at(b.x, b.y)); continue; }
        const bool straight = a.shape == cs::Shape::linear || (a.shape == cs::Shape::power && a.tension == 0);
        const int steps = straight ? 1 : jmax(2, int(std::ceil((right - left) / (to - from) * double(r.getWidth()))));
        for (int k = 1; k <= steps; ++k) { const double x = left + (right - left) * k / steps; line.lineTo(at(x, k == steps && right == b.x ? b.y : cs::between(a, b, x))); }
    }
    return line;
}
void pictures::small(Graphics& g, const cs::Curve& c, Rectangle<float> r, Colour colour) {
    const auto line = path(c, r);
    Path fill = line; fill.lineTo(r.getBottomRight()); fill.lineTo(r.getBottomLeft()); fill.closeSubPath();
    g.setColour(colour.withMultipliedAlpha(.15f)); g.fillPath(fill);
    g.setColour(colour); g.strokePath(line, PathStrokeType(1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

Graph::Graph(CurveProcessor& p) : processor(p) { setWantsKeyboardFocus(true); show(p.shown); }
void Graph::show(int n) { gesture = Gesture::none; lane = n; curve = processor.lanes[size_t(n)].shape.read(&revision); forget(); viewStart = 0; viewSpan = 1; repaint(); }
void Graph::tick() {
    unsigned version = 0;
    auto c = processor.lanes[size_t(lane)].shape.read(&version);
    if (version != revision) { revision = version; if (!(c == curve)) { curve = c; gesture = Gesture::none; forget(); } } // an undo, or a preset
    repaint();
}
void Graph::replace(const cs::Curve& c, const String& name) {
    if (c == curve || busy() || !c.valid()) return;
    forget();
    processor.edit(name, [&] { change(c); });
}

Point<float> Graph::pixel(double x, double y) const { const auto r = plot(); return { r.getX() + float((x - viewStart) / viewSpan) * r.getWidth(), r.getBottom() - float(y) * r.getHeight() }; }
Point<double> Graph::value(Point<float> p, bool snap) const {
    const auto r = plot();
    double x = jlimit(0.0, 1.0, viewStart + viewSpan * double((p.x - r.getX()) / r.getWidth())), y = jlimit(0.0, 1.0, double((r.getBottom() - p.y) / r.getHeight()));
    if (snap && processor.view.snap) {
        x = std::round(x * processor.view.grid) / processor.view.grid;
        for (double level : { 0.0, .25, .5, .75, 1.0 }) if (std::abs(level - y) * double(r.getHeight()) < 5) y = level;
    }
    return { x, y };
}
Point<float> Graph::handle(int i, int w) const {
    const auto &a = curve.points[size_t(i)], &b = curve.points[size_t(i) + 1];
    return w == 1 ? pixel(a.x + (b.x - a.x) * a.handle1X, a.handle1Y) : pixel(a.x + (b.x - a.x) * a.handle2X, a.handle2Y);
}
int Graph::pointAt(Point<float> p) const {
    if (!plot().expanded(9).contains(p)) return -1;
    int best = -1; float nearest = 11;
    for (int i = 0; i < curve.count; ++i) if (const float d = p.getDistanceFrom(pixel(curve.points[size_t(i)].x, curve.points[size_t(i)].y)); d < nearest) { nearest = d; best = i; }
    return best;
}
int Graph::segmentAt(Point<float> p) const {
    if (!plot().expanded(4).contains(p)) return -1;
    const auto v = value(p, false);
    const int i = curve.segment(v.x);
    // Steep parts are hard to be right above, so look a little to each side as well.
    float nearest = 99;
    for (int k = -4; k <= 4; ++k) { const double x = jlimit(0.0, 1.0, v.x + k * viewSpan / double(plot().getWidth())); nearest = jmin(nearest, std::abs(pixel(x, curve.evaluate(x)).y - p.y)); }
    return nearest < 11 ? i : -1;
}
int Graph::handleAt(Point<float> p) const {
    if (lit >= 0 && lit < curve.count - 1 && curve.points[size_t(lit)].shape == cs::Shape::bezier) for (int w : { 1, 2 }) if (p.getDistanceFrom(handle(lit, w)) < 9) return w;
    return 0;
}
String Graph::place(double x) const {
    const auto& l = processor.lanes[size_t(lane)];
    if (l.inTempo()) {
        const double beats = x * l.length();
        if (l.length() >= 2.5) return std::abs(beats - std::round(beats)) < .005 ? String(roundToInt(beats)) : String(beats, 2);
        const double whole = beats / 4; // as a part of a bar, when it comes out even
        for (int d : { 1, 2, 4, 8, 16, 32, 64, 128, 256, 3, 6, 12, 24, 48, 96, 192 }) if (const double n = whole * d; std::abs(n - std::round(n)) < 1e-4) { const int top = roundToInt(n), by = std::gcd(top, d); return top == 0 ? String("0") : String(top / by) + "/" + String(d / by); }
        return String(beats, 2);
    }
    const double ms = x * 1000 / double(l.rate->get());
    return ms >= 1000 ? String(ms / 1000, 2) + " s" : String(roundToInt(ms)) + " ms";
}

void Graph::paint(Graphics& g) {
    const auto whole = getLocalBounds().toFloat(), r = plot();
    const auto& l = processor.lanes[size_t(lane)];
    const auto colour = pictures::colourOf(lane);
    const double viewEnd = viewStart + viewSpan;
    g.setColour(theme::canvas); g.fillRoundedRectangle(whole, 6);
    g.setFont(font(11.5f));
    for (int i = 0; i <= 4; ++i) {
        const float y = r.getY() + r.getHeight() * float(i) / 4;
        g.setColour(theme::border.withAlpha(i == 2 ? .8f : .4f)); g.drawHorizontalLine(roundToInt(y), r.getX(), r.getRight());
        g.setColour(theme::dim); g.drawText(String(100 - i * 25), 0, roundToInt(y) - 8, 32, 16, Justification::centredRight);
    }
    const int grid = processor.view.grid, strong = grid % 4 == 0 ? grid / 4 : grid % 3 == 0 ? grid / 3 : 1;
    if (const float gap = r.getWidth() / float(grid * viewSpan); gap > 3) for (int i = 0; i <= grid; ++i) {
        const float x = pixel(double(i) / grid, 0).x;
        if (x < r.getX() - .5f || x > r.getRight() + .5f) continue;
        const bool main = i % strong == 0;
        g.setColour(theme::border.withAlpha(main ? .85f : processor.view.snap ? .35f : .18f)); g.drawVerticalLine(roundToInt(x), r.getY(), r.getBottom());
    }
    const int marksAcross = viewSpan > .55 ? 4 : viewSpan > .28 ? 8 : 16;
    for (int i = 0; i <= marksAcross; ++i) if (const float x = pixel(double(i) / marksAcross, 0).x; x > r.getX() - 1 && x < r.getRight() + 1) {
        auto words = place(double(i) / marksAcross);
        if (i == marksAcross && l.inTempo() && l.length() >= 2.5) words << " beats";
        const auto cell = Rectangle<float>(90, 16).withCentre({ x, r.getBottom() + 13 });
        g.setColour(theme::dim); g.drawText(words, cell.withX(jmin(cell.getX(), whole.getRight() - 10 - cell.getWidth() + (i == marksAcross ? 0.f : 40.f))), i == marksAcross ? Justification::centredRight : Justification::centred);
    }
    {
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(r.expanded(1).getSmallestIntegerContainer());
        if (processor.view.waveform) { // the sound under this part of the curve, mirrored
            Path shape; const float half = r.getHeight() * .48f, middle = r.getCentreY();
            constexpr int bins = CurveProcessor::waveformBins;
            const bool heard = l.trigger->getIndex() == CurveProcessor::sidechain;
            // The outline goes down in steps as long as it holds each peak, so slope them, starting from each point's own height.
            const double seconds = l.inTempo() ? l.length() * 60 / jmax(1.0, double(processor.tempo.load())) : 1 / jmax(.001, double(l.rate->get()));
            const int steps = jlimit(1, 48, roundToInt(CurveProcessor::outlineSeconds * bins / seconds) + 1);
            const auto wave = [&](auto peakAt) {
                std::array<float, size_t(bins)> tops;
                for (int b = 0; b < bins; ++b) { float sum = 0; int n = 0; for (int k = b; k < jmin(bins, b + steps); ++k, ++n) sum += jmin(1.f, peakAt(k)); tops[size_t(b)] = sum / float(n); }
                const auto peak = [&](int bin) { return tops[size_t(bin)] * half; };
                shape.clear(); shape.startNewSubPath(pixel(0, 0).x, middle);
                for (int b = 0; b < bins; ++b) shape.lineTo(pixel((b + .5) / bins, 0).x, middle - peak(b));
                shape.lineTo(pixel(1, 0).x, middle);
                for (int b = bins; --b >= 0;) shape.lineTo(pixel((b + .5) / bins, 0).x, middle + peak(b));
                shape.closeSubPath();
            };
            wave([&](int b) { return processor.waveformPeak(b); });
            g.setColour(theme::muted.withAlpha(heard ? .16f : .22f)); g.fillPath(shape);
            if (heard) { // what starts the curve, in front and lighter
                wave([&](int b) { return processor.sidePeak(b); });
                if (shape.getBounds().getHeight() > 1) { g.setColour(theme::text.withAlpha(.2f)); g.fillPath(shape); g.setColour(theme::text.withAlpha(.45f)); g.strokePath(shape, PathStrokeType(1)); }
            }
        }
        for (int n = 0; n < cs::curveCount; ++n) if (n != lane) {
            const auto& o = processor.lanes[size_t(n)];
            if (o.volume() || std::any_of(processor.targets().begin(), processor.targets().end(), [n](const auto& t) { return t.curve == n; })) { g.setColour(pictures::colourOf(n).withAlpha(.22f)); g.strokePath(pictures::path(o.shape.read(), r, viewStart, viewEnd), PathStrokeType(1.4f)); }
        }
        const auto line = pictures::path(curve, r, viewStart, viewEnd);
        Path fill = line; fill.lineTo(r.getBottomRight()); fill.lineTo(r.getBottomLeft()); fill.closeSubPath();
        g.setGradientFill(ColourGradient(colour.withAlpha(.24f), r.getTopLeft(), colour.withAlpha(.03f), r.getBottomLeft(), false)); g.fillPath(fill);
        g.setColour(colour); g.strokePath(line, PathStrokeType(2.4f, PathStrokeType::curved, PathStrokeType::rounded));
        if (const int over = tool != Tool::edit || (gesture != Gesture::none && gesture != Gesture::bend) ? -1 : gesture == Gesture::bend ? active : pointAt(hover) < 0 && !handleAt(hover) ? segmentAt(hover) : -1; over >= 0) {
            const double a = jmax(viewStart, curve.points[size_t(over)].x), b = jmin(viewEnd, curve.points[size_t(over) + 1].x);
            if (b > a) { const auto part = Rectangle<float>::leftTopRightBottom(pixel(a, 0).x, r.getY(), pixel(b, 0).x, r.getBottom()); g.setColour(colour.brighter(.5f)); g.strokePath(pictures::path(curve, part, a, b), PathStrokeType(3.2f, PathStrokeType::curved, PathStrokeType::rounded)); }
        }
        if (l.active.load()) {
            const double x = double(l.atPhase.load());
            const auto p = pixel(x, curve.evaluate(x));
            g.setColour(theme::text.withAlpha(.35f)); g.drawVerticalLine(roundToInt(p.x), r.getY(), r.getBottom());
            g.setColour(colour.withAlpha(.3f)); g.fillEllipse(Rectangle<float>(16, 16).withCentre(p));
            g.setColour(colour.brighter(.5f)); g.fillEllipse(Rectangle<float>(8, 8).withCentre(p));
        }
        if (lit >= 0 && lit < curve.count - 1 && curve.points[size_t(lit)].shape == cs::Shape::bezier) for (int w : { 1, 2 }) {
            const auto& p = curve.points[size_t(lit + w - 1)]; const auto h = handle(lit, w);
            g.setColour(theme::muted); g.drawLine({ pixel(p.x, p.y), h }, 1); g.fillRect(Rectangle<float>(8, 8).withCentre(h));
        }
    }
    const int over = gesture == Gesture::none ? tool == Tool::edit ? pointAt(hover) : -1 : gesture == Gesture::points ? active : -1;
    if (tool != Tool::draw) for (int i = 0; i < curve.count; ++i) {
        const auto& p = curve.points[size_t(i)];
        if (p.x < viewStart - 1e-9 || p.x > viewEnd + 1e-9) continue;
        const float size = i == over ? 14.f : marks[size_t(i)] ? 12.f : 10.f;
        const auto e = Rectangle<float>(size, size).withCentre(pixel(p.x, p.y));
        g.setColour(marks[size_t(i)] ? colour : theme::canvas); g.fillEllipse(e); g.setColour(colour); g.drawEllipse(e.reduced(.9f), 1.8f);
    }
    if (gesture == Gesture::box) { g.setColour(theme::accent.withAlpha(.1f)); g.fillRect(box); g.setColour(theme::accent.withAlpha(.6f)); g.drawRect(box, 1); }
    const auto tell = [&](Point<float> at, const String& words) {
        const float w = GlyphArrangement::getStringWidth(font(12), words) + 18;
        const auto b = Rectangle<float>(w, 20).withCentre({ at.x, at.y < r.getY() + 32 ? at.y + 22 : at.y - 22 }).constrainedWithin(whole.reduced(3));
        g.setColour(theme::control); g.fillRoundedRectangle(b, 4); g.setColour(theme::border); g.drawRoundedRectangle(b.reduced(.5f), 4, 1); g.setColour(theme::text); g.setFont(font(12)); g.drawText(words, b, Justification::centred);
    };
    const auto say = [&](double x, double y) { return place(x) + "   " + String(roundToInt(y * 100)) + "%"; };
    if (over >= 0) { const auto& p = curve.points[size_t(over)]; tell(pixel(p.x, p.y), say(p.x, p.y)); }
    else if (gesture == Gesture::draw || gesture == Gesture::line) { const auto v = value(hover, gesture == Gesture::line); tell(pixel(v.x, v.y), say(v.x, v.y)); }
    if (viewSpan < 1) { // where this part is in the whole cycle
        const auto bar = Rectangle<float>(r.getX(), whole.getBottom() - 5, r.getWidth(), 3);
        g.setColour(theme::control); g.fillRoundedRectangle(bar, 1.5f); g.setColour(theme::dim); g.fillRoundedRectangle(bar.getX() + bar.getWidth() * float(viewStart), bar.getY(), bar.getWidth() * float(viewSpan), 3, 1.5f);
    }
    g.setColour(theme::border); g.drawRoundedRectangle(whole.reduced(.5f), 6, 1);
}

void Graph::mouseDown(const MouseEvent& e) {
    grabKeyboardFocus();
    if (busy()) return;
    hover = last = e.position; before = curve; marksBefore = marks;
    const int point = pointAt(e.position), segment = point < 0 ? segmentAt(e.position) : -1;
    if (e.mods.isPopupMenu()) { showMenu(point, segment); return; }
    if (!plot().expanded(11).contains(e.position)) return;
    if (tool == Tool::draw) { gesture = Gesture::draw; forget(); mouseDrag(e); return; }
    if (tool == Tool::line) { gesture = Gesture::line; forget(); return; }
    if (const int w = point < 0 ? handleAt(e.position) : 0) { gesture = Gesture::handle; active = lit; which = w; return; }
    if (point >= 0) {
        if (e.mods.isCommandDown() || e.mods.isCtrlDown()) { marks[size_t(point)] = !marks[size_t(point)]; repaint(); return; }
        if (!marks[size_t(point)]) { marks.fill(false); marks[size_t(point)] = true; }
        gesture = Gesture::points; active = point; lit = point < curve.count - 1 ? point : point - 1;
    } else if (segment >= 0) { marks.fill(false); gesture = Gesture::bend; active = lit = segment; }
    else { if (!e.mods.isCommandDown()) { forget(); marksBefore = marks; } gesture = Gesture::box; box = {}; }
    repaint();
}
void Graph::mouseDrag(const MouseEvent& e) {
    hover = e.position;
    const bool snap = !e.mods.isAltDown();
    if (gesture == Gesture::draw) {
        const auto a = value(last, false), b = value(e.position, false);
        auto c = curve; cs::sketch(c, processor.view.snap && snap ? processor.view.grid : 64, a.x, a.y, b.x, b.y); last = e.position; change(c); return;
    }
    if (gesture == Gesture::none || !e.mouseWasDraggedSinceMouseDown()) return;
    auto c = before;
    if (gesture == Gesture::line) { const auto a = value(e.mouseDownPosition, snap), b = value(e.position, snap); cs::line(c, a.x, a.y, b.x, b.y); }
    else if (gesture == Gesture::points) {
        const auto& from = before.points[size_t(active)];
        auto v = value(e.position, snap);
        if (e.mods.isShiftDown()) v = { from.x + double(e.getOffsetFromDragStart().x) / double(plot().getWidth()) * viewSpan * .1, from.y - double(e.getOffsetFromDragStart().y) / double(plot().getHeight()) * .1 };
        cs::shift(before, c, marks, active, v.x, v.y);
    } else if (gesture == Gesture::bend) cs::bend(c, active, before.points[size_t(active)].tension, -double(e.getDistanceFromDragStartY()) / 110);
    else if (gesture == Gesture::handle) {
        const auto v = value(e.position, false); auto& p = c.points[size_t(active)];
        const double x = jlimit(0.0, 1.0, (v.x - p.x) / (c.points[size_t(active) + 1].x - p.x));
        if (which == 1) { p.handle1X = jmin(x, p.handle2X); p.handle1Y = v.y; } else { p.handle2X = jmax(x, p.handle1X); p.handle2Y = v.y; }
    } else { // box
        box = Rectangle<float>(e.mouseDownPosition, e.position).getIntersection(getLocalBounds().toFloat());
        for (int i = 0; i < curve.count; ++i) marks[size_t(i)] = marksBefore[size_t(i)] || box.contains(pixel(curve.points[size_t(i)].x, curve.points[size_t(i)].y));
        repaint(); return;
    }
    change(c);
}
void Graph::mouseUp(const MouseEvent&) {
    const auto was = std::exchange(gesture, Gesture::none);
    if (was == Gesture::none) return;
    if (was != Gesture::box && !(curve == before)) processor.keep(was == Gesture::points ? "Move points" : was == Gesture::draw ? "Draw" : was == Gesture::line ? "Line" : "Bend curve");
    repaint();
}
void Graph::mouseDoubleClick(const MouseEvent& e) {
    if (!plot().expanded(11).contains(e.position)) { viewStart = 0; viewSpan = 1; repaint(); return; }
    if (tool != Tool::edit) return;
    gesture = Gesture::none;
    auto c = curve;
    if (const int point = pointAt(e.position); point >= 0) { if (point > 0 && point < curve.count - 1) { c.erase(point); replace(c, "Remove point"); } return; }
    if (handleAt(e.position)) return;
    const auto v = value(e.position, !e.mods.isAltDown());
    const int added = cs::add(c, v.x, v.y);
    if (added < 0) return;
    replace(c, "Add point");
    marks[size_t(added)] = true;
}
void Graph::mouseMove(const MouseEvent& e) {
    hover = e.position;
    setMouseCursor(tool != Tool::edit ? MouseCursor::CrosshairCursor : pointAt(hover) >= 0 || handleAt(hover) ? MouseCursor::DraggingHandCursor : segmentAt(hover) >= 0 ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
}
void Graph::zoom(float at, double by) {
    if (busy()) return;
    const double anchor = jlimit(0.0, 1.0, double((at - plot().getX()) / plot().getWidth())), span = jlimit(.0625, 1.0, viewSpan * by);
    viewStart = jlimit(0.0, 1 - span, viewStart + anchor * (viewSpan - span)); viewSpan = span; repaint();
}
void Graph::mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) {
    if (busy()) return;
    const bool sideways = std::abs(w.deltaX) > std::abs(w.deltaY);
    if (sideways || e.mods.isShiftDown()) { viewStart = jlimit(0.0, 1 - viewSpan, viewStart - double(sideways ? w.deltaX : w.deltaY) * viewSpan); repaint(); }
    else zoom(e.position.x, std::exp(-double(w.deltaY)));
}
void Graph::removeMarked() {
    auto c = curve;
    for (int i = c.count - 2; i > 0; --i) if (marks[size_t(i)]) c.erase(i);
    replace(c, "Remove points");
}
bool Graph::keyPressed(const KeyPress& k) {
    if (busy()) return false;
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { removeMarked(); return true; }
    if (k == KeyPress('a', ModifierKeys::commandModifier, 0)) { for (int i = 0; i < curve.count; ++i) marks[size_t(i)] = true; repaint(); return true; }
    if (k == KeyPress::escapeKey && std::any_of(marks.begin(), marks.end(), [](bool m) { return m; })) { forget(); repaint(); return true; }
    return false;
}
String Graph::getTooltip() {
    if (busy()) return {};
    const auto p = getMouseXYRelative().toFloat();
    if (!plot().expanded(11).contains(p)) return viewSpan < 1 ? "Double-click here to see the whole cycle again" : String();
    if (tool == Tool::draw) return "Drag to draw. With Snap on, the grid sets how fine it is.";
    if (tool == Tool::line) return "Drag to replace this part with a straight line";
    if (pointAt(p) >= 0) return "Drag to move, double-click to remove. Cmd-click or drag a box to select several.\nHold Shift for fine control, or Alt to leave the grid.";
    if (segmentAt(p) >= 0) return "Drag up or down to bend, double-click to add a point. Right-click for other shapes.";
    return "Double-click to add a point. Scroll to zoom.";
}
void Graph::showMenu(int point, int segment) {
    const int i = segment >= 0 ? segment : point;
    const SafePointer<Graph> safe(this);
    PopupMenu menu;
    if (i >= 0 && i < curve.count - 1) {
        menu.addSectionHeader(point >= 0 ? "From this point on" : "This part");
        const auto now = curve.points[size_t(i)];
        const auto shape = [&](const String& name, cs::Shape s) { menu.addItem(name, true, now.shape == s, [safe, i, s] { if (safe && i < safe->curve.count - 1) { auto c = safe->curve; cs::setShape(c, i, s); safe->replace(c, "Shape"); safe->lit = i; } }); };
        shape("Straight", cs::Shape::linear); shape("Bend", cs::Shape::power); shape("S-curve", cs::Shape::smooth); shape("Sine", cs::Shape::sine); shape("Step", cs::Shape::step); shape(String::fromUTF8("B\xc3\xa9zier"), cs::Shape::bezier);
        menu.addItem("Remove bend", now.tension != 0, false, [safe, i] { if (safe && i < safe->curve.count - 1) { auto c = safe->curve; c.points[size_t(i)].tension = 0; safe->replace(c, "Remove bend"); } });
        menu.addSeparator();
    }
    if (point >= 0) {
        if (!marks[size_t(point)]) { marks.fill(false); marks[size_t(point)] = true; }
        const auto many = std::count(marks.begin(), marks.end(), true);
        menu.addItem(many > 1 ? "Remove " + String(many) + " points" : String("Remove point"), many > 1 || (point > 0 && point < curve.count - 1), false, [safe] { if (safe) safe->removeMarked(); });
    }
    menu.addItem("Select all points", [safe] { if (safe) { for (int n = 0; n < safe->curve.count; ++n) safe->marks[size_t(n)] = true; safe->repaint(); } });
    menu.addItem("See the whole cycle", viewSpan < 1, false, [safe] { if (safe) { safe->viewStart = 0; safe->viewSpan = 1; safe->repaint(); } });
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(PopupMenu::Options().withMousePosition());
}
