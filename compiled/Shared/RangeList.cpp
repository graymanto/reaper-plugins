#include "RangeList.h"
using namespace juce;
using theme::utf8;

RangeList::RangeList(Owner& o, Words w, bool bare) : owner(o), headerHeight(bare ? 0 : 48), words(std::move(w)), rows(o.ranges()) {
    if (bare) return;
    addAndMakeVisible(learn); addAndMakeVisible(add);
    learn.setClickingTogglesState(true);
    learn.setTooltip("While this is on, moving any control in the effects beside this one maps it.");
    learn.onClick = [this] {
        owner.refresh();
        touched = owner.rangeLink().lastTouched(); // only what moves from now on counts
        revision = owner.rangesRevision(); pending = elsewhere = false; repaint();
    };
    add.setTooltip("Choose from a list of every parameter in the effects beside this one");
    add.onClick = [this] { learn.setToggleState(false, dontSendNotification); owner.openPicker(); };
}
void RangeList::resized() {
    add.setBounds(getWidth() - 158, 9, 144, 30); learn.setBounds(getWidth() - 236, 9, 72, 30);
    clampScroll();
}
void RangeList::setUsable(bool usable) {
    if (add.isEnabled() == usable) return;
    add.setEnabled(usable); learn.setEnabled(usable);
    if (!usable) learn.setToggleState(false, dontSendNotification);
}
void RangeList::tick() {
    rows = owner.ranges();
    clampScroll(); repaint();
    if (!learn.getToggleState()) { pending = false; return; }
    const auto now = owner.rangeLink().lastTouched();
    const bool fresh = now.parameter >= 0 && !(now == touched);
    touched = now;
    // Undo and loading move controls too. Mapping those again would make undo impossible.
    if (revision != owner.rangesRevision()) { revision = owner.rangesRevision(); pending = false; quiet = 15; }
    if (quiet > 0) { --quiet; return; }
    if (fresh) { elsewhere = now.elsewhere && !owner.reachesElsewhere(); pending = !elsewhere; }
    // Wait for the mouse, so the range starts where the control ends up.
    if (!pending || ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) return;
    pending = false;
    if (now.elsewhere ? owner.mapElsewhere() : owner.mapRange(now.guid, now.parameter)) scrollToEnd();
    else if (now.elsewhere) elsewhere = true;
}

Rectangle<float> RangeList::rangeArea(int n) const {
    const auto r = row(n);
    return { rangeLeft(getWidth()), float(r.getY() + 13), float(curveArea(n).getX() - 24) - rangeLeft(getWidth()), 14 };
}
int RangeList::rowAt(int y) const {
    if (y < headerHeight) return -1;
    const int n = (y - headerHeight + scrollY) / rowHeight;
    return isPositiveAndBelow(n, int(rows.size())) ? n : -1;
}
void RangeList::clampScroll() { scrollY = jlimit(0, jmax(0, int(rows.size()) * rowHeight - (getHeight() - headerHeight)), scrollY); }
RangeList::Gesture RangeList::gestureAt(Point<int> p, int n) const {
    if (n < 0) return Gesture::none;
    if (curveArea(n).contains(p)) return Gesture::curve;
    const auto area = rangeArea(n);
    if (!area.expanded(10, 9).contains(p.toFloat())) return Gesture::none;
    const auto& t = rows[size_t(n)];
    const float from = std::abs(float(p.x) - (area.getX() + area.getWidth() * float(t.from))), to = std::abs(float(p.x) - (area.getX() + area.getWidth() * float(t.to)));
    if (std::abs(from - to) > .5f) return from < to ? Gesture::from : Gesture::to;
    return t.to < .5 ? Gesture::from : Gesture::to; // on top of each other: take the one with room to move
}

void RangeList::paint(Graphics& g) {
    const auto& all = rows;
    const auto whole = getLocalBounds().toFloat();
    const bool connected = owner.rangeLink().connected();
    g.setColour(theme::canvas); g.fillRoundedRectangle(whole, 6);
    {
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(getLocalBounds().withTrimmedTop(headerHeight).reduced(1));
        for (int n = 0; n < int(all.size()); ++n) {
            const auto r = row(n);
            if (r.getBottom() < headerHeight || r.getY() > getHeight()) continue;
            const auto& t = all[size_t(n)];
            const auto state = t.state;
            const bool ok = state == ReaperLink::State::ok || !connected;
            const float strength = ok ? 1.f : .4f;
            const auto colour = t.colour;
            const double source = t.source;
            g.setColour(theme::panel); g.fillRect(r);
            g.setColour(colour); g.fillRoundedRectangle(14, float(r.getY() + 13), 5, float(rowHeight - 26), 2.5f);
            const auto bar = rangeArea(n);
            const int nameWidth = int(bar.getX()) - 28 - 22;
            g.setColour(theme::text); g.setFont(theme::font(14.5f, true)); g.drawText(utf8(t.name), 28, r.getY() + 10, nameWidth, 20, Justification::left);
            g.setColour(ok ? theme::dim : state == ReaperLink::State::missing ? theme::error : theme::warning); g.setFont(theme::font(11.5f));
            g.drawText(ok ? utf8(t.fx) + t.note : state == ReaperLink::State::missing ? "! " + utf8(t.fx) + " missing" : state == ReaperLink::State::conflict ? String("! Already automated") : String("! Link removed"),
                28, r.getY() + 31, nameWidth, 16, Justification::left);

            const auto xOf = [&](double v) { return bar.getX() + bar.getWidth() * float(v); };
            const auto slot = bar.withSizeKeepingCentre(bar.getWidth(), 6);
            const double own = range::valueAt(t.from, t.to, t.curve, source), value = t.value < 0 ? own : t.value;
            g.setColour(theme::raised); g.fillRoundedRectangle(slot, 3);
            g.setColour(colour.withAlpha(.3f * strength)); g.fillRect(Rectangle<float>::leftTopRightBottom(xOf(jmin(t.from, t.to)), slot.getY(), xOf(jmax(t.from, t.to)), slot.getBottom()));
            g.setColour(colour.withAlpha(strength)); g.fillRect(Rectangle<float>::leftTopRightBottom(xOf(jmin(t.from, own)), slot.getY(), xOf(jmax(t.from, own)), slot.getBottom()));
            g.setColour(theme::text.withAlpha(strength)); g.fillRoundedRectangle(xOf(value) - 1, bar.getY() - 2, 2, bar.getHeight() + 4, 1);
            const auto dot = [&](double v, bool solid) {
                const auto e = Rectangle<float>(13, 13).withCentre({ xOf(v), bar.getCentreY() });
                g.setColour(solid ? colour : theme::panel); g.fillEllipse(e); g.setColour(colour); g.drawEllipse(e.reduced(1), 2);
            };
            dot(t.from, false); dot(t.to, true);
            const auto say = [&](double v) { return owner.say(t, v); };
            const auto below = bar.withY(bar.getBottom() + 4).withHeight(16).toNearestInt();
            const auto both = say(t.from) + "  to  " + say(t.to), now = "Now " + say(value);
            g.setFont(theme::font(12)); g.setColour(theme::muted); g.drawText(both, below.withRight(curveArea(n).getX() - 4), Justification::left);
            // When it's narrow, the range matters more: the line on the bar already shows where it is.
            if (GlyphArrangement::getStringWidthInt(theme::font(12), both + "    " + now) <= below.getWidth()) { g.setColour(theme::text); g.drawText(now, below, Justification::right); }

            const auto box = curveArea(n).toFloat();
            g.setColour(theme::canvas); g.fillRoundedRectangle(box, 4);
            g.setColour(curveArea(n).contains(hover) ? theme::muted : theme::border); g.drawRoundedRectangle(box.reduced(.5f), 4, 1);
            const auto inner = box.reduced(6);
            const bool up = t.from <= t.to;
            const auto at = [&](double x) { const double y = up ? range::shape(x, t.curve) : 1 - range::shape(x, t.curve); return Point<float>(inner.getX() + inner.getWidth() * float(x), inner.getBottom() - inner.getHeight() * float(y)); };
            Path line; line.startNewSubPath(at(0)); for (int i = 1; i <= 24; ++i) line.lineTo(at(i / 24.0));
            g.setColour(colour.withAlpha(strength)); g.strokePath(line, PathStrokeType(2));
            g.setColour(theme::text); g.fillEllipse(Rectangle<float>(5, 5).withCentre(at(source)));
            theme::drawDots(g, menuArea(n), menuArea(n).contains(hover));
            g.setColour(theme::border.withAlpha(.6f)); g.fillRect(0, r.getBottom() - 1, getWidth(), 1);
        }
    }
    if (headerHeight == 0) { g.setColour(theme::border); g.drawRoundedRectangle(whole.reduced(.5f), 6, 1); return; }
    { Path top; top.addRoundedRectangle(0, 0, whole.getWidth(), float(headerHeight), 6, 6, true, true, false, false); g.setColour(theme::panel); g.fillPath(top); }
    g.setColour(theme::text); g.setFont(theme::font(15, true)); g.drawText(words.title, 14, 6, 200, 20, Justification::left);
    const bool learning = learn.getToggleState();
    g.setColour(elsewhere && learning ? theme::warning : learning ? theme::accent : theme::dim); g.setFont(theme::font(12));
    g.drawText(learning ? elsewhere ? words.elsewhere : String(owner.reachesElsewhere() ? "Move a control in any effect, on any track, to map it" : "Move a control in any effect beside this one to map it")
        : all.empty() ? String("Nothing yet") : String(all.size()) + (all.size() == 1 ? " parameter" : " parameters"), 14, 26, getWidth() - 264, 16, Justification::left);
    g.setColour(theme::border); g.fillRect(0, headerHeight - 1, getWidth(), 1);
    if (all.empty()) {
        const auto middle = getLocalBounds().withTrimmedTop(headerHeight);
        g.setColour(theme::muted); g.setFont(theme::font(15)); g.drawText(words.nothing, middle.withSizeKeepingCentre(getWidth(), 24).translated(0, -13), Justification::centred);
        g.setColour(theme::dim); g.setFont(theme::font(13)); g.drawText(words.hint, middle.withSizeKeepingCentre(getWidth(), 20).translated(0, 11), Justification::centred);
    }
    g.setColour(theme::border); g.drawRoundedRectangle(whole.reduced(.5f), 6, 1);
}

void RangeList::mouseDown(const MouseEvent& e) {
    if (gesture != Gesture::none) return;
    const int n = rowAt(e.y);
    if (n < 0) return;
    if (e.mods.isPopupMenu() || menuArea(n).contains(e.getPosition())) { showMenu(n); return; }
    gesture = gestureAt(e.getPosition(), n);
    if (gesture == Gesture::none) return;
    before = dragged = rows[size_t(n)];
    const auto& t = before;
    const auto area = rangeArea(n);
    grab = e.position.x - (area.getX() + area.getWidth() * float(gesture == Gesture::from ? t.from : t.to));
    if (std::abs(grab) > 9) grab = 0; // beside the handle, so it comes to the pointer
}
void RangeList::mouseDrag(const MouseEvent& e) {
    if (gesture == Gesture::none || !e.mouseWasDraggedSinceMouseDown()) return;
    auto t = before;
    const auto area = rangeArea(0);
    const double at = jlimit(0.0, 1.0, double((e.position.x - grab - area.getX()) / area.getWidth()));
    if (gesture == Gesture::from) t.from = at;
    else if (gesture == Gesture::to) t.to = at;
    else { // up lifts the line in the picture, whichever way the range runs
        t.curve = jlimit(-1.0, 1.0, t.curve + double(e.getDistanceFromDragStartY()) / 90 * (t.from <= t.to ? 1 : -1));
        if (std::abs(t.curve) < .04) t.curve = 0;
    }
    dragged = t;
    owner.previewRange(t);
    rows = owner.ranges();
    repaint();
}
void RangeList::mouseUp(const MouseEvent&) {
    if (gesture == Gesture::none) return;
    const char* name = gesture == Gesture::curve ? "Curve" : "Range";
    gesture = Gesture::none;
    if (dragged.from != before.from || dragged.to != before.to || dragged.curve != before.curve) { owner.setRange(dragged, name); rows = owner.ranges(); }
}
void RangeList::mouseMove(const MouseEvent& e) {
    hover = e.getPosition();
    const auto g = gestureAt(hover, rowAt(e.y));
    setMouseCursor(g == Gesture::curve ? MouseCursor::UpDownResizeCursor : g == Gesture::none ? MouseCursor::NormalCursor : MouseCursor::LeftRightResizeCursor);
}
void RangeList::mouseDoubleClick(const MouseEvent& e) {
    const int n = rowAt(e.y);
    if (n < 0) return;
    const auto t = rows[size_t(n)];
    if (curveArea(n).contains(e.getPosition())) change(t, "Straight curve", [](auto& x) { x.curve = 0; });
    else if (float(e.x) < rangeArea(n).getX() - 12) owner.openEffect(t);
}
void RangeList::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& wheel) { if (gesture == Gesture::none) { scrollY -= roundToInt(wheel.deltaY * 200); clampScroll(); repaint(); } }
String RangeList::getTooltip() {
    const auto p = getMouseXYRelative();
    const int n = rowAt(p.y);
    if (n < 0) return {};
    switch (gestureAt(p, n)) {
        case Gesture::from: return words.low;
        case Gesture::to: return words.high;
        case Gesture::curve: return "Drag up or down to bend. Double-click for a straight line.";
        case Gesture::none: break;
    }
    if (rows[size_t(n)].state == ReaperLink::State::conflict) return words.taken;
    return float(p.x) < rangeArea(n).getX() - 12 ? "Double-click to open the effect" : String();
}
void RangeList::change(const Row& r, const String& name, const std::function<void(Row&)>& edit) {
    auto t = r;
    edit(t); owner.setRange(t, name);
    rows = owner.ranges(); repaint();
}
void RangeList::showMenu(int n) {
    const auto t = rows[size_t(n)];
    const SafePointer<RangeList> safe(this);
    const auto edit = [safe, t](const String& name, std::function<void(Row&)> f) { return [safe, t, name, f] { if (safe) safe->change(t, name, f); }; };
    const bool present = owner.present(t);
    PopupMenu menu;
    if (t.param >= 0) { menu.addItem("Open effect", present, false, [safe, t] { if (safe) safe->owner.openEffect(t); }); menu.addSeparator(); }
    menu.addItem("Swap ends", edit("Swap range", [](auto& x) { std::swap(x.from, x.to); }));
    menu.addItem("Full range", edit("Full range", [](auto& x) { const bool up = x.from <= x.to; x.from = up ? 0 : 1; x.to = up ? 1 : 0; }));
    menu.addItem("Straight curve", edit("Straight curve", [](auto& x) { x.curve = 0; }));
    owner.addToMenu(t, menu);
    menu.addSeparator();
    if (t.state != ReaperLink::State::ok) menu.addItem("Connect again", present, false, [safe, id = t.id] { if (safe) safe->owner.reconnectRange(id); });
    menu.addItem("Remove", [safe, id = t.id] { if (safe) { safe->owner.removeRange(id); safe->tick(); } });
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(menuArea(n))));
}
