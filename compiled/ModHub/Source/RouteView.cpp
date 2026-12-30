#include "Views.h"
using namespace juce;
using theme::font;
using hub::Field;
using hub::Type;

String Workbench::placeOf(const hub::Route& r) const {
    if (r.rides()) { hub::Route on = r; on.slot = r.through; on.through = -1; const auto* m = scene().at(r.through); return (m ? nameOf(*m) : String()) + " to " + placeOf(on); }
    if (r.output >= 0) { const auto* t = plugin.model().target(r.output); return t ? theme::utf8(t->name) : String(); }
    const auto* m = scene().at(r.into);
    return (m ? nameOf(*m) : String()) + " " + String(hub::fieldNames[int(r.field)]).toLowerCase();
}
void Workbench::setScales(int slot, int id, bool on) {
    editScene(on ? "Scale the others" : "Add to the others", true, [&](auto& s) {
        for (auto& r : s.routes) if (r.slot == slot && r.id() == id && r.scales != on) {
            r.scales = on; r.curve = 0; r.from = 0; r.to = 1;
            if (on || r.rides()) continue;
            if (const auto* t = plugin.model().target(r.output)) std::tie(r.from, r.to) = plugin.firstRange(*t); else std::tie(r.from, r.to) = s.firstRange(r.into, r.field);
        }
    });
}

RouteView::RouteView(Workbench& b, RangeList::Owner& a) : bench(b), all(a), strip(*this, { {}, "Where it is when the modulator is at 0%", "Where it is at 100%. Put it on the left to go down.", {}, {}, {}, "This parameter already has automation or modulation, so ModHub is leaving it alone." }, true),
    mode({ "Add", "Scale" }, "When several modulators move the same thing.\nAdd: their movements add up.\nScale: this one sets how much of the others gets through.", [this](int n) { if (wire >= 0) bench.setScales(bench.plugin.selected, wire, n == 1); }) {
    setWantsKeyboardFocus(true);
    for (auto* c : std::initializer_list<Component*> { &strip, &mode, &remove }) addChildComponent(c);
    remove.setTooltip("Remove this connection");
    remove.onClick = [this] { removeWire(); };
}
void RouteView::resized() {
    auto r = getLocalBounds().removeFromBottom(stripHeight);
    auto right = r.removeFromRight(mode.width() + 12);
    strip.setBounds(r);
    right.removeFromLeft(12);
    mode.setBounds(right.removeFromTop(28)); right.removeFromTop(4); remove.setBounds(right.removeFromTop(28));
    arrange(true);
}
void RouteView::tick() {
    if (from < 0 || !dragging) arrange(false);
    const auto* w = find(bench.plugin.selected, wire);
    if (!w) wire = -1;
    strip.setVisible(w != nullptr); remove.setVisible(w != nullptr);
    mode.setVisible(w && (w->route.scales || bench.scene().hasOthers(w->route)));
    remove.setTopLeftPosition(remove.getX(), mode.isVisible() ? mode.getBottom() + 4 : strip.getY() + (stripHeight - remove.getHeight()) / 2);
    if (w) { mode.choose(w->route.scales ? 1 : 0); strip.tick(); }
    repaint();
}

// ---- Where everything goes ----

void RouteView::arrange(bool now) {
    const auto& s = bench.scene();
    // Each modulator goes to the right of those that move it, except where that would go round in a circle.
    std::vector<hub::Route> inside;
    for (const auto& r : s.routes) if (!r.rides() && r.output < 0 && s.at(r.slot) && s.at(r.into)) inside.push_back(r);
    looping.clear();
    std::array<int, hub::maxModulators> seen {}; // 1 while it's being followed, 2 when done
    const std::function<void(int)> follow = [&](int slot) {
        seen[size_t(slot)] = 1;
        for (const auto& r : inside) if (r.slot == slot) { if (seen[size_t(r.into)] == 1) looping.push_back({ r.slot, r.id() }); else if (seen[size_t(r.into)] == 0) follow(r.into); }
        seen[size_t(slot)] = 2;
    };
    for (bool startsHere : { true, false }) for (const auto& m : s.modulators) if (seen[size_t(m.slot)] == 0 && startsHere != std::any_of(inside.begin(), inside.end(), [&](const auto& r) { return r.into == m.slot; })) follow(m.slot);
    const auto loops = [&](const hub::Route& r) { return std::find(looping.begin(), looping.end(), std::pair { r.slot, r.id() }) != looping.end(); };
    column.fill(0);
    int columns = 1;
    for (size_t pass = 0; pass < s.modulators.size(); ++pass) for (const auto& r : inside) if (!loops(r)) { auto& to = column[size_t(r.into)]; to = jmax(to, column[size_t(r.slot)] + 1); columns = jmax(columns, to + 1); }
    std::array<int, hub::maxModulators> tall {};
    for (const auto& m : s.modulators) ++tall[size_t(column[size_t(m.slot)])];

    auto area = canvas().toFloat().reduced(16, 14);
    if (!looping.empty()) { area.removeFromLeft(34); area.removeFromBottom(jmin(24.f, 6 * float(looping.size()) + 4)); }
    const float effectWidth = jlimit(190.f, 260.f, area.getWidth() * .23f), tallest = float(jmax(1, *std::max_element(tall.begin(), tall.end())));
    left = area.getX(); pitch = (area.getWidth() - effectWidth) / float(columns); nodeWidth = jlimit(56.f, 180.f, pitch - 58); floorY = area.getBottom();
    const float height = jlimit(38.f, 66.f, area.getHeight() / tallest - 10);

    effects.clear();
    const auto add = [&](const std::string& guid, const String& number, const String& name, bool missing) {
        Effect e; e.guid = guid; e.number = number; e.name = name; e.missing = missing;
        for (const auto& r : s.routes) if (r.output >= 0 && !r.rides()) if (const auto* t = bench.plugin.model().target(r.output); t && t->guid == guid && std::find(e.outputs.begin(), e.outputs.end(), r.output) == e.outputs.end()) e.outputs.push_back(r.output);
        std::sort(e.outputs.begin(), e.outputs.end());
        effects.push_back(std::move(e));
    };
    for (const auto& fx : bench.plugin.link.chain()) if (!fx.self) add(fx.guid.toStdString(), String(fx.index + 1).paddedLeft('0', 2), fx.name, false);
    for (const auto& t : bench.plugin.model().targets) if (std::none_of(effects.begin(), effects.end(), [&](const auto& e) { return e.guid == t.guid; })) { add(t.guid, {}, theme::utf8(t.fx), bench.plugin.link.connected()); if (effects.back().outputs.empty()) effects.pop_back(); }

    std::map<std::string, Box> next;
    const auto glide = [&](const std::string& key, Box goal) {
        if (const auto was = shown.find(key); !now && was != shown.end()) {
            const auto& w = was->second; const auto near = [](float x, float y) { return std::abs(x - y) < .5f ? y : x + (y - x) * .3f; };
            goal = { near(w.getX(), goal.getX()), near(w.getY(), goal.getY()), near(w.getWidth(), goal.getWidth()), near(w.getHeight(), goal.getHeight()) };
        }
        next[key] = goal; return goal;
    };
    const auto top = [&](float tallness) { return area.getY() + jmax(0.f, (area.getHeight() - tallness) / 2); };
    float stack = -10; for (const auto& e : effects) stack += 40 + 26 * float(e.outputs.size());
    float highest = stack, y = top(stack);
    std::array<float, hub::maxTargets> socketY {};
    for (auto& e : effects) {
        const float h = 30 + 26 * float(e.outputs.size());
        for (size_t n = 0; n < e.outputs.size(); ++n) socketY[size_t(e.outputs[n])] = y + 41 + 26 * float(n);
        e.box = glide(e.guid, { area.getRight() - effectWidth, y, effectWidth, h }); y += h + 10;
    }

    // Down each column go its modulators, and a lane for every wire that passes it on the way to something further on.
    nodes.clear(); lanes.clear();
    std::array<float, hub::maxModulators> middle {};
    for (int c = 0; c < columns; ++c) {
        struct Item { float key = 0; int slot = -1; const hub::Route* route = nullptr; };
        std::vector<Item> items;
        int passing = 0;
        for (const auto& m : s.modulators) if (column[size_t(m.slot)] == c) {
            float sum = 0; int n = 0;
            if (c > 0) for (const auto& r : s.routes) if (!r.rides()) { if (r.output < 0 && r.into == m.slot && column[size_t(r.slot)] < c) { sum += middle[size_t(r.slot)]; ++n; } else if (r.output >= 0 && r.slot == m.slot) { sum += socketY[size_t(r.output)]; ++n; } }
            items.push_back({ c == 0 ? float(m.slot) : n ? sum / float(n) : area.getCentreY(), m.slot, nullptr });
        }
        for (const auto& r : s.routes) if (s.at(r.slot) && !loops(r)) {
            const int first = column[size_t(r.slot)], last = r.rides() ? column[size_t(r.through)] + 1 : r.output >= 0 ? columns : column[size_t(r.into)];
            if (c <= first || c >= last) continue;
            const float start = middle[size_t(r.slot)], share = float(c - first) / float(last - first);
            items.push_back({ r.output >= 0 && !r.rides() ? start + (socketY[size_t(r.output)] - start) * share : start, -1, &r }); ++passing;
        }
        std::stable_sort(items.begin(), items.end(), [](const auto& p, const auto& q) { return p.key < q.key; });
        const float solid = float(tall[size_t(c)]) * (height + 10), lane = passing ? jlimit(5.f, 16.f, (area.getHeight() - solid) / float(passing)) : 0, total = solid + lane * float(passing) - 10;
        highest = jmax(highest, total);
        float at = top(total);
        for (const auto& i : items) {
            if (i.slot >= 0) { middle[size_t(i.slot)] = at + height / 2; nodes.push_back({ i.slot, glide("m" + std::to_string(i.slot), { columnX(c), at, nodeWidth, height }) }); at += height + 10; }
            else { const auto key = std::pair { i.route->slot, i.route->id() }; lanes[key].push_back({ c, glide("w" + std::to_string(key.first) + "/" + std::to_string(key.second) + "/" + std::to_string(c), { 0, at + lane / 2 - 5, 0, 0 }).getY() }); at += lane; }
        }
    }
    contentHeight = int(highest);
    scrollY = jlimit(0, jmax(0, contentHeight - int(area.getHeight())), scrollY);
    const float up = -float(scrollY);
    for (auto& n : nodes) n.box.translate(0, up);
    for (auto& e : effects) e.box.translate(0, up);
    for (auto& [key, all_] : lanes) for (auto& l : all_) l.second += up;
    shown = std::move(next);
    string();
}
RouteView::Box RouteView::socket(const Effect& e, size_t n) const { return { e.box.getX(), e.box.getY() + 28 + 26 * float(n), e.box.getWidth(), 26 }; }
Point<float> RouteView::portOf(int slot, bool second) const {
    const auto* m = bench.scene().at(slot);
    for (const auto& n : nodes) if (n.slot == slot) return { n.box.getRight(), m && m->type == Type::pad ? n.box.getY() + n.box.getHeight() * (second ? .72f : .28f) : n.box.getCentreY() };
    return {};
}
Point<float> RouteView::fieldOf(int slot, Field field) const {
    const auto* m = bench.scene().at(slot);
    for (const auto& n : nodes) if (n.slot == slot && m) {
        const auto fields = fieldsOf(*m);
        const auto at = std::find(fields.begin(), fields.end(), field) - fields.begin();
        return { n.box.getX() + n.box.getWidth() * (float(at) + .5f) / float(fields.size()), n.box.getCentreY() };
    }
    return {};
}
Point<float> RouteView::socketOf(int output) const { for (const auto& e : effects) for (size_t n = 0; n < e.outputs.size(); ++n) if (e.outputs[n] == output) return { e.box.getX(), socket(e, n).getCentreY() }; return {}; }
Point<float> RouteView::middleOf(int slot, int id) const { const auto* w = find(slot, id); return w ? w->knot : Point<float>(); }
std::vector<Field> RouteView::fieldsOf(const hub::Modulator& m) { std::vector<Field> f; for (int n = 0; n < hub::fieldCount; ++n) if (hub::hasField(m.type, Field(n))) f.push_back(Field(n)); return f; }
void RouteView::string() {
    wires.clear();
    const auto& s = bench.scene();
    const auto run = [this](const hub::Route& r, Point<float> end) {
        Wire w; w.route = r; w.id = r.id(); w.start = portOf(r.slot, r.second); w.end = end;
        auto& p = w.path; p.startNewSubPath(w.start);
        for (size_t n = 0; n < looping.size(); ++n) if (looping[n] == std::pair { r.slot, w.id }) { // back underneath everything
            const float under = floorY + 8 + 6 * float(jmin(size_t(2), n)), out = w.start.x + 18, in = end.x - 18;
            for (auto q : { Point<float>(out, w.start.y), { out, under }, { in, under }, { in, end.y }, end }) p.lineTo(q);
            p = p.createPathWithRoundedCorners(12);
            w.loops = true; w.knot = { (out + in) / 2, under };
        }
        if (!w.loops) {
            auto at = w.start; bool first = true;
            const auto to = [&](Point<float> q) {
                const float bend = q.x > at.x ? jmax(18.f, (q.x - at.x) * .5f) : 60.f;
                const auto b = at.translated(bend, 0), c = q.translated(-bend, 0);
                p.cubicTo(b, c, q);
                if (first) { constexpr float t = .55f, u = 1 - t; w.knot = at * (u * u * u) + b * (3 * u * u * t) + c * (3 * u * t * t) + q * (t * t * t); first = false; }
                at = q;
            };
            if (const auto found = lanes.find({ r.slot, w.id }); found != lanes.end()) for (auto [c, y] : found->second) { to({ columnX(c) - 4, y }); at = { columnX(c) + nodeWidth + 4, y }; p.lineTo(at); }
            to(end);
        }
        wires.push_back(std::move(w));
    };
    for (const auto& r : s.routes) if (!r.rides()) {
        if (r.output >= 0) { if (const auto end = socketOf(r.output); !end.isOrigin()) run(r, end); continue; }
        const auto* m = s.at(r.into);
        for (const auto& n : nodes) if (m && n.slot == r.into) { const auto f = fieldsOf(*m); run(r, { n.box.getX(), n.box.getY() + n.box.getHeight() * (float(std::find(f.begin(), f.end(), r.field) - f.begin()) + 1) / float(f.size() + 1) }); }
    }
    for (const auto& r : s.routes) if (r.rides()) if (const auto* c = s.carrier(r)) if (const auto* w = find(c->slot, c->id())) { const auto knot = w->knot; run(r, knot); }
}

// ---- Finding things ----

const RouteView::Node* RouteView::nodeAt(Point<float> p) const { for (const auto& n : nodes) if (n.box.expanded(8, 3).contains(p)) return &n; return nullptr; }
const RouteView::Wire* RouteView::find(int slot, int id) const { for (const auto& w : wires) if (w.route.slot == slot && w.id == id) return &w; return nullptr; }
const RouteView::Wire* RouteView::wireAt(Point<float> p, float reach, int notFrom) const {
    const Wire* best = nullptr;
    for (const auto& w : wires) {
        if (notFrom >= 0 && (w.route.rides() || w.route.slot == notFrom)) continue;
        Point<float> on; w.path.getNearestPoint(p, on);
        if (const float d = on.getDistanceFrom(p); d < reach) { reach = d; best = &w; }
    }
    return best;
}
RouteView::Drop RouteView::dropAt(Point<float> p) const {
    using Kind = Drop::Kind;
    Drop d;
    if (!canvas().toFloat().contains(p)) return d;
    if (const auto* n = nodeAt(p)) {
        d.slot = n->slot; d.box = n->box; d.kind = n->slot == from ? Kind::own : Kind::field;
        const auto f = fieldsOf(*bench.scene().at(n->slot));
        d.field = f[size_t(jlimit(0, int(f.size()) - 1, int((p.x - n->box.getX()) / n->box.getWidth() * float(f.size()))))];
        return d;
    }
    for (const auto& e : effects) if (e.box.expanded(10, 3).contains(p)) {
        d.kind = Kind::effect; d.guid = e.guid; d.box = e.box;
        for (size_t n = 0; n < e.outputs.size(); ++n) if (const auto r = socket(e, n); p.y >= r.getY() && p.y < r.getBottom()) { d.kind = Kind::socket; d.output = e.outputs[n]; d.box = r; }
        if (e.missing && d.kind == Kind::effect) d.kind = Kind::none;
        return d;
    }
    if (const auto* w = wireAt(p, 11, from)) { d.kind = Kind::wire; d.slot = w->route.slot; d.id = w->id; return d; }
    d.kind = Kind::empty;
    return d;
}

// ---- The mouse ----

void RouteView::choose(int slot, int id) { bench.select(slot); wire = id; tick(); }
void RouteView::mouseDown(const MouseEvent& e) {
    if (e.y >= canvas().getBottom()) return;
    grabKeyboardFocus();
    from = -1; dragging = false; pointer = e.position;
    if (const auto* n = nodeAt(e.position)) {
        const int slot = n->slot; const auto* m = bench.scene().at(slot);
        fromSecond = m && m->type == Type::pad && e.position.y > n->box.getCentreY();
        choose(slot, -1); from = slot;
        return;
    }
    if (const auto* w = wireAt(e.position, 8)) {
        const int slot = w->route.slot, id = w->id; const bool scales = w->route.scales, others = bench.scene().hasOthers(w->route);
        choose(slot, id);
        if (!e.mods.isPopupMenu()) return;
        const SafePointer<RouteView> safe(this);
        PopupMenu menu;
        menu.addItem("Add to the others", scales || others, !scales, [safe, slot, id] { if (safe) safe->bench.setScales(slot, id, false); });
        menu.addItem("Scale the others", scales || others, scales, [safe, slot, id] { if (safe) safe->bench.setScales(slot, id, true); });
        menu.addSeparator();
        menu.addItem("Remove", [safe] { if (safe) safe->removeWire(); });
        menu.setLookAndFeel(&getLookAndFeel());
        menu.showMenuAsync(PopupMenu::Options());
        return;
    }
    wire = -1; tick();
}
void RouteView::mouseDrag(const MouseEvent& e) { if (from >= 0 && (dragging || e.getDistanceFromDragStart() > 5)) { dragging = true; pointer = e.position; repaint(); } }
void RouteView::mouseUp(const MouseEvent& e) {
    if (std::exchange(dragging, false) && bench.scene().at(from)) finish(dropAt(e.position));
    from = -1;
    tick();
}
void RouteView::finish(const Drop& d) {
    using Kind = Drop::Kind;
    const int slot = from; const bool second = fromSecond;
    if (d.kind == Kind::empty || d.kind == Kind::effect) { bench.pickFor(slot, second, d.guid); return; }
    auto next = bench.plugin.model();
    auto& s = *next.scene(bench.number());
    hub::Route made; made.slot = slot; made.second = second; // to choose it, whether it's new or was there already
    bool added = false;
    if (d.kind == Kind::field) { made.into = d.slot; made.field = d.field; added = s.join(slot, second, d.slot, d.field); }
    else if (d.kind == Kind::socket) { const auto* t = next.target(d.output); if (!t) return; made.output = d.output; added = bench.plugin.map(next, bench.number(), slot, second, std::string(t->guid), t->param); }
    else if (d.kind == Kind::wire) { const auto* w = find(d.slot, d.id); if (!w) return; made = w->route; made.slot = slot; made.second = second; made.through = w->route.slot; made.throughSecond = w->route.second; added = s.ride(slot, second, hub::Route(w->route)); }
    else return;
    if (added) { bench.plugin.apply(next, "Connect"); bench.changed(); }
    string();
    choose(slot, made.id());
}
void RouteView::removeWire() { if (wire >= 0) { all.removeRange(wire); wire = -1; tick(); } }
bool RouteView::keyPressed(const KeyPress& key) {
    if (wire < 0 || (key != KeyPress::deleteKey && key != KeyPress::backspaceKey)) return false;
    removeWire();
    return true;
}
void RouteView::mouseMove(const MouseEvent& e) { hover = e.getPosition(); setMouseCursor(nodeAt(e.position) ? MouseCursor::CrosshairCursor : wireAt(e.position, 8) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); }
void RouteView::mouseDoubleClick(const MouseEvent& e) {
    if (const auto* n = nodeAt(e.position)) { bench.select(n->slot); bench.openShape(); return; }
    for (const auto& x : effects) if (x.box.contains(e.position)) bench.plugin.link.open(x.guid);
}
void RouteView::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& w) { if (!dragging) { scrollY -= roundToInt(w.deltaY * 200); arrange(true); repaint(); } }
String RouteView::getTooltip() {
    const auto p = getMouseXYRelative().toFloat();
    if (dragging || p.y >= float(canvas().getBottom())) return {};
    if (nodeAt(p)) return "Drag to whatever it should move. Double-click to edit it.";
    if (const auto* w = wireAt(p, 8)) { const auto* m = bench.scene().at(w->route.slot); return (m ? bench.nameOf(*m) : String()) + (w->route.scales ? " scales " : " moves ") + bench.placeOf(w->route) + (w->route.rides() ? "" : "\nDrop a modulator on this to move how much gets through."); }
    for (const auto& e : effects) if (e.box.contains(p)) return "Double-click to open the effect";
    return {};
}
std::vector<RangeList::Row> RouteView::ranges() {
    auto rows = all.ranges();
    std::erase_if(rows, [this](const auto& r) { return r.id != wire; });
    return rows;
}

// ---- Drawing ----

void RouteView::drawNode(Graphics& g, const Node& n) {
    const auto* m = bench.scene().at(n.slot);
    if (!m) return;
    const bool lit = n.slot == bench.plugin.selected, over = n.box.contains(hover.toFloat());
    const auto colour = pictures::colourOf(n.slot);
    const auto f = n.box.reduced(.5f);
    g.setColour(lit ? theme::control : over ? theme::panel.brighter(.05f) : theme::panel); g.fillRoundedRectangle(f, 6);
    g.setColour(lit ? colour : theme::border.brighter(.1f)); g.drawRoundedRectangle(f, 6, lit ? 1.8f : 1.f);
    auto r = n.box.reduced(9, 6);
    if (n.box.getWidth() > 124) {
        const auto box = r.removeFromLeft(jmin(56.f, r.getWidth() * .36f)); r.removeFromLeft(9);
        g.setColour(theme::canvas); g.fillRoundedRectangle(box, 3);
        const auto inner = box.reduced(4, 5); const auto now = bench.plugin.now(n.slot); const auto shade = colour.withAlpha(m->on ? 1.f : .4f);
        const auto at = [&](float x) { return Point<float>(inner.getX() + inner.getWidth() * x, inner.getBottom() - inner.getHeight() * now.value); };
        if (m->type == Type::shape && m->steps) pictures::steps(g, m->levels, inner, shade, jlimit(0, int(m->levels.size()) - 1, int(now.phase * float(m->levels.size()))));
        else if (m->type == Type::shape) { pictures::stroke(g, pictures::curve(m->points, inner), inner, shade, 1.5f); if (bench.plugin.isLive(n.slot)) pictures::dot(g, at(now.phase), shade, 5); }
        else if (m->type == Type::pad) { g.setColour(shade.withMultipliedAlpha(.15f)); g.fillRect(inner); pictures::dot(g, { inner.getX() + inner.getWidth() * now.value, inner.getBottom() - inner.getHeight() * now.second }, shade, 5); }
        else { Graphics::ScopedSaveState save(g); g.reduceClipRegion(inner.expanded(3).toNearestInt()); pictures::stroke(g, pictures::trail(bench.plugin, n.slot, inner, 90, [](const auto& c) { return c.value; }), inner, shade, 1.5f); }
    }
    const bool two = r.getHeight() > 30;
    g.setColour(m->on ? theme::text : theme::dim); g.setFont(font(14, true)); g.drawText(bench.nameOf(*m), two ? r.withHeight(r.getHeight() * .55f) : r, two ? Justification::bottomLeft : Justification::centredLeft);
    if (two) { g.setColour(theme::dim); g.setFont(font(11.5f)); g.drawText(!m->on ? String("Off") : m->type == Type::pad ? String("Across and up") : hub::isTimed(m->type) ? pictures::rateOf(*m) : m->type == Type::envelope ? String(m->fromSound ? "From sound" : "From notes") : m->type == Type::follower ? String("Sound") : hub::isFromNotes(m->type) ? String("MIDI") : String("By hand"), r.withTrimmedTop(r.getHeight() * .55f), Justification::topLeft); }
    for (bool second : { false, true }) if (!second || m->type == Type::pad) { const auto p = portOf(n.slot, second); g.setColour(theme::canvas); g.fillEllipse(Box(13, 13).withCentre(p)); g.setColour(colour.withAlpha(m->on ? 1.f : .5f)); g.fillEllipse(Box(over ? 11.f : 9.f, over ? 11.f : 9.f).withCentre(p)); }
}
void RouteView::drawEffect(Graphics& g, const Effect& e) {
    const bool idle = e.outputs.empty();
    g.setColour(theme::panel.withAlpha(idle ? .6f : 1.f)); g.fillRoundedRectangle(e.box.reduced(.5f), 6);
    g.setColour(theme::border.withAlpha(idle ? .7f : 1.f)); g.drawRoundedRectangle(e.box.reduced(.5f), 6, 1);
    auto head = e.box.withHeight(30).reduced(12, 0);
    if (e.number.isNotEmpty()) { g.setColour(theme::dim); g.setFont(font(12)); g.drawText(e.number, head.removeFromLeft(24), Justification::centredLeft); }
    g.setColour(e.missing ? theme::error : idle ? theme::muted : theme::text); g.setFont(font(13.5f, true)); g.drawText(e.missing ? "! " + e.name + " missing" : e.name, head, Justification::centredLeft);
    for (size_t n = 0; n < e.outputs.size(); ++n) {
        const auto* t = bench.plugin.model().target(e.outputs[n]);
        if (!t) continue;
        const auto r = socket(e, n);
        const auto state = bench.plugin.stateOf(t->output); const bool ok = state == ReaperLink::State::ok || !bench.plugin.link.connected();
        const auto track = Box(r.getRight() - 58, r.getCentreY() - 2, 46, 4);
        g.setColour(ok ? theme::muted : theme::warning); g.setFont(font(12.5f)); g.drawText((ok ? "" : "! ") + theme::utf8(t->name), r.withTrimmedLeft(16).withRight(track.getX() - 6), Justification::centredLeft);
        g.setColour(theme::raised); g.fillRoundedRectangle(track, 2);
        g.setColour(theme::accent); g.fillEllipse(Box(7, 7).withCentre({ track.getX() + track.getWidth() * bench.plugin.outputValue(t->output), r.getCentreY() }));
    }
}
void RouteView::paint(Graphics& g) {
    const auto area = canvas();
    g.setColour(theme::canvas); g.fillRoundedRectangle(area.toFloat(), 6);
    const auto& s = bench.scene();
    {
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(area.reduced(1));
        g.setColour(theme::hairline); for (int y = area.getY() + 14 - scrollY % 22; y < area.getBottom(); y += 22) for (int x = area.getX() + 14; x < area.getRight(); x += 22) g.fillRect(x, y, 2, 2);
        const auto drop = dragging ? dropAt(pointer) : Drop();
        const auto* over = dragging || nodeAt(hover.toFloat()) ? nullptr : wireAt(hover.toFloat(), 8);
        const int overId = over ? over->id : -1, overSlot = over ? over->route.slot : -1;
        for (const auto& e : effects) drawEffect(g, e);
        for (const auto& w : wires) {
            const auto* m = s.at(w.route.slot);
            if (!m) continue;
            const auto now = bench.plugin.now(w.route.slot);
            const bool mine = w.route.slot == bench.plugin.selected, chosen = mine && w.id == wire, lit = chosen || (w.id == overId && w.route.slot == overSlot) || (drop.kind == Drop::Kind::wire && drop.slot == w.route.slot && drop.id == w.id);
            const float level = (w.route.second ? now.second : now.value) * now.weight; // brighter as it moves
            const auto colour = pictures::colourOf(w.route.slot).withAlpha(!m->on ? .22f : lit ? 1.f : (mine ? .55f : .35f) + .4f * level);
            const auto& p = w.path;
            if (lit) { g.setColour(colour.withAlpha(.2f)); g.strokePath(p, PathStrokeType(8)); }
            g.setColour(colour);
            if (w.route.scales) { Path dashed; const float dash[] { 6, 4 }; PathStrokeType(lit ? 2.6f : 1.8f).createDashedStroke(dashed, p, dash, 2); g.fillPath(dashed); } else g.strokePath(p, PathStrokeType(lit ? 2.6f : 1.8f));
            if (w.route.rides()) { g.setColour(theme::canvas); g.fillEllipse(Box(15, 15).withCentre(w.end)); g.setColour(colour.withAlpha(1.f)); g.drawEllipse(Box(12, 12).withCentre(w.end), 1.6f); const float size = 9 * jlimit(0.f, 1.f, 1 + now.weight * (float(range::valueAt(w.route.from, w.route.to, w.route.curve, double(w.route.second ? now.second : now.value))) - 1)); g.fillEllipse(Box(size, size).withCentre(w.end)); }
            else {
                g.setColour(theme::canvas); g.fillEllipse(Box(11, 11).withCentre(w.end)); g.setColour(colour.withAlpha(m->on ? 1.f : .4f)); g.fillEllipse(Box(7, 7).withCentre(w.end));
            }
        }
        for (const auto& n : nodes) drawNode(g, n);
        for (const auto& w : wires) if (!w.route.rides() && w.route.output < 0) { // over the edge of what it moves
            const String name(hub::fieldNames[int(w.route.field)]); const auto tag = Box(GlyphArrangement::getStringWidth(font(10.5f, true), name) + 10, 14).withRightX(w.end.x + 3).withY(w.end.y - 7);
            g.setColour(theme::canvas); g.fillRoundedRectangle(tag, 7); g.setColour(pictures::colourOf(w.route.slot)); g.drawRoundedRectangle(tag.reduced(.5f), 6.5f, 1); g.setFont(font(10.5f, true)); g.drawText(name, tag, Justification::centred);
        }
        if (dragging) {
            const auto colour = pictures::colourOf(from); const auto a = portOf(from, fromSecond);
            using Kind = Drop::Kind;
            String words;
            if (drop.kind == Kind::field) {
                const auto fields = fieldsOf(*s.at(drop.slot)); auto r = drop.box; const float w = r.getWidth() / float(fields.size());
                g.setColour(theme::canvas); g.fillRoundedRectangle(r, 6);
                for (auto f : fields) { const auto cell = r.removeFromLeft(w).reduced(2, 3); const bool on = f == drop.field; g.setColour(on ? colour.withAlpha(.35f) : theme::control); g.fillRoundedRectangle(cell, 4); g.setColour(on ? theme::text : theme::muted); g.setFont(font(w < 40 ? 10.5f : 13.f, on)); g.drawText(hub::fieldNames[int(f)], cell, Justification::centred); }
            } else if (drop.kind == Kind::socket || drop.kind == Kind::effect) {
                g.setColour(colour.withAlpha(.18f)); g.fillRoundedRectangle(drop.box, 5); g.setColour(colour); g.drawRoundedRectangle(drop.box.reduced(.5f), 5, 1.5f);
                if (drop.kind == Kind::effect) words = "Choose a parameter";
            } else if (drop.kind == Kind::wire) words = "How much gets through";
            else if (drop.kind == Kind::empty) words = "Choose what to move";
            const bool snaps = drop.kind == Kind::field || drop.kind == Kind::socket || drop.kind == Kind::effect;
            const auto end = snaps ? Point<float>(drop.box.getX(), drop.box.getCentreY()) : pointer;
            const float bend = jmax(24.f, std::abs(end.x - a.x) * .5f);
            Path p; p.startNewSubPath(a); p.cubicTo(a.translated(bend, 0), end.translated(-bend, 0), end);
            g.setColour(colour); g.strokePath(p, PathStrokeType(2.4f)); g.fillEllipse(Box(9, 9).withCentre(end));
            if (words.isNotEmpty()) {
                const float w = GlyphArrangement::getStringWidth(font(12.5f), words) + 18; const auto tag = Box(w, 22).withPosition(jmin(pointer.x + 12, float(area.getRight()) - w - 6), pointer.y + 12);
                g.setColour(theme::control); g.fillRoundedRectangle(tag, 4); g.setColour(theme::border.brighter(.2f)); g.drawRoundedRectangle(tag, 4, 1); g.setColour(theme::text); g.setFont(font(12.5f)); g.drawText(words, tag, Justification::centred);
            }
        }
        if (s.modulators.empty()) { g.setColour(theme::muted); g.setFont(font(15)); g.drawText("Add a modulator to connect it.", area, Justification::centred); }
    }
    g.setColour(theme::border); g.drawRoundedRectangle(area.toFloat().reduced(.5f), 6, 1);
    if (!strip.isVisible()) {
        auto r = getLocalBounds().removeFromBottom(stripHeight).toFloat();
        g.setColour(theme::canvas); g.fillRoundedRectangle(r, 6); g.setColour(theme::border); g.drawRoundedRectangle(r.reduced(.5f), 6, 1);
        g.setColour(theme::muted); g.setFont(font(13.5f)); g.drawText("Drag from a modulator to an effect, another modulator, or a wire.", r.withTrimmedBottom(26).withTrimmedTop(6), Justification::centred);
        g.setColour(theme::dim); g.setFont(font(12.5f)); g.drawText("Click a wire to set its range.", r.withTrimmedTop(30).withTrimmedBottom(6), Justification::centred);
    }
}
