#pragma once
#include "Curve.h"
#include <string>
#include <vector>

// What the drawing tools do to a curve, and the ready-made shapes. Needs neither JUCE nor REAPER.
namespace cs {
using Marks = std::array<bool, Curve::capacity>; // the selected points

// The point at x, moved to y, or a new one there. -1 if there's no room.
inline int put(Curve& c, double x, double y) {
    const int s = c.segment(x);
    for (int i = s; i <= s + 1; ++i) if (std::abs(c.points[size_t(i)].x - x) < Curve::separation) { c.points[size_t(i)].y = std::clamp(y, 0.0, 1.0); return i; }
    return c.insert(x, y);
}
// Adds a point that goes on in the same way as the segment it splits.
inline int add(Curve& c, double x, double y) {
    const int s = c.segment(x);
    const int i = c.insert(x, y);
    if (i < 0) return i;
    for (auto* p : { &c.points[size_t(s)], &c.points[size_t(i)] }) if (p->shape == Shape::bezier || p->shape == Shape::sine) { p->shape = Shape::smooth; p->tension = 0; }
    return i;
}
// A straight line between two places, instead of the points that were there. Leaves the curve alone if it can't.
inline void line(Curve& c, double x1, double y1, double x2, double y2) {
    if (x2 < x1) { std::swap(x1, x2); std::swap(y1, y2); }
    const auto before = c;
    for (int i = c.count - 2; i > 0; --i) if (c.points[size_t(i)].x >= x1 && c.points[size_t(i)].x <= x2) c.erase(i);
    const int a = put(c, x1, y1), b = put(c, x2, y2);
    if (a < 0 || b < 0) c = before; else if (a != b) c.points[size_t(a)].shape = Shape::linear;
}
// Freehand: a point on each division from one place to the next.
inline void sketch(Curve& c, int divisions, double x1, double y1, double x2, double y2) {
    const int from = int(std::lround(std::clamp(x1, 0.0, 1.0) * divisions)), to = int(std::lround(std::clamp(x2, 0.0, 1.0) * divisions));
    for (int k = std::min(from, to); k <= std::max(from, to); ++k) {
        const double x = double(k) / divisions, reach = .49 / divisions;
        for (int i = c.count - 2; i > 0; --i) if (std::abs(c.points[size_t(i)].x - x) < reach) c.erase(i);
        const int i = put(c, x, from == to ? y2 : y1 + (y2 - y1) * double(k - from) / double(to - from));
        if (i >= 0) c.points[size_t(i)].shape = Shape::linear;
    }
}
// Moves the marked points together, so that `anchor` gets as near to x and y as the rest allow.
inline void shift(const Curve& before, Curve& c, const Marks& marks, int anchor, double x, double y) {
    const auto& from = before.points;
    double dx = x - from[size_t(anchor)].x, dy = y - from[size_t(anchor)].y, low = -2, high = 2, down = -1, up = 1;
    for (int i = 0; i < before.count; ++i) {
        const auto n = size_t(i);
        if (!marks[n]) continue;
        down = std::max(down, -from[n].y); up = std::min(up, 1 - from[n].y);
        if (i == 0 || i == before.count - 1) { low = high = 0; continue; }
        if (!marks[n - 1]) low = std::max(low, from[n - 1].x + Curve::separation - from[n].x);
        if (!marks[n + 1]) high = std::min(high, from[n + 1].x - Curve::separation - from[n].x);
    }
    dx = low <= high ? std::clamp(dx, low, high) : 0; dy = std::clamp(dy, down, up);
    c = before;
    for (int i = 0; i < before.count; ++i) if (marks[size_t(i)]) { c.points[size_t(i)].x += dx; c.points[size_t(i)].y = std::clamp(from[size_t(i)].y + dy, 0.0, 1.0); }
}
inline void setShape(Curve& c, int segment, Shape shape) {
    if (segment < 0 || segment >= c.count - 1) return;
    auto& a = c.points[size_t(segment)];
    if (shape == Shape::bezier && a.shape != Shape::bezier) {
        const double b = c.points[size_t(segment) + 1].y;
        a.handle1X = 1.0 / 3; a.handle2X = 2.0 / 3; a.handle1Y = a.y + (b - a.y) / 3; a.handle2Y = a.y + 2 * (b - a.y) / 3;
    }
    a.shape = shape;
}
inline void bend(Curve& c, int segment, double startTension, double up) { // up lifts the line
    auto& a = c.points[size_t(segment)];
    if (a.shape == Shape::bezier) return;
    if (a.shape == Shape::sine) a.shape = Shape::smooth;
    if (a.shape != Shape::smooth) a.shape = Shape::power;
    a.tension = std::clamp(startTension - (c.points[size_t(segment) + 1].y >= a.y ? up : -up), -1.0, 1.0);
    if (std::abs(a.tension) < .03) a.tension = 0;
}
inline void invert(Curve& c) {
    for (int i = 0; i < c.count; ++i) { auto& p = c.points[size_t(i)]; p.y = 1 - p.y; p.handle1Y = 1 - p.handle1Y; p.handle2Y = 1 - p.handle2Y; }
}

struct Preset { const char* name; std::vector<Point> points; };
inline const std::vector<Preset>& presets() {
    using S = Shape;
    const auto p = [](double x, double y, S s = S::linear, double tension = 0) { Point q; q.x = x; q.y = y; q.shape = s; q.tension = tension; q.handle1Y = q.handle2Y = y; return q; };
    const auto pulses = [&](int n, double wide) { std::vector<Point> all; for (int i = 0; i < n; ++i) { all.push_back(p(double(i) / n, 1, S::step)); all.push_back(p((i + wide) / n, 0, S::step)); } all.push_back(p(1, 0)); return all; };
    static const std::vector<Preset> all {
        { "Flat", { p(0, 1), p(1, 1) } },
        { "Ducking", { p(0, 0, S::power, -.5), p(.35, 1), p(1, 1) } },
        { "Pump", { p(0, 0, S::smooth), p(.75, 1), p(1, 1) } },
        { "Ramp up", { p(0, 0), p(1, 1) } },
        { "Ramp down", { p(0, 1), p(1, 0) } },
        { "Pluck", { p(0, 1, S::power, -.5), p(1, 0) } },
        { "Swell", { p(0, 0, S::power, .5), p(1, 1) } },
        { "Triangle", { p(0, 0), p(.5, 1), p(1, 0) } },
        { "Sine", { p(0, 0, S::sine), p(.5, 1, S::sine), p(1, 0) } },
        { "Pulse", { p(0, 0, S::step), p(.5, 1, S::step), p(1, 1) } },
        { "Gate", pulses(8, .5) },
        { "Stairs", { p(0, 0, S::step), p(.25, 1. / 3, S::step), p(.5, 2. / 3, S::step), p(.75, 1, S::step), p(1, 1) } },
    };
    return all;
}
inline Curve curveOf(const Preset& preset) {
    Curve c; c.count = int(preset.points.size());
    std::copy(preset.points.begin(), preset.points.end(), c.points.begin());
    return c;
}

// The parameters a curve moves. A target beside this plugin follows one of its outputs, through REAPER's own link.
// One on another track can't be linked, so the plugin sets it while playing.
constexpr int maxTargets = 16, curveCount = 4;
struct Target {
    int output = 0, curve = 0;
    std::string guid, fx, name; // the effect
    int param = -1;
    double from = 0, to = 1, bend = 0;
    std::string track, ident;   // only for one on another track
    bool distant() const noexcept { return !track.empty(); }
    bool operator==(const Target&) const = default;
};
using Targets = std::vector<Target>;
inline int freeOutput(const Targets& all) {
    for (int n = 0; n < maxTargets; ++n) if (std::none_of(all.begin(), all.end(), [n](const auto& t) { return t.output == n; })) return n;
    return -1;
}

// How long a cycle lasts, in beats.
inline constexpr double beatsOf[] { .0625, .125, .25, .5, 1, 2, 4, 8, 16, 32 };
enum class Feel { straight, triplet, dotted };
inline double lengthOf(int choice, Feel feel) noexcept { return beatsOf[std::clamp(choice, 0, 9)] * (feel == Feel::triplet ? 2. / 3 : feel == Feel::dotted ? 1.5 : 1); }
}
