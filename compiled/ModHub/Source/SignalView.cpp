#include "Views.h"
using namespace juce;
using theme::font;
using hub::Type;

namespace {
constexpr float lowest = -72;
float ofLevel(double db) { return jlimit(0.f, 1.f, float((db - double(lowest)) / -double(lowest))); }
}
int SignalView::partAt(Point<float> p) const {
    const auto* m = bench.chosen();
    if (!m) return 0;
    const auto r = plot();
    if (m->type == Type::knob || m->type == Type::pad) return r.expanded(6).contains(p) ? 4 : 0;
    if (m->type == Type::follower) {
        const float low = std::abs(p.y - (r.getBottom() - r.getHeight() * ofLevel(m->follow.floor))), top = std::abs(p.y - (r.getBottom() - r.getHeight() * ofLevel(m->follow.ceiling)));
        return jmin(low, top) > 9 ? 0 : low < top ? 1 : 2;
    }
    if (m->type == Type::envelope) {
        const auto o = pictures::outline(*m, r.withTrimmedBottom(16));
        int best = 0; float nearest = 14;
        for (auto [n, at] : { std::pair { 1, o.top }, { 2, o.hold }, { 3, o.end } }) if (const float d = p.getDistanceFrom(at); d < nearest) { nearest = d; best = n; }
        return best;
    }
    return 0;
}
void SignalView::paint(Graphics& g) {
    const auto* m = bench.chosen();
    const auto whole = getLocalBounds().toFloat();
    g.setColour(theme::canvas); g.fillRoundedRectangle(whole, 6);
    if (!m) return;
    const auto r = plot();
    const auto colour = pictures::colourOf(m->slot).withAlpha(m->on ? 1.f : .45f);
    const auto now = bench.plugin.now(m->slot);
    const auto level = [&](float y) { return r.getBottom() - r.getHeight() * y; };
    const auto label = [&](const String& s, float x, float y, Justification j = Justification::left) { g.setFont(font(12)); g.drawText(s, Rectangle<float>(x, y, 200, 16), j); };
    constexpr int seconds = 8 * HubProcessor::columnsPerSecond;
    if (m->type == Type::follower) {
        for (int db = -60; db < 0; db += 12) { const float y = level(ofLevel(db)); g.setColour(theme::border.withAlpha(.5f)); g.drawHorizontalLine(roundToInt(y), r.getX(), r.getRight()); g.setColour(theme::dim); label(String(db), r.getX() + 3, y - 15); }
        const float low = level(ofLevel(m->follow.floor)), top = level(ofLevel(m->follow.ceiling));
        g.setColour(colour.withMultipliedAlpha(.07f)); g.fillRect(Rectangle<float>::leftTopRightBottom(r.getX(), top, r.getRight(), low));
        pictures::stroke(g, pictures::trail(bench.plugin, m->slot, r, seconds, [](const auto& c) { return ofLevel(double(c.level)); }), r, colour, 2);
        const auto line = [&](float y, const String& words, bool lit) {
            g.setColour(theme::solo.withAlpha(lit ? 1.f : .75f)); g.fillRect(r.getX(), y - (lit ? 1.f : .5f), r.getWidth(), lit ? 2.f : 1.f);
            const auto tag = Rectangle<float>(r.getRight() - 112, y - 9, 108, 18); g.setColour(theme::soloDark); g.fillRoundedRectangle(tag, 4); g.setColour(theme::solo); g.setFont(font(12)); g.drawText(words, tag, Justification::centred);
        };
        line(low, "0% at " + String(roundToInt(m->follow.floor)) + " dB", hover == 1 || active == 1); line(top, "100% at " + String(roundToInt(m->follow.ceiling)) + " dB", hover == 2 || active == 2);
    } else if (m->type == Type::envelope) {
        const auto area = r.withTrimmedBottom(16);
        const auto o = pictures::outline(*m, area);
        for (float y : { 0.f, .5f, 1.f }) { g.setColour(theme::border.withAlpha(.5f)); g.drawHorizontalLine(roundToInt(area.getBottom() - area.getHeight() * y), area.getX(), area.getRight()); }
        g.setColour(theme::border.withAlpha(.5f)); for (auto p : { o.top, o.hold, o.held }) g.drawVerticalLine(roundToInt(p.x), area.getY(), area.getBottom());
        auto line = pictures::envelope(o); g.setColour(colour); g.strokePath(line, PathStrokeType(2.6f, PathStrokeType::curved, PathStrokeType::rounded));
        int n = 0;
        for (auto p : { o.top, o.hold, o.end }) { const bool lit = ++n == hover || n == active; const auto e = Rectangle<float>(lit ? 14.f : 11.f, lit ? 14.f : 11.f).withCentre(p); g.setColour(theme::canvas); g.fillEllipse(e); g.setColour(colour); g.drawEllipse(e.reduced(1), 2); }
        g.setColour(theme::dim); g.setFont(font(12));
        const auto part = [&](const char* name, float a, float b) { if (b - a > 34) g.drawText(name, Rectangle<float>(a, area.getBottom() + 2, b - a, 14), Justification::centred); };
        part("Attack", o.start.x, o.top.x); part("Decay", o.top.x, o.hold.x); part("Sustain", o.hold.x, o.held.x); part("Release", o.held.x, o.end.x);
        const int stage = int(now.phase);
        const float height = area.getBottom() - area.getHeight() * now.value;
        if (stage > 0) pictures::dot(g, { stage == 1 ? o.start.x + (o.top.x - o.start.x) * now.value : stage == 2 ? o.held.x : o.held.x + (o.end.x - o.held.x) * jlimit(0.f, 1.f, 1 - now.value / jmax(.01f, float(m->sustain))), height }, colour);
    } else if (m->type == Type::knob || m->type == Type::pad) {
        for (int i = 0; i <= 4; ++i) { g.setColour(theme::border.withAlpha(i == 2 ? .8f : .4f)); g.drawVerticalLine(roundToInt(r.getX() + r.getWidth() * float(i) / 4), r.getY(), r.getBottom()); if (m->type == Type::pad) g.drawHorizontalLine(roundToInt(level(float(i) / 4)), r.getX(), r.getRight()); }
        const float x = r.getX() + r.getWidth() * bench.plugin.knobs[size_t(m->slot)]->get(), y = m->type == Type::pad ? level(bench.plugin.seconds[size_t(m->slot)]->get()) : r.getCentreY();
        g.setColour(colour.withMultipliedAlpha(.16f)); g.fillRect(Rectangle<float>::leftTopRightBottom(r.getX(), m->type == Type::pad ? y : r.getY(), x, r.getBottom()));
        g.setColour(colour.withMultipliedAlpha(.7f)); g.fillRect(x - .75f, r.getY(), 1.5f, r.getHeight()); if (m->type == Type::pad) g.fillRect(r.getX(), y - .75f, r.getWidth(), 1.5f);
        pictures::dot(g, { x, y }, colour, active == 4 ? 20.f : 16.f);
        g.setColour(theme::text); g.setFont(font(26, true));
        const String words = String(roundToInt(now.value * 100)) + "%" + (m->type == Type::pad ? "   " + String(roundToInt(now.second * 100)) + "%" : String());
        g.drawText(words, r.reduced(10, 6).removeFromTop(32), Justification::left);
    } else {
        for (float y : { 0.f, .25f, .5f, .75f, 1.f }) { g.setColour(theme::border.withAlpha(y == .5f ? .8f : .4f)); g.drawHorizontalLine(roundToInt(level(y)), r.getX(), r.getRight()); }
        pictures::stroke(g, pictures::trail(bench.plugin, m->slot, r, seconds, [](const auto& c) { return c.value; }), r, colour, 2.2f);
        pictures::dot(g, { r.getRight(), level(now.value) }, colour);
        g.setColour(theme::text); g.setFont(font(26, true)); g.drawText(String(roundToInt(now.value * 100)) + "%", r.reduced(10, 6).removeFromTop(32), Justification::left);
        g.setColour(theme::dim); g.setFont(font(12.5f));
        g.drawText(m->type == Type::note ? "The last note, from " + MidiMessage::getMidiNoteName(m->low, true, true, 4) + " to " + MidiMessage::getMidiNoteName(m->high, true, true, 4) : m->type == Type::velocity ? String("How hard the last note was played")
            : m->type == Type::pressure ? String("How hard the keys are held") : m->type == Type::controller ? "MIDI controller " + String(m->number) : m->type == Type::bend ? String("The pitch wheel, 50% at rest") : String("The last eight seconds"), r.reduced(11, 4).withTrimmedTop(34).removeFromTop(18), Justification::left);
    }
    g.setColour(theme::border); g.drawRoundedRectangle(whole.reduced(.5f), 6, 1);
}
void SignalView::movePad(const MouseEvent& e) {
    const auto r = plot();
    const int slot = start.slot;
    *bench.plugin.knobs[size_t(slot)] = jlimit(0.f, 1.f, (e.position.x - r.getX()) / r.getWidth());
    if (start.type == Type::pad) *bench.plugin.seconds[size_t(slot)] = jlimit(0.f, 1.f, (r.getBottom() - e.position.y) / r.getHeight());
}
void SignalView::mouseDown(const MouseEvent& e) {
    active = partAt(e.position);
    if (!active) return;
    bench.pin();
    start = *bench.chosen();
    if (active == 4) { bench.plugin.knobs[size_t(start.slot)]->beginChangeGesture(); if (start.type == Type::pad) bench.plugin.seconds[size_t(start.slot)]->beginChangeGesture(); movePad(e); }
}
void SignalView::mouseDrag(const MouseEvent& e) {
    if (!active || !bench.chosen()) return;
    if (active == 4) { movePad(e); return; }
    const auto r = plot();
    if (start.type == Type::follower) {
        const double db = jlimit(-72.0, 0.0, double(lowest) + double((r.getBottom() - e.position.y) / r.getHeight()) * 72);
        bench.edit({}, false, [&](auto& m) { if (active == 1) m.follow.floor = jmin(db, m.follow.ceiling - env::leastRange); else m.follow.ceiling = jmax(db, m.follow.floor + env::leastRange); });
        return;
    }
    const double across = double(e.getDistanceFromDragStartX()) / double(r.getWidth()) * 3;
    const auto stretch = [&](double ms) { return jlimit(0.0, 20000.0, 4000 * std::pow(jmax(0.0, std::sqrt(ms / 4000) + across), 2)); };
    bench.edit({}, false, [&](auto& m) {
        if (active == 1) m.attack = stretch(start.attack);
        else if (active == 3) m.release = stretch(start.release);
        else { m.decay = stretch(start.decay); m.sustain = jlimit(0.0, 1.0, start.sustain - double(e.getDistanceFromDragStartY()) / double(r.getHeight() - 16)); }
    });
}
void SignalView::mouseUp(const MouseEvent& e) {
    if (active == 4) { bench.plugin.knobs[size_t(start.slot)]->endChangeGesture(); if (start.type == Type::pad) bench.plugin.seconds[size_t(start.slot)]->endChangeGesture(); }
    else if (active && e.mouseWasDraggedSinceMouseDown()) bench.edit(start.type == Type::follower ? "Range" : "Envelope", true, [](auto&) {});
    active = 0;
    bench.unpin();
}
void SignalView::mouseMove(const MouseEvent& e) {
    hover = partAt(e.position);
    const auto* m = bench.chosen();
    setMouseCursor(hover == 0 ? MouseCursor::NormalCursor : hover == 4 ? MouseCursor::CrosshairCursor : m && m->type == Type::follower ? MouseCursor::UpDownResizeCursor : hover == 2 ? MouseCursor::DraggingHandCursor : MouseCursor::LeftRightResizeCursor);
}
String SignalView::getTooltip() {
    const auto* m = bench.chosen();
    if (!m || active) return {};
    if (m->type == Type::follower) return hover == 1 ? "Sound below this counts as 0%" : hover == 2 ? "Sound above this counts as 100%" : String();
    if (m->type == Type::envelope) return hover == 1 ? "Attack" : hover == 2 ? "Sideways for decay, up and down for sustain" : hover == 3 ? "Release" : String();
    return hover == 4 ? "Drag to move it. It can be automated or put on a controller as " + bench.plugin.knobs[size_t(m->slot)]->getName(40) + "." : String();
}
