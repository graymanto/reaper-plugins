#pragma once
#include "Eq.h"

// Runs the bands. Every band hears either the sound as it arrives, or another track, and shapes the sound after
// the look-ahead delay.
namespace eq {
class Engine {
public:
    void prepare(double sampleRate) {
        rate = sampleRate > 0 ? sampleRate : 44100;
        delay[0].assign(size_t(rate * .05) + 2, 0.f); delay[1] = delay[0];
        fade = 1 / (.01 * rate); ease = 1 - std::exp(-1 / (.008 * rate));
        reset();
    }
    void reset() noexcept {
        for (auto& r : runs) { r = {}; }
        for (auto& d : delay) std::fill(d.begin(), d.end(), 0.f);
        at = 0; wet = on ? 1 : 0; loud = output; fresh = true;
    }
    void set(const Bands& next, bool isOn, double outputDb, int lookAhead) noexcept {
        bands = next; on = isOn; output = std::pow(10, outputDb / 20); wait = std::clamp(lookAhead, 0, int(delay[0].size()) - 1);
        for (size_t n = 0; n < runs.size(); ++n) aim(runs[n], bands[n]);
        if (fresh) { wet = on ? 1 : 0; loud = output; for (size_t n = 0; n < runs.size(); ++n) { runs[n].mix = bands[n].on ? 1 : 0; settle(runs[n], 1); } fresh = false; }
    }
    // The band whose own ears are sent to the output, or -1
    void listen(int band) noexcept { listening = band; }

    struct Sides { std::array<const float*, maxInputs> left {}, right {}; };
    void process(float* left, float* right, const Sides& sides, int samples) noexcept {
        for (int i = 0; i < samples; ++i) {
            for (auto& r : runs) settle(r, ease);
            loud += (output - loud) * ease;
            const double inL = clean(left[i]), inR = clean(right[i]);
            for (size_t n = 0; n < runs.size(); ++n) {
                auto& r = runs[n];
                if (!awake(r)) continue;
                double l = inL, rr = inR;
                if (r.band.source > 0) { const auto s = size_t(r.band.source - 1); l = sides.left[s] ? clean(sides.left[s][i]) : 0; rr = sides.right[s] ? clean(sides.right[s][i]) : 0; }
                hear(r, l, rr);
            }
            delay[0][size_t(at)] = float(inL); delay[1][size_t(at)] = float(inR);
            const int size = int(delay[0].size()), from = (at - wait + size) % size;
            at = at + 1 == size ? 0 : at + 1;
            const double dryL = delay[0][size_t(from)], dryR = delay[1][size_t(from)];
            double l = dryL, rr = dryR;
            for (size_t n = 0; n < runs.size(); ++n) shape(runs[n], bands[n], l, rr);
            wet = std::clamp(wet + (on ? fade : -fade), 0.0, 1.0);
            l = dryL + (l * loud - dryL) * wet; rr = dryR + (rr * loud - dryR) * wet;
            if (listening >= 0 && listening < maxBands) { l = runs[size_t(listening)].heard[0]; rr = runs[size_t(listening)].heard[1]; }
            left[i] = float(l); right[i] = float(rr);
        }
        for (auto& r : runs) for (auto& s : r.states) for (auto& v : s) if (!std::isfinite(v[0]) || !std::isfinite(v[1])) v = {};
    }
    double level(int band) const noexcept { return toDb(runs[size_t(band)].envelope); } // what it hears, in dB
    double moved(int band) const noexcept { return bands[size_t(band)].on ? runs[size_t(band)].moved : 0; }

private:
    using State = std::array<double, 2>;
    struct Run {
        Band band;                              // what it does now. The type only changes while it's faded out
        double freq = 3, gain = 0, q = 0;       // on the way to the band's own: log10 Hz, dB, log10
        double g = .1, plain = 1, moved = 0, shaped = 1e9, mix = 0;
        std::array<Shape, mostStages> shapes;
        std::array<std::array<State, 2>, mostStages> states {};
        Shape ear; std::array<State, 2> earState {};
        std::array<double, 2> heard {};
        std::array<double, 5> recent {};
        double envelope = 0, rise = 1, fall = 1, bar = 0;
        int slot = 0, inSlot = 0, slotSize = 1;
    };
    static double clean(float v) noexcept { return std::isfinite(v) ? double(v) : 0; }
    bool awake(const Run& r) const noexcept { return r.mix > 0 || r.band.on || (listening >= 0 && &r == &runs[size_t(std::min(listening, maxBands - 1))]); }

    void aim(Run& r, const Band& next) noexcept {
        // A different kind of filter would click, so the old one fades out first.
        const bool same = next.type == r.band.type && next.slope == r.band.slope;
        const auto was = r.band;
        if (!same && r.mix > 0) { r.band = next; r.band.type = was.type; r.band.slope = was.slope; r.band.on = false; }
        else { r.band = next; if (!same) r.shaped = 1e9; }
        const auto share = [this](double ms) { return ms <= 0 ? 1.0 : 1 - std::exp(-2.302585 / (ms * .001 * rate)); };
        if (fresh || was.attack != next.attack) r.rise = share(next.attack);
        if (fresh || was.release != next.release) r.fall = share(next.release);
        // Below this there is nothing to work out
        r.bar = std::pow(10, (next.threshold - (next.below ? -knee / 2 : knee / 2)) / 20);
    }
    void settle(Run& r, double share) noexcept {
        const auto towards = [&](double& v, double to) { if (v == to) return false; v = std::abs(to - v) < 1e-5 ? to : v + (to - v) * share; return true; };
        const bool f = towards(r.freq, std::log10(r.band.freq)), q = towards(r.q, std::log10(r.band.q)), d = towards(r.gain, r.band.gain);
        if (f || r.shaped > 1e8) r.g = warp(std::pow(10, r.freq), rate);
        if (f || q || r.shaped > 1e8) { r.plain = std::pow(10, r.q); tuneEar(r); }
        if (f || q || d) r.shaped = 1e9;
    }
    void tuneEar(Run& r) noexcept {
        const auto type = r.band.type;
        r.ear = shapeOf(type == Type::lowShelf ? Type::highCut : type == Type::highShelf ? Type::lowCut : Type::bell, r.g, r.band.cuts() || type != Type::bell ? .7071 : std::clamp(r.plain, .3, 12.0), 0);
        if (type == Type::bell) { r.ear.m0 = 0; r.ear.m1 = r.ear.k; r.ear.m2 = 0; } // a band-pass
        if (r.band.cuts()) { r.ear.m0 = 1; r.ear.m1 = r.ear.m2 = 0; }
        // The peak is held for half a wave, so the level doesn't dip between the waves of a low note.
        r.slotSize = std::max(1, int(rate * std::clamp(.6 / std::pow(10, r.freq), .001, .016) / 4));
    }
    static double run(const Shape& s, State& v, double x) noexcept {
        const double v3 = x - v[1], v1 = s.a1 * v[0] + s.a2 * v3, v2 = v[1] + s.a2 * v[0] + s.a3 * v3;
        v[0] = 2 * v1 - v[0]; v[1] = 2 * v2 - v[1];
        return s.m0 * x + s.m1 * v1 + s.m2 * v2;
    }
    void hear(Run& r, double l, double rr) noexcept {
        const double a = run(r.ear, r.earState[0], l), b = run(r.ear, r.earState[1], rr);
        if (!r.band.wide) { l = a; rr = b; }
        r.heard = { l, rr };
        const double peak = std::max(std::abs(l), std::abs(rr));
        if (++r.inSlot >= (r.band.wide ? std::max(1, int(rate * .004)) : r.slotSize)) { r.inSlot = 0; r.slot = (r.slot + 1) % int(r.recent.size()); r.recent[size_t(r.slot)] = 0; }
        r.recent[size_t(r.slot)] = std::max(r.recent[size_t(r.slot)], peak);
        const double target = *std::max_element(r.recent.begin(), r.recent.end());
        r.envelope += (target - r.envelope) * (target > r.envelope ? r.rise : r.fall);
        if (r.envelope < 1e-9) r.envelope = 0;
        r.moved = !r.band.moves() || (r.band.below ? r.envelope >= r.bar : r.envelope <= r.bar) ? 0 : movement(r.band, toDb(r.envelope));
    }
    void shape(Run& r, const Band& wanted, double& l, double& rr) noexcept {
        if (r.mix <= 0) {
            if (!wanted.on) return;
            r.band = wanted; r.shaped = 1e9; settle(r, 1); r.states = {};
        }
        r.mix = std::clamp(r.mix + (r.band.on ? fade : -fade), 0.0, 1.0);
        const int stages = r.band.cuts() ? stagesOf(r.band.slope) : 1;
        const double db = r.gain + r.moved;
        if (std::abs(db - r.shaped) > 1e-3) {
            r.shaped = db;
            for (int n = 0; n < stages; ++n) r.shapes[size_t(n)] = shapeOf(r.band.type, r.g, r.band.cuts() ? stageQ(r.band.slope, n) : r.plain, r.band.cuts() ? 0 : db);
        }
        double a = l, b = rr;
        for (size_t n = 0; n < size_t(stages); ++n) { a = run(r.shapes[n], r.states[n][0], a); b = run(r.shapes[n], r.states[n][1], b); }
        l += (a - l) * r.mix; rr += (b - rr) * r.mix;
    }

    Bands bands {};
    std::array<Run, maxBands> runs;
    std::array<std::vector<float>, 2> delay;
    double rate = 44100, fade = .01, ease = .1, wet = 1, output = 1, loud = 1;
    int at = 0, wait = 0, listening = -1;
    bool on = true, fresh = true;
};
}
