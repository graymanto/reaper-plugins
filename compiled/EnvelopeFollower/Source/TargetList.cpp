#include "TargetList.h"
using namespace juce;
using theme::utf8;

TargetList::TargetList(EnvelopeProcessor& p) : processor(p) {
    addAndMakeVisible(learn); addAndMakeVisible(add);
    learn.setClickingTogglesState(true);
    learn.setTooltip("While this is on, moving any control in the effects beside this one maps it.");
    learn.onClick = [this] {
        processor.refreshHost();
        touched = processor.link.lastTouched(); // only what moves from now on counts
        revision = processor.revision(); pending = elsewhere = false; repaint();
    };
    add.setTooltip("Choose from a list of every parameter in the effects beside this one");
    add.onClick = [this] { learn.setToggleState(false, dontSendNotification); if (onMap) onMap(); };
}
void TargetList::resized() {
    add.setBounds(getWidth() - 158, 9, 144, 30); learn.setBounds(getWidth() - 236, 9, 72, 30);
    clampScroll();
}
void TargetList::tick() {
    clampScroll(); repaint();
    if (!learn.getToggleState()) { pending = false; return; }
    const auto now = processor.link.lastTouched();
    const bool fresh = now.parameter >= 0 && !(now == touched);
    touched = now;
    // Undo and loading move controls too. Mapping those again would make undo impossible.
    if (revision != processor.revision()) { revision = processor.revision(); pending = false; quiet = 15; }
    if (quiet > 0) { --quiet; return; }
    if (fresh) { elsewhere = now.elsewhere; pending = !elsewhere; }
    // Wait for the mouse, so the range starts where the control ends up.
    if (!pending || ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) return;
    pending = false;
    auto next = processor.targets();
    if (processor.map(next, now.guid, now.parameter)) { processor.apply(next, "Map parameter"); scrollToEnd(); }
}

Rectangle<float> TargetList::rangeArea(int n) const {
    const auto r = row(n);
    const float left = float(jmax(190, getWidth() * 3 / 10));
    return { left, float(r.getY() + 13), float(getWidth() - 136) - left, 14 };
}
int TargetList::rowAt(int y) const {
    if (y < headerHeight) return -1;
    const int n = (y - headerHeight + scrollY) / rowHeight;
    return isPositiveAndBelow(n, int(processor.targets().size())) ? n : -1;
}
void TargetList::clampScroll() { scrollY = jlimit(0, jmax(0, int(processor.targets().size()) * rowHeight - (getHeight() - headerHeight)), scrollY); }
TargetList::Gesture TargetList::gestureAt(Point<int> p, int n) const {
    if (n < 0) return Gesture::none;
    if (curveArea(n).contains(p)) return Gesture::curve;
    const auto area = rangeArea(n);
    if (!area.expanded(10, 9).contains(p.toFloat())) return Gesture::none;
    const auto& t = processor.targets()[size_t(n)];
    const float from = std::abs(float(p.x) - (area.getX() + area.getWidth() * float(t.from))), to = std::abs(float(p.x) - (area.getX() + area.getWidth() * float(t.to)));
    if (std::abs(from - to) > .5f) return from < to ? Gesture::from : Gesture::to;
    return t.to < .5 ? Gesture::from : Gesture::to; // on top of each other: take the one with room to move
}

void TargetList::paint(Graphics& g) {
    const auto all = processor.targets();
    const auto whole = getLocalBounds().toFloat();
    const double source = double(processor.now());
    const bool connected = processor.link.connected();
    g.setColour(theme::canvas); g.fillRoundedRectangle(whole, 6);
    {
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(getLocalBounds().withTrimmedTop(headerHeight).reduced(1));
        for (int n = 0; n < int(all.size()); ++n) {
            const auto r = row(n);
            if (r.getBottom() < headerHeight || r.getY() > getHeight()) continue;
            const auto& t = all[size_t(n)];
            const auto state = processor.stateOf(t.output);
            const bool ok = state == ReaperLink::State::ok || !connected;
            const float strength = ok ? 1.f : .4f;
            const auto colour = theme::lanes[size_t(t.output) % std::size(theme::lanes)];
            g.setColour(theme::panel); g.fillRect(r);
            g.setColour(colour); g.fillRoundedRectangle(14, float(r.getY() + 13), 5, float(rowHeight - 26), 2.5f);
            const auto bar = rangeArea(n);
            const int nameWidth = int(bar.getX()) - 28 - 22;
            g.setColour(theme::text); g.setFont(theme::font(14.5f, true)); g.drawText(utf8(t.name), 28, r.getY() + 10, nameWidth, 20, Justification::left);
            g.setColour(ok ? theme::dim : state == ReaperLink::State::missing ? theme::error : theme::warning); g.setFont(theme::font(11.5f));
            g.drawText(ok ? utf8(t.fx) : state == ReaperLink::State::missing ? "! " + utf8(t.fx) + " missing" : state == ReaperLink::State::conflict ? String("! Already automated") : String("! Link removed"),
                28, r.getY() + 31, nameWidth, 16, Justification::left);

            const auto xOf = [&](double v) { return bar.getX() + bar.getWidth() * float(v); };
            const auto slot = bar.withSizeKeepingCentre(bar.getWidth(), 6);
            const double value = range::valueAt(t.from, t.to, t.curve, source);
            g.setColour(theme::raised); g.fillRoundedRectangle(slot, 3);
            g.setColour(colour.withAlpha(.3f * strength)); g.fillRect(Rectangle<float>::leftTopRightBottom(xOf(jmin(t.from, t.to)), slot.getY(), xOf(jmax(t.from, t.to)), slot.getBottom()));
            g.setColour(colour.withAlpha(strength)); g.fillRect(Rectangle<float>::leftTopRightBottom(xOf(jmin(t.from, value)), slot.getY(), xOf(jmax(t.from, value)), slot.getBottom()));
            g.setColour(theme::text.withAlpha(strength)); g.fillRoundedRectangle(xOf(value) - 1, bar.getY() - 2, 2, bar.getHeight() + 4, 1);
            const auto dot = [&](double v, bool solid) {
                const auto e = Rectangle<float>(13, 13).withCentre({ xOf(v), bar.getCentreY() });
                g.setColour(solid ? colour : theme::panel); g.fillEllipse(e); g.setColour(colour); g.drawEllipse(e.reduced(1), 2);
            };
            dot(t.from, false); dot(t.to, true);
            const auto say = [&](double v) { return processor.link.describe(t.guid, t.param, v); };
            const auto words = bar.withY(bar.getBottom() + 4).withHeight(16).toNearestInt();
            g.setFont(theme::font(12)); g.setColour(theme::muted); g.drawText(say(t.from) + "  to  " + say(t.to), words, Justification::left);
            g.setColour(theme::text); g.drawText("Now " + say(value), words, Justification::right);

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
    { Path top; top.addRoundedRectangle(0, 0, whole.getWidth(), float(headerHeight), 6, 6, true, true, false, false); g.setColour(theme::panel); g.fillPath(top); }
    g.setColour(theme::text); g.setFont(theme::font(15, true)); g.drawText("Moves", 14, 6, 200, 20, Justification::left);
    const bool learning = learn.getToggleState();
    g.setColour(elsewhere && learning ? theme::warning : learning ? theme::accent : theme::dim); g.setFont(theme::font(12));
    g.drawText(learning ? elsewhere ? String("That's in another chain. Add an Envelope Follower there, and let it listen to this track.") : String("Move a control in any effect beside this one to map it")
        : all.empty() ? String("Nothing yet") : String(all.size()) + (all.size() == 1 ? " parameter" : " parameters"), 14, 26, getWidth() - 264, 16, Justification::left);
    g.setColour(theme::border); g.fillRect(0, headerHeight - 1, getWidth(), 1);
    if (all.empty()) {
        const auto middle = getLocalBounds().withTrimmedTop(headerHeight);
        g.setColour(theme::muted); g.setFont(theme::font(15)); g.drawText("The sound doesn't move anything yet.", middle.withSizeKeepingCentre(getWidth(), 24).translated(0, -13), Justification::centred);
        g.setColour(theme::dim); g.setFont(theme::font(13)); g.drawText("Choose Map parameters, or turn on Learn and move a control.", middle.withSizeKeepingCentre(getWidth(), 20).translated(0, 11), Justification::centred);
    }
    g.setColour(theme::border); g.drawRoundedRectangle(whole.reduced(.5f), 6, 1);
}

void TargetList::mouseDown(const MouseEvent& e) {
    if (gesture != Gesture::none) return;
    const int n = rowAt(e.y);
    if (n < 0) return;
    if (e.mods.isPopupMenu() || menuArea(n).contains(e.getPosition())) { showMenu(n); return; }
    gesture = gestureAt(e.getPosition(), n);
    if (gesture == Gesture::none) return;
    before = processor.targets(); active = n;
    const auto& t = before[size_t(n)];
    const auto area = rangeArea(n);
    grab = e.position.x - (area.getX() + area.getWidth() * float(gesture == Gesture::from ? t.from : t.to));
    if (std::abs(grab) > 9) grab = 0; // beside the handle, so it comes to the pointer
}
void TargetList::mouseDrag(const MouseEvent& e) {
    if (gesture == Gesture::none || active >= int(before.size()) || !e.mouseWasDraggedSinceMouseDown()) return;
    auto next = before;
    auto& t = next[size_t(active)];
    const auto area = rangeArea(active);
    const double at = jlimit(0.0, 1.0, double((e.position.x - grab - area.getX()) / area.getWidth()));
    if (gesture == Gesture::from) t.from = at;
    else if (gesture == Gesture::to) t.to = at;
    else { // up lifts the line in the picture, whichever way the range runs
        t.curve = jlimit(-1.0, 1.0, t.curve + double(e.getDistanceFromDragStartY()) / 90 * (t.from <= t.to ? 1 : -1));
        if (std::abs(t.curve) < .04) t.curve = 0;
    }
    processor.preview(next);
    repaint();
}
void TargetList::mouseUp(const MouseEvent&) {
    if (gesture == Gesture::none) return;
    const char* name = gesture == Gesture::curve ? "Curve" : "Range";
    gesture = Gesture::none;
    if (processor.targets() != before) processor.apply(env::Targets(processor.targets()), name);
}
void TargetList::mouseMove(const MouseEvent& e) {
    hover = e.getPosition();
    const auto g = gestureAt(hover, rowAt(e.y));
    setMouseCursor(g == Gesture::curve ? MouseCursor::UpDownResizeCursor : g == Gesture::none ? MouseCursor::NormalCursor : MouseCursor::LeftRightResizeCursor);
}
void TargetList::mouseDoubleClick(const MouseEvent& e) {
    const int n = rowAt(e.y);
    if (n < 0) return;
    const auto t = processor.targets()[size_t(n)];
    if (curveArea(n).contains(e.getPosition())) change(t.output, "Straight curve", [](auto& x) { x.curve = 0; });
    else if (float(e.x) < rangeArea(n).getX() - 12) processor.link.open(t.guid);
}
void TargetList::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& wheel) { if (gesture == Gesture::none) { scrollY -= roundToInt(wheel.deltaY * 200); clampScroll(); repaint(); } }
String TargetList::getTooltip() {
    const auto p = getMouseXYRelative();
    const int n = rowAt(p.y);
    if (n < 0) return {};
    switch (gestureAt(p, n)) {
        case Gesture::from: return "The value when it's quiet";
        case Gesture::to: return "The value when it's loud. Put it on the left to turn the parameter down.";
        case Gesture::curve: return "Drag up or down to bend. Double-click for a straight line.";
        case Gesture::none: break;
    }
    if (processor.stateOf(processor.targets()[size_t(n)].output) == ReaperLink::State::conflict) return "This parameter already has automation or modulation, so Envelope Follower is leaving it alone.";
    return float(p.x) < rangeArea(n).getX() - 12 ? "Double-click to open the effect" : String();
}
void TargetList::change(int output, const String& name, const std::function<void(env::Target&)>& edit) {
    auto next = processor.targets();
    for (auto& t : next) if (t.output == output) edit(t);
    processor.apply(next, name);
    repaint();
}
void TargetList::showMenu(int n) {
    const auto t = processor.targets()[size_t(n)];
    const SafePointer<TargetList> safe(this);
    const auto edit = [safe, id = t.output](const String& name, std::function<void(env::Target&)> f) { return [safe, id, name, f] { if (safe) safe->change(id, name, f); }; };
    const bool present = processor.link.find(t.guid) != nullptr;
    PopupMenu menu;
    menu.addItem("Open effect", present, false, [safe, guid = t.guid] { if (safe) safe->processor.link.open(guid); });
    menu.addSeparator();
    menu.addItem("Swap ends", edit("Swap range", [](auto& x) { std::swap(x.from, x.to); }));
    menu.addItem("Full range", edit("Full range", [](auto& x) { const bool up = x.from <= x.to; x.from = up ? 0 : 1; x.to = up ? 1 : 0; }));
    menu.addItem("Straight curve", edit("Straight curve", [](auto& x) { x.curve = 0; }));
    menu.addSeparator();
    if (processor.stateOf(t.output) != ReaperLink::State::ok) menu.addItem("Connect again", present, false, [safe, id = t.output] { if (safe) safe->processor.reconnect(id); });
    menu.addItem("Remove", [safe, id = t.output] {
        if (!safe) return;
        auto next = safe->processor.targets();
        std::erase_if(next, [id](const auto& x) { return x.output == id; });
        safe->processor.apply(next, "Remove parameter"); safe->clampScroll(); safe->repaint();
    });
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(menuArea(n))));
}
