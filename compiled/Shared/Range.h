#pragma once
#include <algorithm>
#include <cmath>

// How a source from 0 to 1 moves a parameter: a range, which may run backwards, and a curve.
// Shared by Rack Manager's macros and Envelope Follower. Needs neither JUCE nor REAPER.
namespace range {
inline double shape(double x, double curve) noexcept { // curve is -1 to 1; above 0 moves slowly at first
    x = std::clamp(x, 0.0, 1.0);
    const double k = std::clamp(curve, -1.0, 1.0) * 6.0;
    return std::abs(k) < 1e-6 ? x : std::expm1(k * x) / std::expm1(k);
}
inline double valueAt(double from, double to, double curve, double source) noexcept {
    return std::clamp(from + (to - from) * shape(source, curve), 0.0, 1.0);
}
}
