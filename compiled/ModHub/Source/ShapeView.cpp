#include "Views.h"
using namespace juce;
using theme::font;

Point<double> ShapeView::value(Point<float> p, bool snap) const {
    const auto r = plot();
    double x = jlimit(0.0, 1.0, double((p.x - r.getX()) / r.getWidth())), y = jlimit(0.0, 1.0, double((r.getBottom() - p.y) / r.getHeight()));
    if (snap && grid > 0) { const double g = std::round(x * grid) / grid; if (std::abs(g - x) * double(r.getWidth()) < 9) x = g; }
    if (snap) for (double level : { 0.0, .25, .5, .75, 1.0 }) if (std::abs(level - y) * double(r.getHeight()) < 5) y = level;
    return { x, y };
}
Point<float> ShapeView::handle(const hub::Points& p, int i, int which) const {
    const auto &a = p[size_t(i)], &b = p[size_t(i) + 1];
    return which == 1 ? pixel(a.x + (b.x - a.x) * a.handle1X, a.handle1Y) : pixel(a.x + (b.x - a.x) * a.handle2X, a.handle2Y);
}
int ShapeView::pointAt(Point<float> p) const {
    const auto* m = bench.chosen();
    int best = -1; float nearest = 10;
    if (m && !m->steps) for (int i = 0; i < int(m->points.size()); ++i) if (const float d = p.getDistanceFrom(pixel(m->points[size_t(i)].x, m->points[size_t(i)].y)); d < nearest) { nearest = d; best = i; }
    return best;
}
int ShapeView::segmentAt(Point<float> p) const {
    const auto* m = bench.chosen();
    if (!m || m->steps || !plot().expanded(4).contains(p)) return -1;
    const auto v = value(p, false);
    for (int i = 0; i + 1 < int(m->points.size()); ++i) if (v.x >= m->points[size_t(i)].x && v.x <= m->points[size_t(i) + 1].x) {
        const auto &a = m->points[size_t(i)], &b = m->points[size_t(i) + 1];
        const float y = pixel(0, cs::between(a, b, v.x)).y;
        return std::abs(y - p.y) < 12 ? i : -1;
    }
    return -1;
}
void ShapeView::set(hub::Points p, bool done, const String& name) { if (hub::isValid(p)) bench.edit(name, done, [&](auto& m) { m.points = p; }); }

void ShapeView::paint(Graphics& g) {
    const auto* m = bench.chosen();
    const auto whole = getLocalBounds().toFloat();
    g.setColour(theme::canvas); g.fillRoundedRectangle(whole, 6);
    if (!m) return;
    const auto r = plot();
    const auto colour = pictures::colourOf(m->slot).withAlpha(m->on ? 1.f : .45f);
    const auto reading = bench.plugin.now(m->slot);
    for (double y : { 0.0, .25, .5, .75, 1.0 }) { g.setColour(theme::border.withAlpha(y == .5 ? .8f : .4f)); g.drawHorizontalLine(roundToInt(pixel(0, y).y), r.getX(), r.getRight()); }
    if (m->steps) {
        const int count = int(m->levels.size());
        const float w = r.getWidth() / float(count);
        for (int i = 0; i <= count; ++i) { g.setColour(theme::border.withAlpha(i % 4 == 0 ? .9f : .4f)); g.drawVerticalLine(roundToInt(r.getX() + float(i) * w), r.getY(), r.getBottom()); }
        const int playing = jlimit(0, count - 1, int(reading.phase * float(count)));
        pictures::steps(g, m->levels, r, colour, playing);
        if (const int over = int((hover.x - r.getX()) / w); r.contains(hover) && over < count) { g.setColour(theme::text); g.setFont(font(12)); g.drawText(String(roundToInt(m->levels[size_t(over)] * 100)) + "%", Rectangle<float>(r.getX() + float(over) * w - 20, r.getY() + 2, w + 40, 14), Justification::centred); }
    } else {
        const int divisions = grid > 0 ? grid : 4;
        for (int i = 0; i <= divisions; ++i) { g.setColour(theme::border.withAlpha(i * 4 % divisions == 0 ? .9f : .35f)); g.drawVerticalLine(roundToInt(r.getX() + r.getWidth() * float(i) / float(divisions)), r.getY(), r.getBottom()); }
        pictures::stroke(g, pictures::curve(m->points, r), r, colour, 2.4f);
        const int over = gesture == Gesture::none ? pointAt(hover) : gesture == Gesture::point ? active : -1;
        for (int i = 0; i + 1 < int(m->points.size()); ++i) if (m->points[size_t(i)].shape == cs::Shape::bezier && (lit == i || lit == i + 1)) for (int k : { 1, 2 }) {
            const auto h = handle(m->points, i, k), p = pixel(m->points[size_t(i + k - 1)].x, m->points[size_t(i + k - 1)].y);
            g.setColour(theme::muted); g.drawLine({ p, h }, 1); g.fillRect(Rectangle<float>(7, 7).withCentre(h));
        }
        if (!pencil) for (int i = 0; i < int(m->points.size()); ++i) {
            const auto e = Rectangle<float>(i == over ? 13.f : 10.f, i == over ? 13.f : 10.f).withCentre(pixel(m->points[size_t(i)].x, m->points[size_t(i)].y));
            g.setColour(i == lit ? colour : theme::canvas); g.fillEllipse(e); g.setColour(colour); g.drawEllipse(e.reduced(.9f), 1.8f);
        }
        if (over >= 0) {
            const auto& p = m->points[size_t(over)]; const auto at = pixel(p.x, p.y);
            const auto box = Rectangle<float>(82, 18).withCentre({ at.x, at.y < r.getY() + 30 ? at.y + 20 : at.y - 20 }).constrainedWithin(whole.reduced(2));
            g.setColour(theme::control); g.fillRoundedRectangle(box, 4); g.setColour(theme::text); g.setFont(font(12)); g.drawText(String(p.x * 100, 1) + "   " + String(roundToInt(p.y * 100)) + "%", box, Justification::centred);
        }
    }
    if (bench.plugin.isLive(m->slot)) {
        const auto x = r.getX() + r.getWidth() * reading.phase;
        g.setColour(theme::text.withAlpha(.35f)); g.drawVerticalLine(roundToInt(x), r.getY(), r.getBottom());
        if (!m->steps || m->glide > 0) pictures::dot(g, { x, r.getBottom() - r.getHeight() * reading.value }, colour);
    }
    g.setColour(theme::border); g.drawRoundedRectangle(whole.reduced(.5f), 6, 1);
}
void ShapeView::setSteps(Point<float> p) { // every step the mouse went over, even in a fast drag
    const auto r = plot();
    const int count = int(levels.size());
    const auto stepOf = [&](float x) { return jlimit(0, count - 1, int((x - r.getX()) / r.getWidth() * float(count))); };
    const int a = stepOf(last.x), b = stepOf(p.x);
    for (int i = jmin(a, b); i <= jmax(a, b); ++i) { const float y = a == b ? p.y : last.y + (p.y - last.y) * float(i - a) / float(b - a); levels[size_t(i)] = value({ p.x, y }, true).y; }
    last = p;
    bench.edit("Steps", false, [&](auto& m) { m.levels = levels; });
}
// Freehand: a point on each division the mouse crosses, replacing what was there.
void ShapeView::sketch(Point<float> p) {
    const int divisions = grid > 0 ? grid : 64;
    const auto a = value(last, false), b = value(p, false);
    const auto put = [&](int k, double y) {
        const double x = double(k) / divisions, reach = .5 / divisions;
        cs::Point fresh; fresh.x = x; fresh.y = y; fresh.shape = cs::Shape::linear; fresh.handle1Y = fresh.handle2Y = y;
        if (k == 0) { now.front() = fresh; return; }
        if (k == divisions) { now.back() = fresh; return; }
        std::erase_if(now, [&](const auto& q) { return q.x > 0 && q.x < 1 && std::abs(q.x - x) < reach; });
        now.insert(std::upper_bound(now.begin(), now.end(), x, [](double v, const auto& q) { return v < q.x; }), fresh);
    };
    const int from = roundToInt(a.x * divisions), to = roundToInt(b.x * divisions);
    for (int k = jmin(from, to); k <= jmax(from, to); ++k) put(k, from == to ? b.y : a.y + (b.y - a.y) * (k - from) / (to - from));
    last = p;
    set(now, false, {});
}
void ShapeView::mouseDown(const MouseEvent& e) {
    grabKeyboardFocus();
    const auto* m = bench.chosen();
    if (!m || gesture != Gesture::none) return;
    bench.pin();
    last = e.position;
    if (m->steps) { gesture = Gesture::steps; levels = m->levels; setSteps(e.position); return; }
    before = now = m->points;
    const int point = pointAt(e.position), segment = point < 0 ? segmentAt(e.position) : -1;
    if (e.mods.isPopupMenu()) { showMenu(point, segment, e.position); bench.unpin(); return; }
    if (pencil) { gesture = Gesture::draw; sketch(e.position); return; }
    for (int i = 0; i + 1 < int(before.size()); ++i) if (before[size_t(i)].shape == cs::Shape::bezier && (lit == i || lit == i + 1)) for (int k : { 1, 2 })
        if (e.position.getDistanceFrom(handle(before, i, k)) < 8 && point < 0) { gesture = Gesture::handle; active = i; whichHandle = k; return; }
    lit = point >= 0 ? point : segment;
    if (point >= 0) { gesture = Gesture::point; active = point; }
    else if (segment >= 0) { gesture = Gesture::bend; active = segment; }
    else bench.unpin();
}
void ShapeView::mouseDrag(const MouseEvent& e) {
    if (gesture == Gesture::steps) { setSteps(e.position); return; }
    if (gesture == Gesture::draw) { sketch(e.position); return; }
    if (gesture == Gesture::none || !e.mouseWasDraggedSinceMouseDown()) return;
    now = before;
    const auto v = value(e.position, !e.mods.isAltDown());
    auto& p = now[size_t(active)];
    if (gesture == Gesture::point) {
        const double dy = v.y - p.y;
        p.y = v.y; p.handle1Y = jlimit(0.0, 1.0, p.handle1Y + dy);
        if (active > 0) { auto& q = now[size_t(active) - 1]; q.handle2Y = jlimit(0.0, 1.0, q.handle2Y + dy); }
        if (active > 0 && active + 1 < int(now.size())) p.x = jlimit(now[size_t(active) - 1].x + cs::Curve::separation, now[size_t(active) + 1].x - cs::Curve::separation, v.x);
        // The ends meet when it loops, so they move together unless Cmd is held.
        if (const auto* m = bench.chosen(); m && !m->once && !e.mods.isCommandDown() && std::abs(before.front().y - before.back().y) < 1e-6) { if (active == 0) now.back().y = v.y; else if (active + 1 == int(now.size())) now.front().y = v.y; }
    } else if (gesture == Gesture::handle) {
        const auto free = value(e.position, false);
        const double x = jlimit(0.0, 1.0, (free.x - p.x) / (now[size_t(active) + 1].x - p.x));
        if (whichHandle == 1) { p.handle1X = jmin(x, p.handle2X); p.handle1Y = free.y; } else { p.handle2X = jmax(x, p.handle1X); p.handle2Y = free.y; }
    } else {
        if (p.shape != cs::Shape::smooth) { if (p.shape != cs::Shape::power) p.tension = 0; p.shape = cs::Shape::power; }
        const double up = now[size_t(active) + 1].y >= p.y ? 1 : -1;
        p.tension = jlimit(-1.0, 1.0, p.tension + up * double(e.getDistanceFromDragStartY()) / 110);
        if (std::abs(p.tension) < .04) p.tension = 0;
    }
    set(now, false, {});
}
void ShapeView::mouseUp(const MouseEvent&) {
    if (gesture == Gesture::steps) bench.edit("Steps", true, [&](auto& m) { m.levels = levels; });
    else if (gesture != Gesture::none && now != before) set(now, true, gesture == Gesture::draw ? "Draw shape" : "Shape");
    gesture = Gesture::none;
    bench.unpin();
}
void ShapeView::mouseDoubleClick(const MouseEvent& e) {
    const auto* m = bench.chosen();
    if (!m || m->steps || pencil) return;
    auto p = m->points;
    if (const int point = pointAt(e.position); point >= 0) { // removes one
        if (point > 0 && point + 1 < int(p.size())) { p.erase(p.begin() + point); lit = -1; set(p, true, "Remove point"); }
        return;
    }
    const auto v = value(e.position, !e.mods.isAltDown());
    const auto after = std::upper_bound(p.begin(), p.end(), v.x, [](double x, const auto& q) { return x < q.x; });
    if (after == p.begin() || after == p.end() || p.size() >= 256) return;
    auto fresh = *(after - 1); // goes on in the same way
    if (fresh.shape == cs::Shape::bezier || fresh.shape == cs::Shape::sine) { fresh.shape = cs::Shape::smooth; fresh.tension = 0; (after - 1)->shape = cs::Shape::smooth; (after - 1)->tension = 0; }
    fresh.x = v.x; fresh.y = v.y; fresh.handle1Y = fresh.handle2Y = v.y;
    lit = int(after - p.begin());
    p.insert(after, fresh);
    set(p, true, "Add point");
}
bool ShapeView::keyPressed(const KeyPress& key) {
    const auto* m = bench.chosen();
    if (!m || m->steps || (key != KeyPress::deleteKey && key != KeyPress::backspaceKey) || lit <= 0 || lit + 1 >= int(m->points.size())) return false;
    auto p = m->points; p.erase(p.begin() + lit); lit = -1; set(p, true, "Remove point");
    return true;
}
void ShapeView::mouseMove(const MouseEvent& e) {
    hover = e.position;
    const auto* m = bench.chosen();
    setMouseCursor(!m || m->steps || pencil ? MouseCursor::CrosshairCursor : pointAt(hover) >= 0 ? MouseCursor::DraggingHandCursor : segmentAt(hover) >= 0 ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
}
String ShapeView::getTooltip() {
    const auto* m = bench.chosen();
    if (!m || gesture != Gesture::none) return {};
    if (m->steps) return "Drag across to draw the steps";
    if (pencil) return "Drag to draw. The grid sets how fine it is.";
    const auto p = getMouseXYRelative().toFloat();
    if (pointAt(p) >= 0) return "Drag to move, double-click to remove. Hold Alt to leave the grid.";
    if (segmentAt(p) >= 0) return "Drag up or down to bend, double-click to add a point. Right-click for other shapes.";
    return "Double-click to add a point";
}
void ShapeView::showMenu(int point, int segment, Point<float> where) {
    const auto* m = bench.chosen();
    if (!m) return;
    const int i = segment >= 0 ? segment : point;
    const auto p = m->points;
    const SafePointer<ShapeView> safe(this);
    PopupMenu menu;
    if (i >= 0 && i + 1 < int(p.size())) {
        const auto shape = [&](const char* name, cs::Shape s) {
            menu.addItem(name, true, p[size_t(i)].shape == s, [safe, i, p, s] {
                if (!safe) return;
                auto next = p; auto &a = next[size_t(i)], &b = next[size_t(i) + 1];
                a.shape = s; a.tension = 0;
                if (s == cs::Shape::bezier) { a.handle1X = 1. / 3; a.handle2X = 2. / 3; a.handle1Y = a.y; a.handle2Y = b.y; safe->lit = i; }
                safe->set(next, true, "Shape");
            });
        };
        menu.addSectionHeader("From here to the next point");
        shape("Straight", cs::Shape::linear); shape("Bend", cs::Shape::power); shape("S-curve", cs::Shape::smooth); shape("Step", cs::Shape::step); shape("Bezier", cs::Shape::bezier);
        menu.addSeparator();
    }
    if (point >= 0) menu.addItem("Remove point", point > 0 && point + 1 < int(p.size()), false, [safe, point, p] { if (safe) { auto next = p; next.erase(next.begin() + point); safe->lit = -1; safe->set(next, true, "Remove point"); } });
    menu.addItem("Turn upside down", [safe, p] { if (safe) { auto next = p; for (auto& q : next) { q.y = 1 - q.y; q.handle1Y = 1 - q.handle1Y; q.handle2Y = 1 - q.handle2Y; } safe->set(next, true, "Turn upside down"); } });
    menu.setLookAndFeel(&getLookAndFeel());
    const auto at = localPointToGlobal(where).toInt();
    menu.showMenuAsync(PopupMenu::Options().withTargetScreenArea({ at.x, at.y, 1, 1 }));
}
