#include "MacroView.h"
using namespace juce;
using theme::utf8;

// ---- MacroStrip ----

void MacroStrip::paint(Graphics& g) {
    g.setColour(theme::panel); g.fillRoundedRectangle(getLocalBounds().toFloat(), 5);
    Path outline;
    outline.addRoundedRectangle(getLocalBounds().toFloat(), 5);
    g.saveState();
    g.reduceClipRegion(outline);
    for (int n = 0; n < rack::maxMacros; ++n) {
        const auto r = cell(n);
        const auto& macro = processor.sequence().macros[size_t(n)];
        const auto& s = processor.sequence();
        const bool blends = s.chains.size() > 1 && s.chainSource == rack::ChainSource::macro && s.chainMacro == n;
        const bool used = !macro.targets.empty() || blends;
        const auto colour = used ? MacroPanel::colourOf(n) : theme::dim;
        if (n == selected) {
            g.setColour(theme::control); g.fillRect(r.reduced(1));
            g.setColour(MacroPanel::colourOf(n)); g.fillRect(r.withHeight(3).reduced(1, 0));
        } else if (n == hover && isMouseOver()) { g.setColour(theme::control.withAlpha(.5f)); g.fillRect(r.reduced(1)); }
        if (n > 0) { g.setColour(theme::border.withAlpha(.6f)); g.drawVerticalLine(r.getX(), 10, float(height - 10)); }

        const float v = processor.macros[size_t(n)]->get(), start = MathConstants<float>::pi * 1.25f, sweep = MathConstants<float>::pi * 1.5f;
        const Point<float> c(float(r.getCentreX()), 33);
        constexpr float radius = 20;
        Path track, lit;
        track.addCentredArc(c.x, c.y, radius, radius, 0, start, start + sweep, true);
        g.setColour(theme::raised); g.strokePath(track, PathStrokeType(4, PathStrokeType::curved, PathStrokeType::rounded));
        if (v > .001f) {
            lit.addCentredArc(c.x, c.y, radius, radius, 0, start, start + sweep * v, true);
            g.setColour(colour); g.strokePath(lit, PathStrokeType(4, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour(theme::raised.withAlpha(used ? 1.f : .5f)); g.fillEllipse(Rectangle<float>(26, 26).withCentre(c));
        g.setColour(used ? theme::text : theme::dim);
        g.drawLine({ c.getPointOnCircumference(5, start + sweep * v), c.getPointOnCircumference(12, start + sweep * v) }, 2);

        g.setColour(used || n == selected ? theme::text : theme::muted); g.setFont(theme::font(13, true));
        g.drawText(MacroPanel::titleOf(processor, n), r.reduced(6, 0).withY(56).withHeight(18), Justification::centred);
        const bool broken = std::any_of(macro.targets.begin(), macro.targets.end(), [&](const auto& t) { return processor.targetLink(t.output) != ReaperHost::Link::ok; });
        g.setColour(used && broken && processor.host.connected() ? theme::warning : theme::dim); g.setFont(theme::font(11.5f));
        String detail = dragging == n || used ? String(roundToInt(v * 100)) + "%" : String("Click to map");
        if (blends) detail += "  -  chains" + (macro.targets.empty() ? String() : " + " + String(macro.targets.size()));
        else if (used) detail += "  -  " + String(macro.targets.size()) + " mapped";
        g.drawText(detail,
            r.reduced(4, 0).withY(74).withHeight(15), Justification::centred);
    }
    g.restoreState();
    g.setColour(theme::border); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 5, 1);
}

void MacroStrip::mouseDown(const MouseEvent& e) {
    endDrag();
    if (e.mods.isPopupMenu()) return;
    dragging = cellAt(e.x);
    moved = false;
    value = processor.macros[size_t(dragging)]->get();
    lastY = e.position.y;
}
void MacroStrip::mouseDrag(const MouseEvent& e) {
    if (dragging < 0 || (!moved && e.getDistanceFromDragStart() < 3)) return;
    auto* parameter = processor.macros[size_t(dragging)];
    if (!moved) { moved = true; parameter->beginChangeGesture(); }
    value = jlimit(0.f, 1.f, value + (lastY - e.position.y) / (e.mods.isShiftDown() ? 1200.f : 160.f));
    lastY = e.position.y;
    parameter->setValueNotifyingHost(value);
    repaint();
}
void MacroStrip::endDrag() {
    if (dragging >= 0 && moved) processor.macros[size_t(dragging)]->endChangeGesture();
    dragging = -1;
}
void MacroStrip::mouseUp(const MouseEvent& e) {
    const int clicked = moved || e.getNumberOfClicks() > 1 ? -1 : dragging;
    endDrag();
    if (clicked >= 0 && onSelect) onSelect(clicked);
}
void MacroStrip::mouseDoubleClick(const MouseEvent& e) {
    const int n = cellAt(e.x);
    auto* parameter = processor.macros[size_t(n)];
    parameter->beginChangeGesture(); parameter->setValueNotifyingHost(0); parameter->endChangeGesture();
    if (onSelect) onSelect(n); // the first click toggled the panel, so this puts it back
}

// ---- MacroPanel ----

MacroPanel::MacroPanel(RackProcessor& p) : processor(p) {
    setWantsKeyboardFocus(true);
    for (auto* b : { &learn, &add, &done }) { addAndMakeVisible(b); b->setWantsKeyboardFocus(false); }
    learn.setClickingTogglesState(true);
    learn.setTooltip("While this is on, moving any control in this chain's effects maps it to this macro.");
    learn.onClick = [this] {
        processor.refreshHost();
        touched = processor.host.lastTouched(); // only what moves from now on counts
        touchedValue = processor.host.value(touched.guid, touched.parameter);
        learnRevision = processor.revision();
        repaint();
    };
    add.onClick = [this] { learn.setToggleState(false, dontSendNotification); if (onMap) onMap(current); };
    done.onClick = [this] { if (onClose) onClose(); };
}

String MacroPanel::titleOf(const RackProcessor& p, int macro) {
    const auto& name = p.sequence().macros[size_t(macro)].name;
    return name.empty() ? "Macro " + String(macro + 1) : utf8(name);
}

bool MacroPanel::map(RackProcessor& p, rack::Sequence& next, int macro, const std::string& guid, int parameter) {
    const auto* fx = p.host.find(guid);
    const double value = p.host.value(guid, parameter);
    if (!fx || value < 0) return false;
    auto* target = next.addTarget(macro, guid, parameter, value, double(p.macros[size_t(macro)]->get()));
    if (!target) return false;
    target->fxName = fx->name.toStdString();
    target->paramName = p.host.parameterName(guid, parameter).toStdString();
    target->attached = true;
    auto& name = next.macros[size_t(macro)].name;
    if (name.empty()) name = target->paramName;
    return true;
}

void MacroPanel::show(int macro) {
    finishRename(true);
    learn.setToggleState(false, dontSendNotification);
    gesture = Gesture::none;
    current = macro;
    scrollY = 0;
    repaint();
}

void MacroPanel::tick() {
    if (current < 0) return;
    clampScroll();
    repaint();
    if (learn.getToggleState()) {
        const auto now = processor.host.lastTouched();
        const double value = processor.host.value(now.guid, now.parameter);
        const bool fresh = now.parameter >= 0 && (!(now == touched) || std::abs(value - touchedValue) > 1e-6);
        touched = now;
        touchedValue = value;
        // Undo and loading move controls too. Mapping those again would make undo impossible.
        if (learnRevision != processor.revision()) { learnRevision = processor.revision(); learnPending = false; learnQuiet = 15; }
        if (learnQuiet > 0) { --learnQuiet; return; }
        // Wait for the mouse, so the range is fitted to where the control ends up.
        if (fresh) learnPending = true;
        if (learnPending && !ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) {
            learnPending = false;
            auto next = processor.sequence();
            if (map(processor, next, current, now.guid, now.parameter)) {
                processor.apply(std::move(next), "Map parameter");
                scrollY = 1 << 20;
            }
        }
    } else learnPending = false;
}

Rectangle<float> MacroPanel::rangeArea(int n) const {
    const auto r = row(n);
    const float left = float(jmax(200, getWidth() * 3 / 10));
    return { left, float(r.getY() + 16), float(getWidth() - 140) - left, 14 };
}
int MacroPanel::rowAt(int y) const {
    if (current < 0 || y < headerHeight) return -1;
    const int n = (y - headerHeight + scrollY) / rowHeight;
    return isPositiveAndBelow(n, int(targets().size())) ? n : -1;
}
void MacroPanel::clampScroll() {
    scrollY = jlimit(0, jmax(0, int(targets().size()) * rowHeight - (getHeight() - headerHeight)), scrollY);
}
MacroPanel::Gesture MacroPanel::gestureAt(Point<int> p, int n) const {
    if (n < 0) return Gesture::none;
    if (curveArea(n).contains(p)) return Gesture::curve;
    const auto area = rangeArea(n);
    if (!area.expanded(10, 9).contains(p.toFloat())) return Gesture::none;
    const auto& t = targets()[size_t(n)];
    const float from = std::abs(float(p.x) - (area.getX() + area.getWidth() * float(t.from)));
    const float to = std::abs(float(p.x) - (area.getX() + area.getWidth() * float(t.to)));
    if (std::abs(from - to) > .5f) return from < to ? Gesture::from : Gesture::to;
    return t.to < .5 ? Gesture::from : Gesture::to; // on top of each other: take the one with room to move
}

void MacroPanel::resized() {
    finishRename(true);
    done.setBounds(getWidth() - 80, 14, 66, 30);
    add.setBounds(getWidth() - 232, 14, 144, 30);
    learn.setBounds(getWidth() - 312, 14, 72, 30);
    if (current >= 0) clampScroll();
}

void MacroPanel::paint(Graphics& g) {
    if (current < 0) return;
    g.setColour(theme::canvas); g.fillRoundedRectangle(getLocalBounds().toFloat(), 5);
    const auto colour = colourOf(current);
    const double knob = double(processor.macros[size_t(current)]->get());
    const auto& all = targets();
    {
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(getLocalBounds().withTrimmedTop(headerHeight));
        for (int n = 0; n < int(all.size()); ++n) {
            const auto r = row(n);
            if (r.getBottom() < headerHeight || r.getY() > getHeight()) continue;
            const auto& t = all[size_t(n)];
            const auto link = processor.targetLink(t.output);
            const bool ok = link == ReaperHost::Link::ok || !processor.host.connected();
            const float strength = ok ? 1.f : .4f;
            g.setColour(theme::panel); g.fillRect(r);
            g.setColour(colour); g.fillRoundedRectangle(14, float(r.getY() + 15), 5, float(rowHeight - 30), 2.5f);
            const auto range = rangeArea(n);
            const int nameWidth = int(range.getX()) - 28 - 22;
            g.setColour(theme::text); g.setFont(theme::font(14.5f, true)); g.drawText(utf8(t.paramName), 28, r.getY() + 13, nameWidth, 20, Justification::left);
            g.setColour(ok ? theme::dim : link == ReaperHost::Link::missing ? theme::error : theme::warning); g.setFont(theme::font(11.5f));
            g.drawText(ok ? utf8(t.fxName) : link == ReaperHost::Link::missing ? "! " + utf8(t.fxName) + " missing" : link == ReaperHost::Link::conflict ? String("! Already automated")
                     : link == ReaperHost::Link::lost ? String("! Link removed") : String("Released"), 28, r.getY() + 34, nameWidth, 16, Justification::left);

            const auto xOf = [&](double v) { return range.getX() + range.getWidth() * float(v); };
            const auto bar = range.withSizeKeepingCentre(range.getWidth(), 6);
            g.setColour(theme::raised); g.fillRoundedRectangle(bar, 3);
            g.setColour(colour.withAlpha(.6f * strength));
            g.fillRect(Rectangle<float>::leftTopRightBottom(xOf(jmin(t.from, t.to)), bar.getY(), xOf(jmax(t.from, t.to)), bar.getBottom()));
            const double value = rack::valueAt(t.from, t.to, t.curve, knob);
            g.setColour(theme::text.withAlpha(strength)); g.fillRoundedRectangle(xOf(value) - 1, range.getY() - 2, 2, range.getHeight() + 4, 1);
            const auto dot = [&](double v, bool solid) {
                const auto e = Rectangle<float>(13, 13).withCentre({ xOf(v), range.getCentreY() });
                g.setColour(solid ? colour : theme::panel); g.fillEllipse(e);
                g.setColour(colour); g.drawEllipse(e.reduced(1), 2);
            };
            dot(t.from, false); dot(t.to, true);
            g.setFont(theme::font(12));
            const auto words = range.withY(range.getBottom() + 5).withHeight(16).toNearestInt();
            g.setColour(theme::muted);
            g.drawText(processor.host.describe(t, t.from) + "  to  " + processor.host.describe(t, t.to), words, Justification::left);
            g.setColour(theme::text); g.drawText("Now " + processor.host.describe(t, value), words, Justification::right);

            const auto box = curveArea(n).toFloat();
            g.setColour(theme::canvas); g.fillRoundedRectangle(box, 4);
            g.setColour(curveArea(n).contains(hover) ? theme::muted : theme::border); g.drawRoundedRectangle(box.reduced(.5f), 4, 1);
            const auto plot = box.reduced(6);
            Path line;
            for (int i = 0; i <= 24; ++i) {
                const double x = i / 24.0, y = t.from <= t.to ? rack::shape(x, t.curve) : 1 - rack::shape(x, t.curve);
                const Point<float> p(plot.getX() + plot.getWidth() * float(x), plot.getBottom() - plot.getHeight() * float(y));
                if (i == 0) line.startNewSubPath(p); else line.lineTo(p);
            }
            g.setColour(colour.withAlpha(strength)); g.strokePath(line, PathStrokeType(2));
            const double y = t.from <= t.to ? rack::shape(knob, t.curve) : 1 - rack::shape(knob, t.curve);
            g.setColour(theme::text); g.fillEllipse(Rectangle<float>(5, 5).withCentre({ plot.getX() + plot.getWidth() * float(knob), plot.getBottom() - plot.getHeight() * float(y) }));
            theme::drawDots(g, menuArea(n), menuArea(n).contains(hover));
            g.setColour(theme::border.withAlpha(.6f)); g.drawHorizontalLine(r.getBottom() - 1, 0, float(getWidth()));
        }
    }
    g.setColour(theme::panel); g.fillRoundedRectangle(getLocalBounds().withHeight(headerHeight).toFloat(), 5);
    g.setColour(colour); g.fillRoundedRectangle(14, 14, 5, 30, 2.5f);
    g.setColour(theme::text); g.setFont(theme::font(16, true)); g.drawText(titleOf(processor, current), 28, 10, titleArea().getWidth() - 14, 21, Justification::left);
    g.setColour(learn.getToggleState() ? theme::accent : theme::dim); g.setFont(theme::font(12));
    g.drawText(learn.getToggleState() ? String("Move a control in any effect in this chain to map it") : "Macro " + String(current + 1) + "  -  " + String(roundToInt(knob * 100)) + "%",
        28, 31, titleArea().getWidth() - 14, 17, Justification::left);
    g.setColour(theme::border); g.drawHorizontalLine(headerHeight - 1, 0, float(getWidth()));
    if (all.empty()) {
        g.setColour(theme::muted); g.setFont(theme::font(15));
        const auto middle = getLocalBounds().withTrimmedTop(headerHeight);
        g.drawText("This macro doesn't control anything yet.", middle.withSizeKeepingCentre(getWidth(), 24).translated(0, -14), Justification::centred);
        g.setColour(theme::dim); g.setFont(theme::font(13));
        g.drawText("Choose Map parameters, or turn on Learn and move a control.", middle.withSizeKeepingCentre(getWidth(), 20).translated(0, 12), Justification::centred);
    }
    g.setColour(theme::border); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 5, 1);
}

void MacroPanel::mouseDown(const MouseEvent& e) {
    grabKeyboardFocus();
    finishRename(true);
    if (gesture != Gesture::none) return;
    const int n = rowAt(e.y);
    if (n < 0) return;
    if (e.mods.isPopupMenu() || menuArea(n).contains(e.getPosition())) { showMenu(n); return; }
    gesture = gestureAt(e.getPosition(), n);
    if (gesture == Gesture::none) return;
    before = processor.sequence();
    active = n;
    const auto& t = targets()[size_t(n)];
    const auto area = rangeArea(n);
    // Keep the distance to the handle, so it doesn't jump to the pointer.
    grab = e.position.x - (area.getX() + area.getWidth() * float(gesture == Gesture::from ? t.from : t.to));
    if (std::abs(grab) > 9) grab = 0;
}
void MacroPanel::mouseDrag(const MouseEvent& e) {
    if (gesture == Gesture::none || (e.getDistanceFromDragStart() < 2 && processor.sequence() == before)) return;
    auto next = before;
    auto& t = next.macros[size_t(current)].targets[size_t(active)];
    const auto area = rangeArea(active);
    const double at = jlimit(0.0, 1.0, double((e.position.x - grab - area.getX()) / area.getWidth()));
    if (gesture == Gesture::from) t.from = at;
    else if (gesture == Gesture::to) t.to = at;
    else {
        // Up lifts the line in the picture, whichever way the range runs.
        const double lift = double(e.getDistanceFromDragStartY()) / 90 * (t.from <= t.to ? 1 : -1);
        t.curve = jlimit(-1.0, 1.0, t.curve + lift);
        if (std::abs(t.curve) < .04) t.curve = 0;
    }
    processor.preview(next);
    repaint();
}
void MacroPanel::mouseUp(const MouseEvent&) {
    if (gesture == Gesture::none) return;
    const char* name = gesture == Gesture::curve ? "Macro curve" : "Macro range";
    gesture = Gesture::none;
    processor.applyFrom(before, processor.sequence(), name);
    repaint();
}
void MacroPanel::mouseMove(const MouseEvent& e) {
    hover = e.getPosition();
    const auto g = gestureAt(hover, rowAt(e.y));
    setMouseCursor(g == Gesture::curve ? MouseCursor::UpDownResizeCursor : g == Gesture::none ? MouseCursor::NormalCursor : MouseCursor::LeftRightResizeCursor);
}
void MacroPanel::mouseDoubleClick(const MouseEvent& e) {
    if (titleArea().contains(e.getPosition())) { rename(); return; }
    const int n = rowAt(e.y);
    if (n < 0) return;
    const auto& t = targets()[size_t(n)];
    if (curveArea(n).contains(e.getPosition())) change(t.output, "Straight curve", [](auto& x) { x.curve = 0; });
    else if (float(e.x) < rangeArea(n).getX() - 12) processor.host.open(t.fxGuid);
}
void MacroPanel::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& wheel) {
    finishRename(true);
    scrollY -= roundToInt(wheel.deltaY * 200);
    clampScroll();
    repaint();
}
bool MacroPanel::keyPressed(const KeyPress& key) {
    if (key != KeyPress::escapeKey || gesture == Gesture::none) return false; // the editor closes the panel
    gesture = Gesture::none;
    processor.preview(before);
    repaint();
    return true;
}
String MacroPanel::getTooltip() {
    const auto p = getMouseXYRelative();
    const int n = rowAt(p.y);
    if (titleArea().contains(p)) return "Double-click to rename";
    if (n < 0) return {};
    switch (gestureAt(p, n)) {
        case Gesture::from: return "The value with the macro at 0%";
        case Gesture::to: return "The value with the macro at 100%";
        case Gesture::curve: return "Drag up or down to bend. Double-click for a straight line.";
        case Gesture::none: break;
    }
    if (processor.targetLink(targets()[size_t(n)].output) == ReaperHost::Link::conflict)
        return "This parameter already has automation or modulation, so Rack Manager is leaving it alone.";
    return float(p.x) < rangeArea(n).getX() - 12 ? "Double-click to open the effect" : String();
}

void MacroPanel::change(int output, const String& name, const std::function<void(rack::Target&)>& edit) {
    auto next = processor.sequence();
    for (auto& macro : next.macros) for (auto& t : macro.targets) if (t.output == output) edit(t);
    processor.apply(std::move(next), name);
    repaint();
}

void MacroPanel::showMenu(int n) {
    const auto t = targets()[size_t(n)];
    const auto edit = [this, id = t.output](const String& name, std::function<void(rack::Target&)> f) {
        return [safe = SafePointer<MacroPanel>(this), id, name, f] { if (safe) safe->change(id, name, f); };
    };
    const auto link = processor.targetLink(t.output);
    const bool present = processor.host.find(t.fxGuid) != nullptr;
    PopupMenu menu;
    menu.addItem("Open effect", present, false, [safe = SafePointer<MacroPanel>(this), guid = t.fxGuid] { if (safe) safe->processor.host.open(guid); });
    menu.addSeparator();
    menu.addItem("Swap ends", edit("Swap macro range", [](auto& x) { std::swap(x.from, x.to); }));
    menu.addItem("Full range", edit("Full macro range", [](auto& x) { const bool up = x.from <= x.to; x.from = up ? 0 : 1; x.to = up ? 1 : 0; }));
    menu.addItem("Straight curve", edit("Straight curve", [](auto& x) { x.curve = 0; }));
    menu.addSeparator();
    if (link == ReaperHost::Link::ok) menu.addItem("Release", edit("Release parameter", [](auto& x) { x.attached = false; }));
    else menu.addItem("Connect again", present, false, [safe = SafePointer<MacroPanel>(this), id = t.output] { if (safe) safe->processor.reconnect(RackProcessor::none, id); });
    menu.addItem("Remove", [safe = SafePointer<MacroPanel>(this), id = t.output] {
        if (!safe) return;
        auto next = safe->processor.sequence();
        for (auto& macro : next.macros) std::erase_if(macro.targets, [id](const auto& x) { return x.output == id; });
        safe->processor.apply(std::move(next), "Remove from macro");
        safe->repaint();
    });
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(menuArea(n))));
}

void MacroPanel::rename() {
    renaming = std::make_unique<TextEditor>();
    renaming->setFont(theme::font(15));
    renaming->setText(titleOf(processor, current));
    renaming->setBounds(24, 13, jmin(240, titleArea().getWidth()), 30);
    addAndMakeVisible(*renaming);
    renaming->onReturnKey = [this] { finishRename(true); };
    renaming->onEscapeKey = [this] { finishRename(false); };
    renaming->onFocusLost = [this] { finishRename(true); };
    renaming->grabKeyboardFocus();
    renaming->selectAll();
}
void MacroPanel::finishRename(bool keep) {
    if (!renaming) return;
    const auto editor = std::move(renaming); // cleared first, because removing it reports lost focus
    const auto name = editor->getText().trim().substring(0, 200);
    if (!keep || current < 0 || name == titleOf(processor, current)) return;
    auto next = processor.sequence();
    next.macros[size_t(current)].name = name.toStdString(); // empty goes back to "Macro 1"
    processor.apply(std::move(next), "Rename macro");
    repaint();
}
