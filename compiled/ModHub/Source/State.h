#pragma once
#include "../Core/Hub.h"
#include <juce_core/juce_core.h>
#include <locale>
#include <sstream>

// Saves a hub as XML and reads it back. Anything damaged falls back to something that works.
namespace state {
using juce::String;
using juce::XmlElement;
// JUCE rounds the last digit of a number. These give back exactly what was saved, so a saved copy can be compared with what's there.
inline String exact(double v) { std::ostringstream s; s.imbue(std::locale::classic()); s.precision(17); s << v; return s.str(); }
inline double parse(const String& words, double other = 0) { std::istringstream s(words.toStdString()); s.imbue(std::locale::classic()); double v = 0; return s >> v ? v : other; }
inline double real(const XmlElement& e, const char* key, double other = 0) { return e.hasAttribute(key) ? parse(e.getStringAttribute(key), other) : other; }
inline double number(const XmlElement& e, const char* key, double low, double high, double other) { const double v = real(e, key, other); return std::isfinite(v) ? juce::jlimit(low, high, v) : other; }
inline std::string text(const XmlElement& e, const char* key) { return e.getStringAttribute(key).toStdString(); }
inline String utf(const std::string& s) { return String::fromUTF8(s.c_str()); }

inline void write(XmlElement& e, const hub::Modulator& m) {
    e.setAttribute("slot", m.slot); e.setAttribute("type", hub::typeNames[int(m.type)]); e.setAttribute("name", utf(m.name)); e.setAttribute("on", m.on);
    e.setAttribute("depth", exact(m.depth)); e.setAttribute("smooth", exact(m.smooth));
    e.setAttribute("sync", m.sync); e.setAttribute("beats", exact(m.beats)); e.setAttribute("hz", exact(m.hz)); e.setAttribute("phase", exact(m.phase)); e.setAttribute("fromNotes", m.fromNotes); e.setAttribute("once", m.once);
    e.setAttribute("steps", m.steps); e.setAttribute("glide", exact(m.glide)); e.setAttribute("seed", m.seed);
    String levels; for (double v : m.levels) levels << (levels.isEmpty() ? "" : " ") << exact(v);
    e.setAttribute("levels", levels);
    e.setAttribute("attack", exact(m.attack)); e.setAttribute("decay", exact(m.decay)); e.setAttribute("sustain", exact(m.sustain)); e.setAttribute("release", exact(m.release)); e.setAttribute("byVelocity", exact(m.byVelocity));
    e.setAttribute("fromSound", m.fromSound); e.setAttribute("threshold", exact(m.threshold)); e.setAttribute("sidechain", m.sidechain);
    e.setAttribute("rms", m.follow.rms); e.setAttribute("lowCut", exact(m.follow.lowCut)); e.setAttribute("highCut", exact(m.follow.highCut)); e.setAttribute("followAttack", exact(m.follow.attack)); e.setAttribute("hold", exact(m.follow.hold));
    e.setAttribute("followRelease", exact(m.follow.release)); e.setAttribute("floor", exact(m.follow.floor)); e.setAttribute("ceiling", exact(m.follow.ceiling));
    e.setAttribute("channel", m.channel); e.setAttribute("number", m.number); e.setAttribute("low", m.low); e.setAttribute("high", m.high);
    e.setAttribute("gated", m.gated);
    String gate; for (const auto& b : m.gate.all()) gate << (gate.isEmpty() ? "" : " ") << b.start << "-" << b.end;
    e.setAttribute("gate", gate);
    if (const int wave = hub::waveOf(m.points); wave >= 0) e.setAttribute("wave", hub::waves()[size_t(wave)].name);
    else for (const auto& p : m.points) {
        auto* q = e.createNewChildElement("Point");
        q->setAttribute("x", exact(p.x)); q->setAttribute("y", exact(p.y)); q->setAttribute("shape", int(p.shape)); q->setAttribute("tension", exact(p.tension));
        if (p.shape == cs::Shape::bezier) { q->setAttribute("x1", exact(p.handle1X)); q->setAttribute("y1", exact(p.handle1Y)); q->setAttribute("x2", exact(p.handle2X)); q->setAttribute("y2", exact(p.handle2Y)); }
    }
}
inline bool read(const XmlElement& e, hub::Modulator& m) {
    m.slot = e.getIntAttribute("slot", -1);
    const auto type = juce::StringArray(hub::typeNames, hub::typeCount).indexOf(e.getStringAttribute("type"));
    if (type < 0 || !juce::isPositiveAndBelow(m.slot, hub::maxModulators)) return false;
    m.type = hub::Type(type); m.name = text(e, "name"); m.on = e.getBoolAttribute("on", true);
    m.depth = number(e, "depth", 0, 1, 1); m.smooth = number(e, "smooth", 0, 5000, 0);
    m.sync = e.getBoolAttribute("sync", true); m.beats = number(e, "beats", 1. / 64, 1024, 4); m.hz = number(e, "hz", .001, 100, 1); m.phase = number(e, "phase", 0, 1, 0);
    m.fromNotes = e.getBoolAttribute("fromNotes"); m.once = e.getBoolAttribute("once"); m.steps = e.getBoolAttribute("steps"); m.glide = number(e, "glide", 0, 1, 0); m.seed = e.getIntAttribute("seed", 1);
    std::vector<double> levels;
    for (const auto& w : juce::StringArray::fromTokens(e.getStringAttribute("levels"), " ", "")) if (const double v = parse(w); std::isfinite(v) && int(levels.size()) < hub::maxSteps) levels.push_back(juce::jlimit(0.0, 1.0, v));
    if (!levels.empty()) m.levels = levels;
    m.attack = number(e, "attack", 0, 60000, 5); m.decay = number(e, "decay", 0, 60000, 200); m.sustain = number(e, "sustain", 0, 1, .5); m.release = number(e, "release", 0, 60000, 300); m.byVelocity = number(e, "byVelocity", 0, 1, 0);
    m.fromSound = e.getBoolAttribute("fromSound"); m.threshold = number(e, "threshold", -72, 0, -24); m.sidechain = e.getBoolAttribute("sidechain");
    m.follow = { e.getBoolAttribute("rms"), number(e, "lowCut", 20, 20000, 20), number(e, "highCut", 20, 20000, 20000), number(e, "followAttack", 0, 5000, 5), number(e, "hold", 0, 5000, 0), number(e, "followRelease", 1, 20000, 200),
                 number(e, "floor", -72, -3, -40), number(e, "ceiling", -69, 0, -6) };
    m.channel = juce::jlimit(0, 16, e.getIntAttribute("channel")); m.number = juce::jlimit(0, 127, e.getIntAttribute("number", 1)); m.low = juce::jlimit(0, 126, e.getIntAttribute("low", 36)); m.high = juce::jlimit(m.low + 1, 127, e.getIntAttribute("high", 96));
    m.gated = e.getBoolAttribute("gated");
    std::vector<seq::Block> blocks;
    for (const auto& w : juce::StringArray::fromTokens(e.getStringAttribute("gate"), " ", "")) blocks.push_back({ w.upToFirstOccurrenceOf("-", false, false).getLargeIntValue(), w.fromFirstOccurrenceOf("-", false, false).getLargeIntValue() });
    m.gate = seq::Blocks::fromUntrusted(blocks, seq::Tick(1) << 40);
    hub::Points points;
    for (auto* q : e.getChildWithTagNameIterator("Point")) {
        cs::Point p;
        p.x = real(*q, "x", -1); p.y = real(*q, "y", -1); p.shape = cs::Shape(q->getIntAttribute("shape")); p.tension = real(*q, "tension");
        p.handle1Y = p.handle2Y = juce::jlimit(0.0, 1.0, p.y);
        if (p.shape == cs::Shape::bezier) { p.handle1X = real(*q, "x1", 1. / 3); p.handle1Y = real(*q, "y1", p.y); p.handle2X = real(*q, "x2", 2. / 3); p.handle2Y = real(*q, "y2", p.y); }
        points.push_back(p);
    }
    if (hub::isValid(points)) m.points = points;
    else for (const auto& w : hub::waves()) if (e.getStringAttribute("wave") == w.name) m.points = w.points;
    return true;
}

inline std::unique_ptr<XmlElement> save(const hub::Hub& h) {
    auto root = std::make_unique<XmlElement>("ModHub");
    root->setAttribute("version", 2); root->setAttribute("morph", exact(h.morph)); root->setAttribute("scenesFromMidi", h.scenesFromMidi);
    for (const auto& t : h.targets) {
        auto* e = root->createNewChildElement("Target");
        e->setAttribute("output", t.output); e->setAttribute("guid", utf(t.guid)); e->setAttribute("fx", utf(t.fx)); e->setAttribute("name", utf(t.name)); e->setAttribute("param", t.param); e->setAttribute("rest", exact(t.rest));
    }
    for (const auto& s : h.scenes) {
        auto* e = root->createNewChildElement("Scene");
        e->setAttribute("number", s.number); e->setAttribute("name", utf(s.name)); e->setAttribute("length", String(s.length)); e->setAttribute("grid", String(s.grid)); e->setAttribute("numerator", s.numerator); e->setAttribute("denominator", s.denominator); e->setAttribute("gateFade", exact(s.gateFade));
        for (const auto& m : s.modulators) write(*e->createNewChildElement("Modulator"), m);
        for (const auto& r : s.routes) {
            auto* x = e->createNewChildElement("Route");
            x->setAttribute("slot", r.slot); if (r.second) x->setAttribute("second", true);
            if (r.output >= 0) x->setAttribute("output", r.output); else { x->setAttribute("into", r.into); x->setAttribute("field", hub::fieldNames[int(r.field)]); }
            if (r.rides()) { x->setAttribute("through", r.through); if (r.throughSecond) x->setAttribute("throughSecond", true); }
            if (r.scales) x->setAttribute("scales", true);
            x->setAttribute("from", exact(r.from)); x->setAttribute("to", exact(r.to)); x->setAttribute("curve", exact(r.curve));
        }
    }
    return root;
}
inline std::optional<hub::Hub> load(const XmlElement& root) {
    if (!root.hasTagName("ModHub")) return {};
    hub::Hub h;
    h.morph = number(root, "morph", 0, 64, 0); h.scenesFromMidi = root.getBoolAttribute("scenesFromMidi", true);
    for (auto* e : root.getChildWithTagNameIterator("Target")) {
        const int output = e->getIntAttribute("output", -1);
        if (juce::isPositiveAndBelow(output, hub::maxTargets) && !h.target(output)) h.targets.push_back({ output, text(*e, "guid"), text(*e, "fx"), text(*e, "name"), e->getIntAttribute("param", -1), number(*e, "rest", 0, 1, 0) });
    }
    std::vector<hub::Scene> scenes;
    for (auto* e : root.getChildWithTagNameIterator("Scene")) {
        hub::Scene s;
        s.number = e->getIntAttribute("number", -1); s.name = text(*e, "name");
        if (!juce::isPositiveAndBelow(s.number, hub::maxScenes) || (!scenes.empty() && scenes.back().number >= s.number)) continue;
        s.numerator = juce::jlimit(1, 64, e->getIntAttribute("numerator", 4)); s.denominator = juce::jlimit(1, 64, e->getIntAttribute("denominator", 4)); s.gateFade = number(*e, "gateFade", 0, 2000, 10);
        s.length = juce::jlimit<seq::Tick>(1, seq::ticksPerQuarter * 1024, e->getStringAttribute("length", String(s.length)).getLargeIntValue()); s.grid = juce::jlimit<seq::Tick>(1, seq::ticksPerQuarter * 64, e->getStringAttribute("grid", String(s.grid)).getLargeIntValue());
        for (auto* x : e->getChildWithTagNameIterator("Modulator")) { hub::Modulator m; if (read(*x, m) && (s.modulators.empty() || s.modulators.back().slot < m.slot)) s.modulators.push_back(std::move(m)); }
        for (auto* x : e->getChildWithTagNameIterator("Route")) {
            hub::Route r;
            r.slot = x->getIntAttribute("slot", -1); r.second = x->getBoolAttribute("second"); r.output = x->getIntAttribute("output", -1); r.into = r.output >= 0 ? 0 : x->getIntAttribute("into", -1);
            r.field = hub::Field(juce::jmax(0, juce::StringArray(hub::fieldNames, hub::fieldCount).indexOf(x->getStringAttribute("field"))));
            r.from = number(*x, "from", 0, 1, 0); r.to = number(*x, "to", 0, 1, 1); r.curve = number(*x, "curve", -1, 1, 0);
            r.through = x->getIntAttribute("through", -1); r.throughSecond = x->getBoolAttribute("throughSecond"); r.scales = x->getBoolAttribute("scales");
            if (r.through < -1 || r.through >= hub::maxModulators || r.through == r.slot) continue;
            if (s.at(r.slot) && (r.output >= 0 ? h.target(r.output) != nullptr : s.at(r.into) != nullptr) && std::none_of(s.routes.begin(), s.routes.end(), [&](const auto& o) { return o.sameEnds(r); })) s.routes.push_back(r);
        }
        scenes.push_back(std::move(s));
    }
    if (!scenes.empty()) h.scenes = std::move(scenes);
    h.tidy();
    return h;
}
}
