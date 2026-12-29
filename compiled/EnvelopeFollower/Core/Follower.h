#pragma once
#include "../../Shared/Range.h"
#include <array>
#include <string>
#include <vector>

// Turns sound into a value from 0 to 1. Nothing here depends on JUCE or REAPER.
namespace env {
constexpr double silence = -100; // dB, the lowest level told apart
constexpr int maxTargets = 16;   // one plugin output parameter each
constexpr double leastRange = 3; // dB between the floor and the ceiling

struct Settings {
    bool rms = false;
    double lowCut = 20, highCut = 20000;           // Hz. At these ends a filter is off
    double attack = 5, hold = 0, release = 200;    // ms: to 90% of a rise, before falling, and to fall 20 dB
    double floor = -40, ceiling = -6;              // dB, where the value is 0 and 1
    bool operator==(const Settings&) const = default;
};

inline double toDb(double gain) noexcept { return gain > 1e-5 ? 20 * std::log10(gain) : silence; }
inline double toValue(double db, double floor, double ceiling) noexcept { return std::clamp((db - floor) / std::max(leastRange, ceiling - floor), 0.0, 1.0); }

// A second-order Butterworth filter, low-pass or high-pass.
class Filter {
public:
    void set(bool isHigh, double hz, double rate) noexcept {
        high = isHigh;
        const double g = std::tan(3.14159265358979323846 * std::clamp(hz / rate, 1e-5, .49)), k = 1.4142135623730951;
        a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; damp = k;
    }
    void reset() noexcept { s1 = s2 = 0; }
    double operator()(double x) noexcept {
        const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
        return high ? x - damp * v1 - v2 : v2;
    }
private:
    bool high = false;
    double a1 = 1, a2 = 0, a3 = 0, damp = 0, s1 = 0, s2 = 0;
};

class Follower {
public:
    void prepare(double sampleRate) noexcept { rate = sampleRate > 0 ? sampleRate : 44100; ready = false; reset(); }
    void reset() noexcept {
        for (auto& f : filters) f.reset();
        recent.fill(0); square = level = 0; slot = inSlot = 0; holding = 0;
    }
    void set(const Settings& next) noexcept {
        if (ready && next == s) return;
        const bool cutLow = next.lowCut > 20.5, cutHigh = next.highCut < 19900 && next.highCut < rate * .49;
        // A filter that was off holds an old state.
        if (cutLow != low) for (int c = 0; c < 2; ++c) filters[size_t(c)].reset();
        if (cutHigh != high) for (int c = 2; c < 4; ++c) filters[size_t(c)].reset();
        s = next; low = cutLow; high = cutHigh; ready = true;
        for (int c = 0; c < 2; ++c) { filters[size_t(c)].set(true, s.lowCut, rate); filters[size_t(c + 2)].set(false, s.highCut, rate); }
        const auto share = [this](double ms) { return ms <= 0 ? 1.0 : 1 - std::exp(-2.302585 / (ms * .001 * rate)); };
        rise = share(s.attack); fall = share(s.release); average = 1 - std::exp(-1 / (.02 * rate));
        slotSize = std::max(1, int(rate * .004)); holdSize = int(s.hold * .001 * rate);
    }
    // Takes one sample of each channel. Read envelope() and heard() afterwards.
    void tick(double left, double right) noexcept {
        if (low) { left = filters[0](left); right = filters[1](right); }
        if (high) { left = filters[2](left); right = filters[3](right); }
        const double peak = std::max(std::abs(left), std::abs(right));
        now = std::isfinite(peak) ? peak : 0;
        if (!std::isfinite(peak)) for (auto& f : filters) f.reset();
        double target;
        if (s.rms) {
            square += (now * now - square) * average;
            target = std::sqrt(square);
        } else {
            // The highest of the last 16 ms, so the level doesn't dip between the waves of a low note.
            if (++inSlot >= slotSize) { inSlot = 0; slot = (slot + 1) % int(recent.size()); recent[size_t(slot)] = 0; }
            recent[size_t(slot)] = std::max(recent[size_t(slot)], now);
            target = *std::max_element(recent.begin(), recent.end());
        }
        if (target >= level) { level += (target - level) * rise; holding = holdSize; }
        else if (holding > 0) --holding;
        else level += (target - level) * fall;
        if (level < 1e-9) level = 0;
    }
    double envelope() const noexcept { return level; }          // gain
    double heard() const noexcept { return now; }               // this sample, after the filters
    double value() const noexcept { return toValue(toDb(level), s.floor, s.ceiling); }
private:
    Settings s;
    std::array<Filter, 4> filters;
    std::array<double, 5> recent {};
    double rate = 44100, rise = 1, fall = 1, average = 1, square = 0, level = 0, now = 0;
    int slot = 0, inSlot = 0, slotSize = 1, holdSize = 0, holding = 0;
    bool low = false, high = false, ready = false;
};

// A floor and ceiling that suit what was heard, from recent envelope levels in dB.
inline bool fitRange(std::vector<double> levels, double& floor, double& ceiling) {
    std::erase_if(levels, [](double v) { return v <= -72; });
    if (levels.size() < 30) return false;
    std::sort(levels.begin(), levels.end());
    const auto at = [&](double share) { return levels[size_t(share * double(levels.size() - 1))]; };
    double low = std::floor(at(.05)), top = std::ceil(at(.98));
    if (top - low < 6) low = top - 6;
    floor = std::clamp(low, -72.0, -leastRange); ceiling = std::clamp(top, floor + leastRange, 0.0);
    return true;
}

struct Target {
    int output = 0;                 // which plugin output drives it; fixed for the target's life
    std::string guid, fx, name;     // the effect's id, and what both are called
    int param = -1;
    double from = 0, to = 1, curve = 0; // normalized. from may be the larger
    bool operator==(const Target&) const = default;
};
using Targets = std::vector<Target>;

inline int freeOutput(const Targets& all) {
    for (int n = 0; n < maxTargets; ++n) if (std::none_of(all.begin(), all.end(), [n](const auto& t) { return t.output == n; })) return n;
    return -1;
}
// Does the parameter set how loud something is, or how much it builds up? A gain can go to +150 dB, so sound must
// never turn one up unless asked to.
inline bool isLoud(std::string name, std::string shown) {
    const auto lower = [](std::string& s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); };
    lower(name); lower(shown);
    if (shown.size() > 2 && shown.find("db") != std::string::npos) return true;
    for (const char* word : { "db", "gain", "vol", "level", "output", "trim", "drive", "boost", "amp", "makeup", "make-up", "feedback", "fdbk", "reson", "wet", "mix" }) if (name.find(word) != std::string::npos) return true;
    return false;
}
// Silence leaves the parameter where it was. Sound moves it by a quarter of its range: up if there is room, but down if it's loud.
inline std::pair<double, double> firstRange(double value, bool loud) noexcept {
    const double v = std::clamp(value, 0.0, 1.0);
    return { v, loud ? std::max(0.0, v - .25) : v <= .75 ? v + .25 : v - .25 };
}
}
