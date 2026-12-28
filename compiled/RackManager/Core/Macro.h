#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

// Macros: one knob that moves several effect parameters, each over its own range and curve.
// All values are normalized, 0 to 1. Nothing here depends on JUCE or REAPER.
namespace rack {
constexpr int maxMacros = 8;
constexpr int maxTargets = 64; // shared by all macros; one plugin output parameter each

struct Target {
    int output = 0;            // which plugin output drives this parameter; fixed for the target's life
    std::string fxGuid, fxName, paramName;
    int param = -1;            // REAPER's parameter number within the effect
    double from = 0, to = 1;   // the parameter's value with the macro at 0 and at 1; from may be the larger
    double curve = 0;          // -1 to 1. Above 0 moves slowly at first, below 0 quickly at first
    bool attached = false;     // we own a REAPER link to the parameter
    bool operator==(const Target&) const = default;
};

struct Macro {
    std::string name;          // empty until the user names it or maps something
    std::vector<Target> targets;
    bool operator==(const Macro&) const = default;
};

inline double shape(double x, double curve) noexcept {
    x = std::clamp(x, 0.0, 1.0);
    const double k = std::clamp(curve, -1.0, 1.0) * 6.0;
    return std::abs(k) < 1e-6 ? x : std::expm1(k * x) / std::expm1(k);
}
inline double valueAt(double from, double to, double curve, double macro) noexcept {
    return std::clamp(from + (to - from) * shape(macro, curve), 0.0, 1.0);
}

// The widest range that leaves the parameter at its present value with the macro where it is,
// so mapping doesn't change the sound. Prefers a range that rises with the macro. A parameter at
// one end with the macro partway round only fits a sliver, so then it gets the full range and moves.
inline std::pair<double, double> fitRange(double value, double macro) noexcept {
    const double v = std::clamp(value, 0.0, 1.0), m = std::clamp(macro, 0.0, 1.0);
    const std::pair<double, double> up = v >= m ? std::pair { m < 1 ? (v - m) / (1 - m) : 0.0, 1.0 } : std::pair { 0.0, v / m };
    if (up.second - up.first >= 0.25) return up;
    const std::pair<double, double> down = v <= 1 - m ? std::pair { m < 1 ? v / (1 - m) : 1.0, 0.0 } : std::pair { 1.0, (v - 1 + m) / m };
    return down.first - down.second >= 0.25 ? down : std::pair { 0.0, 1.0 };
}
}
