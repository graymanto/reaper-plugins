#pragma once
#include "Processor.h"
#include "../../Shared/Theme.h"

// How each kind of modulator looks and is named, on the cards, in the editor and in the picker.
namespace pictures {
using namespace juce;
inline Colour colourOf(int slot) { return theme::lanes[size_t(slot) % std::size(theme::lanes)]; }
inline String kindOf(const hub::Modulator& m) {
    if (m.type == hub::Type::shape) return m.steps ? "Steps" : m.fromNotes && m.once ? "Shot" : hub::waveOf(m.points) < 0 ? "Curve" : "LFO";
    if (m.type == hub::Type::controller) return "CC " + String(m.number);
    return hub::typeNames[int(m.type)];
}
inline String nameOf(const hub::Modulator& m) { return m.name.empty() ? kindOf(m) : theme::utf8(m.name); }
inline String nameOf(const hub::Scene& s, const hub::Modulator& m) { // numbered if several would look the same
    const auto name = nameOf(m);
    int same = 0, place = 0;
    for (const auto& o : s.modulators) if (nameOf(o) == name) { ++same; if (o.slot <= m.slot) ++place; }
    return same > 1 ? name + " " + String(place) : name;
}

struct Division { double beats; const char* name; };
inline constexpr Division divisions[] { { .125, "1/32" }, { 1. / 6, "1/16 triplet" }, { .25, "1/16" }, { 1. / 3, "1/8 triplet" }, { .375, "1/16 dotted" }, { .5, "1/8" }, { 2. / 3, "1/4 triplet" }, { .75, "1/8 dotted" }, { 1, "1/4" },
    { 4. / 3, "1/2 triplet" }, { 1.5, "1/4 dotted" }, { 2, "1/2" }, { 3, "3 beats" }, { 4, "4 beats" }, { 6, "6 beats" }, { 8, "8 beats" }, { 12, "12 beats" }, { 16, "16 beats" }, { 32, "32 beats" }, { 64, "64 beats" } };
inline int divisionOf(double beats) { int best = 0; for (int i = 0; i < int(std::size(divisions)); ++i) if (std::abs(std::log(divisions[i].beats / beats)) < std::abs(std::log(divisions[best].beats / beats))) best = i; return best; }
inline String rateOf(const hub::Modulator& m) { return m.sync ? String(divisions[divisionOf(m.beats)].name) : m.hz < 10 ? String(m.hz, 2) + " Hz" : String(m.hz, 1) + " Hz"; }

inline Path curve(const hub::Points& p, Rectangle<float> r) {
    Path path;
    const auto at = [&](double x, double y) { return Point<float>(r.getX() + r.getWidth() * float(x), r.getBottom() - r.getHeight() * float(y)); };
    path.startNewSubPath(at(p.front().x, p.front().y));
    for (size_t i = 0; i + 1 < p.size(); ++i) {
        const auto &a = p[i], &b = p[i + 1];
        if (a.shape == cs::Shape::step) path.lineTo(at(b.x, a.y));
        else if (a.shape != cs::Shape::linear) for (int k = 1, n = jmax(3, int((b.x - a.x) * double(r.getWidth()) / 2)); k < n; ++k) { const double x = a.x + (b.x - a.x) * k / n; path.lineTo(at(x, cs::between(a, b, x))); }
        path.lineTo(at(b.x, b.y));
    }
    return path;
}
inline void stroke(Graphics& g, const Path& line, Rectangle<float> r, Colour colour, float width = 1.8f) {
    Path fill = line; fill.lineTo(r.getRight(), r.getBottom()); fill.lineTo(line.isEmpty() ? r.getX() : line.getBounds().getX(), r.getBottom()); fill.closeSubPath();
    g.setColour(colour.withMultipliedAlpha(.13f)); g.fillPath(fill);
    g.setColour(colour); g.strokePath(line, PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded));
}
inline void steps(Graphics& g, const std::vector<double>& levels, Rectangle<float> r, Colour colour, int lit = -1) {
    const float w = r.getWidth() / float(levels.size()), gap = w > 9 ? 2.f : w > 4 ? 1.f : .5f;
    for (size_t i = 0; i < levels.size(); ++i) {
        const float h = jmax(2.f, r.getHeight() * float(levels[i]));
        g.setColour(colour.withMultipliedAlpha(int(i) == lit ? 1.f : .5f)); g.fillRoundedRectangle(r.getX() + float(i) * w + gap / 2, r.getBottom() - h, w - gap, h, jmin(2.f, w / 4));
    }
}
inline void dot(Graphics& g, Point<float> p, Colour colour, float size = 8) {
    g.setColour(colour.withAlpha(.3f)); g.fillEllipse(Rectangle<float>(size * 1.9f, size * 1.9f).withCentre(p));
    g.setColour(colour.brighter(.5f)); g.fillEllipse(Rectangle<float>(size, size).withCentre(p));
}
// An envelope's outline. Each part gets room by its length, but never disappears.
struct Outline { Point<float> start, top, hold, held, end; };
inline Outline outline(const hub::Modulator& m, Rectangle<float> r) {
    const auto room = [](double ms) { return float(std::sqrt(ms / 4000)); };
    const float a = room(m.attack), d = room(m.decay), l = room(m.release), scale = r.getWidth() / jmax(1.f, a + d + l + .35f), y = r.getBottom() - r.getHeight() * float(m.sustain);
    Outline o;
    o.start = r.getBottomLeft(); o.top = { r.getX() + a * scale, r.getY() }; o.hold = { o.top.x + d * scale, y }; o.held = { o.hold.x + .35f * r.getWidth() / jmax(1.f, a + d + l + .35f), y }; o.end = { o.held.x + l * scale, r.getBottom() };
    return o;
}
inline Path envelope(const Outline& o) {
    Path p; p.startNewSubPath(o.start); p.lineTo(o.top);
    p.quadraticTo({ o.top.x + (o.hold.x - o.top.x) * .3f, o.hold.y }, o.hold); p.lineTo(o.held);
    p.quadraticTo({ o.held.x + (o.end.x - o.held.x) * .3f, o.end.y }, o.end);
    return p;
}
// The last few seconds, newest on the right. pick chooses what to draw, from 0 to 1.
template <class Pick> Path trail(const HubProcessor& p, int slot, Rectangle<float> r, int columns, Pick&& pick) {
    Path path;
    const int end = p.written(), first = jmax(0, p.firstColumn(slot), end - columns);
    for (int n = first; n < end; ++n) {
        const Point<float> at(r.getRight() - float(end - 1 - n) * r.getWidth() / float(columns - 1), r.getBottom() - r.getHeight() * jlimit(0.f, 1.f, pick(p.column(slot, n))));
        if (n == first) path.startNewSubPath(at); else path.lineTo(at);
    }
    return path;
}
inline void keys(Graphics& g, Rectangle<float> r, Colour colour, float share) { // a little keyboard, lit up to a point
    constexpr int whites = 10; const float w = r.getWidth() / whites;
    for (int i = 0; i < whites; ++i) { g.setColour(float(i) + .5f < share * whites ? colour.withMultipliedAlpha(.8f) : theme::raised); g.fillRoundedRectangle(r.getX() + float(i) * w + .75f, r.getY(), w - 1.5f, r.getHeight(), 1.5f); }
    for (int i = 0; i < whites - 1; ++i) if (const int k = i % 7; k != 2 && k != 6) { g.setColour(theme::canvas); g.fillRect(r.getX() + float(i + 1) * w - w * .28f, r.getY(), w * .56f, r.getHeight() * .58f); }
}
}
