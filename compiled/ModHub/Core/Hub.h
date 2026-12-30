#pragma once
#include "../../CurveShaper/Core/Curve.h"
#include "../../EnvelopeFollower/Core/Follower.h"
#include "../../Shared/Blocks.h"
#include "../../Shared/Range.h"
#include <array>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

// Everything the user edits. Nothing here depends on JUCE or REAPER.
namespace hub {
using namespace seq;
constexpr int maxModulators = 8;  // per scene. Each has a fixed slot, which its colour, knob and routes go by
constexpr int maxTargets = 32;    // effect parameters, one plugin output each
constexpr int maxScenes = 16;     // fixed, because automation stores the Scene parameter as a fraction of it
constexpr int maxSteps = 32;
// The plugin's parameters in order: outputs, Instance, On, Scene, then a knob and a second knob per slot.
constexpr int instanceParameter = maxTargets, onParameter = instanceParameter + 1, sceneParameter = onParameter + 1,
    firstKnob = sceneParameter + 1, firstSecond = firstKnob + maxModulators;

enum class Type : int { shape, random, envelope, follower, note, velocity, pressure, controller, bend, knob, pad };
constexpr int typeCount = 11;
constexpr const char* typeNames[typeCount] { "Shape", "Random", "Envelope", "Follower", "Note", "Velocity", "Pressure", "Controller", "Pitch bend", "Knob", "XY pad" };
constexpr bool isTimed(Type t) noexcept { return t == Type::shape || t == Type::random; }
constexpr bool isFromNotes(Type t) noexcept { return t >= Type::note && t <= Type::bend; }

using Points = std::vector<cs::Point>; // from x = 0 to x = 1, in order

inline double evaluate(const Points& p, double x) noexcept {
    if (p.empty()) return 0;
    if (!(x > 0)) return p.front().y;
    if (x >= 1) return p.back().y;
    const auto next = std::upper_bound(p.begin(), p.end(), x, [](double v, const cs::Point& q) { return v < q.x; });
    if (next == p.begin()) return next->y;
    return next == p.end() ? p.back().y : cs::between(*(next - 1), *next, x);
}
inline bool isValid(const Points& p) noexcept {
    if (p.size() < 2 || p.size() > 256 || p.front().x != 0 || p.back().x != 1) return false;
    for (std::size_t i = 0; i < p.size(); ++i) {
        const auto& q = p[i];
        if (!std::isfinite(q.x) || !(q.y >= 0 && q.y <= 1) || !(std::abs(q.tension) <= 1) || int(q.shape) < 0 || int(q.shape) > int(cs::Shape::sine)
            || !(q.handle1X >= 0 && q.handle1X <= q.handle2X && q.handle2X <= 1 && q.handle1Y >= 0 && q.handle1Y <= 1 && q.handle2Y >= 0 && q.handle2Y <= 1)
            || (i && !(q.x - p[i - 1].x >= cs::Curve::separation * .999))) return false;
    }
    return true;
}

// A sine needs quarter waves, which the curves don't have, so bezier ones stand in, to within 0.1%.
inline Points sineWave() {
    Points p(4);
    p[0].x = 0; p[0].y = .5; p[0].shape = cs::Shape::bezier; p[0].handle1X = .32613; p[0].handle1Y = .5 + .5 * .51229; p[0].handle2X = .63809; p[0].handle2Y = 1;
    p[1].x = .25; p[1].y = 1; p[1].shape = cs::Shape::sine; p[1].handle1Y = p[1].handle2Y = 1;
    p[2].x = .75; p[2].y = 0; p[2].shape = cs::Shape::bezier; p[2].handle1X = 1 - .63809; p[2].handle1Y = 0; p[2].handle2X = 1 - .32613; p[2].handle2Y = .5 - .5 * .51229;
    p[3].x = 1; p[3].y = .5; p[3].handle1Y = p[3].handle2Y = .5;
    return p;
}
// The starting shapes. Each is an ordinary curve, so any of them can be drawn on.
struct Wave { const char* name; Points points; };
inline const std::vector<Wave>& waves() {
    using enum cs::Shape;
    const auto at = [](double x, double y, cs::Shape shape = linear, double tension = 0) { cs::Point p; p.x = x; p.y = y; p.shape = shape; p.tension = tension; p.handle1Y = p.handle2Y = y; return p; };
    static const std::vector<Wave> all {
        { "Sine", sineWave() },
        { "Triangle", { at(0, 0), at(.5, 1), at(1, 0) } },
        { "Saw up", { at(0, 0), at(1, 1) } },
        { "Saw down", { at(0, 1), at(1, 0) } },
        { "Square", { at(0, 1, step), at(.5, 0, step), at(1, 0) } },
        { "Pulse", { at(0, 1, step), at(.25, 0, step), at(1, 0) } },
        { "Swell", { at(0, 0, sine), at(.5, 1, sine), at(1, 0) } },
        { "Pluck", { at(0, 1, power, -.6), at(1, 0) } },
        { "Duck", { at(0, 0, power, -.35), at(.45, 1), at(1, 1) } },
        { "Rise", { at(0, 0, power, .55), at(1, 1) } },
        { "Gate", { at(0, 0), at(.02, 1), at(.5, 1), at(.52, 0), at(1, 0) } },
        { "Stairs", { at(0, 0, step), at(.25, 1. / 3, step), at(.5, 2. / 3, step), at(.75, 1, step), at(1, 1) } },
        { "Bounce", { at(0, 1, power, .4), at(.4, 0, power, -.4), at(.55, .6, power, .4), at(.72, 0, power, -.4), at(.82, .3, power, .4), at(.92, 0), at(1, 0) } },
        { "Flat", { at(0, 1), at(1, 1) } },
    };
    return all;
}
inline int waveOf(const Points& p) { // -1 once it's been drawn on
    for (int n = 0; n < int(waves().size()); ++n) if (waves()[std::size_t(n)].points == p) return n;
    return -1;
}

struct Modulator {
    int slot = 0;
    Type type = Type::shape;
    std::string name;       // empty for its type's name
    bool on = true;
    double depth = 1, smooth = 0; // smooth in ms

    // Shape and random
    bool sync = true;       // to the tempo, or in Hz
    double beats = 4, hz = 1, phase = 0; // beats are quarter notes per cycle
    bool fromNotes = false; // starts again with each note
    bool once = false;      // then stops at the end
    bool steps = false;     // plays the steps, not the points
    Points points = sineWave();
    std::vector<double> levels = std::vector<double>(16, .5);
    double glide = 0;       // between steps or random values, 0 to 1
    int seed = 1;

    // Envelope
    double attack = 5, decay = 200, sustain = .5, release = 300; // ms, and a level
    double byVelocity = 0;  // how far softer notes lower it
    bool fromSound = false; // started by sound, not notes
    double threshold = -24;

    // Follower, and envelopes started by sound
    bool sidechain = false;
    env::Settings follow;

    // From notes
    int channel = 0;        // 0 for any
    int number = 1;         // the controller
    int low = 36, high = 96;

    bool gated = false;     // the blocks let it through
    Blocks gate;
    bool operator==(const Modulator&) const = default;
};

enum class Field : int { rate, depth, phase };
constexpr int fieldCount = 3;
constexpr const char* fieldNames[fieldCount] { "Rate", "Depth", "Phase" };
constexpr bool hasField(Type t, Field f) noexcept { return f == Field::depth || t == Type::shape || (t == Type::random && f == Field::rate); }

// One modulator moving one thing: an effect's parameter, another modulator, or how much of another route gets through.
struct Route {
    int slot = 0;
    bool second = false;    // the pad's up and down
    int output = -1;        // which target, or -1 for a modulator's field
    int into = 0;
    Field field = Field::rate;
    double from = 0, to = 1, curve = 0; // normalized. from may be the larger
    int through = -1;       // if it's a slot, this moves the amount of that slot's route to the same place
    bool throughSecond = false;
    bool scales = false;    // multiplies what the others do there, from 0 to 1, rather than adding to it

    bool rides() const noexcept { return through >= 0; }
    bool samePlace(const Route& o) const noexcept { return output == o.output && (output >= 0 || (into == o.into && field == o.field)); }
    bool isOn(const Route& carrier) const noexcept { return rides() && !carrier.rides() && through == carrier.slot && throughSecond == carrier.second && samePlace(carrier); }
    bool sameTarget(const Route& o) const noexcept { return samePlace(o) && through == o.through && (!rides() || throughSecond == o.throughSecond); }
    bool sameEnds(const Route& o) const noexcept { return slot == o.slot && second == o.second && sameTarget(o); }
    // Tells apart the routes of one slot.
    int id() const noexcept { return (output >= 0 ? output * 2 : 1000 + (into * fieldCount + int(field)) * 2) + second + (rides() ? (1 + through * 2 + throughSecond) * 2000 : 0); }
    bool operator==(const Route&) const = default;
};
// An effect's parameter that ModHub moves. Shared by every scene, because the REAPER links are.
struct Target {
    int output = 0;
    std::string guid, fx, name;
    int param = -1;
    double rest = 0;        // where it was, and where it goes when nothing moves it
    bool operator==(const Target&) const = default;
};
struct Scene {
    int number = 0;         // never changes, because automation refers to it
    std::string name;
    std::vector<Modulator> modulators; // in slot order
    std::vector<Route> routes;
    Tick length = barsToTicks(1, 4, 4), grid = ticksPerQuarter / 4; // of the gates
    int numerator = 4, denominator = 4;
    double gateFade = 10;   // ms
    bool operator==(const Scene&) const = default;

    const Modulator* at(int slot) const noexcept { for (const auto& m : modulators) if (m.slot == slot) return &m; return nullptr; }
    Modulator* at(int slot) noexcept { return const_cast<Modulator*>(std::as_const(*this).at(slot)); }
    // In the first free slot. Null if it's full.
    Modulator* add(Type type) {
        int slot = 0;
        for (const auto& m : modulators) if (m.slot == slot) ++slot;
        if (slot == maxModulators) return nullptr;
        Modulator m;
        m.slot = slot; m.type = type; m.seed = slot + 1;
        if (type == Type::random) { m.beats = 1; m.glide = 0; }
        if (type == Type::shape) for (int i = 0; i < 16; ++i) m.levels[std::size_t(i)] = i % 4 == 0 ? 1 : i % 2 == 0 ? .6 : .25;
        m.gate.paint(0, length); // so switching the gate on changes nothing until it's drawn on
        return &*modulators.insert(modulators.begin() + slot, std::move(m));
    }
    void remove(int slot) {
        std::erase_if(modulators, [slot](const auto& m) { return m.slot == slot; });
        std::erase_if(routes, [slot](const auto& r) { return r.slot == slot || (r.output < 0 && r.into == slot); });
        tidy();
    }
    // Drops what was moving a route that has gone.
    void tidy() {
        const auto all = routes;
        std::erase_if(routes, [&all](const auto& r) { return r.rides() && std::none_of(all.begin(), all.end(), [&r](const auto& o) { return r.isOn(o); }); });
    }
    const Route* carrier(const Route& r) const noexcept { for (const auto& o : routes) if (r.isOn(o)) return &o; return nullptr; }
    // Moves another modulator's field. False if it can't, or does already.
    bool join(int slot, bool second, int into, Field field) {
        const auto* m = at(into);
        if (!at(slot) || !m || slot == into || !hasField(m->type, field)) return false;
        Route r;
        r.slot = slot; r.second = second; r.into = into; r.field = field;
        std::tie(r.from, r.to) = firstRange(into, field);
        return add(r);
    }
    // Moves how much of a route gets through: none of it at 0%, all at 100%.
    bool ride(int slot, bool second, const Route& on) {
        if (!at(slot) || slot == on.slot || on.rides()) return false;
        Route r = on;
        r.slot = slot; r.second = second; r.through = on.slot; r.throughSecond = on.second; r.scales = false;
        r.from = 0; r.to = 1; r.curve = 0;
        return add(r);
    }
    bool add(const Route& r) {
        if (std::any_of(routes.begin(), routes.end(), [&r](const auto& o) { return o.sameEnds(r); })) return false;
        routes.push_back(r);
        return true;
    }
    std::pair<double, double> firstRange(int into, Field field) const noexcept {
        const double rest = restOf(into, field);
        return { rest, field == Field::rate ? .75 : field == Field::depth ? (rest > .5 ? 0.0 : 1.0) : rest <= .5 ? rest + .5 : rest - .5 };
    }
    // Whether anything else adds to the same place, for this one to scale.
    bool hasOthers(const Route& r) const noexcept { return std::any_of(routes.begin(), routes.end(), [&r](const auto& o) { return !o.scales && o.sameTarget(r) && !o.sameEnds(r); }); }

    // Where a field sits when nothing moves it. 0.5 is the set rate; an end is 16 times slower or faster.
    double restOf(int slot, Field field) const noexcept {
        const auto* m = at(slot);
        return !m || field == Field::rate ? .5 : field == Field::depth ? m->depth : m->phase;
    }
};
inline double rateFactor(double v) noexcept { return std::exp2((v - .5) * 8); }

struct Hub {
    std::vector<Target> targets;
    std::vector<Scene> scenes { Scene {} }; // in number order, never empty
    double morph = 0;       // quarter notes to glide from one scene to the next
    bool scenesFromMidi = true;
    bool operator==(const Hub&) const = default;

    const Scene* scene(int number) const noexcept { for (const auto& s : scenes) if (s.number == number) return &s; return nullptr; }
    Scene* scene(int number) noexcept { return const_cast<Scene*>(std::as_const(*this).scene(number)); }
    const Target* target(int output) const noexcept { for (const auto& t : targets) if (t.output == output) return &t; return nullptr; }
    int freeOutput() const noexcept { for (int n = 0; n < maxTargets; ++n) if (!target(n)) return n; return -1; }
    // The scene at or nearest to a number that may not exist.
    int nearest(double number) const noexcept {
        return std::min_element(scenes.begin(), scenes.end(), [number](const auto& a, const auto& b) { return std::abs(a.number - number) < std::abs(b.number - number); })->number;
    }
    // A copy of one scene in the first free number. -1 if there is no room.
    int copyScene(int from) {
        const auto* source = scene(from);
        int number = 0;
        for (const auto& s : scenes) if (s.number == number) ++number;
        if (!source || number == maxScenes) return -1;
        auto copy = *source;
        copy.number = number;
        if (!copy.name.empty()) copy.name += " copy";
        scenes.insert(scenes.begin() + number, std::move(copy));
        return number;
    }
    bool removeScene(int number) {
        if (scenes.size() < 2) return false;
        std::erase_if(scenes, [number](const auto& s) { return s.number == number; });
        tidy();
        return true;
    }
    // Drops the targets that no scene moves any more.
    void tidy() {
        for (auto& s : scenes) s.tidy();
        std::erase_if(targets, [this](const auto& t) {
            for (const auto& s : scenes) for (const auto& r : s.routes) if (r.output == t.output) return false;
            return true;
        });
    }
    // How much of each scene plays at a position from 1 to 16. Between two scenes it's some of both.
    using Mix = std::array<float, maxScenes>;
    Mix mixAt(double position) const noexcept {
        Mix mix {};
        int below = -1, above = -1;
        for (const auto& s : scenes) { if (s.number + 1 <= position + 1e-4) below = s.number; else if (above < 0) above = s.number; }
        if (below < 0 || above < 0) { mix[std::size_t(std::max({ below, above, 0 }))] = 1; return mix; }
        const double share = std::clamp((position - (below + 1)) / (above - below), 0.0, 1.0);
        mix[std::size_t(below)] = float(1 - share); mix[std::size_t(above)] = float(share);
        return mix;
    }
};
}
