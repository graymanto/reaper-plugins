#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

// How a source from 0 to 1 moves a parameter: a range, which may run backwards, and a curve.
// Shared by Rack Manager's macros, Envelope Follower and ModHub. Needs neither JUCE nor REAPER.
namespace range {
inline double shape(double x, double curve) noexcept { // curve is -1 to 1; above 0 moves slowly at first
    x = std::clamp(x, 0.0, 1.0);
    const double k = std::clamp(curve, -1.0, 1.0) * 6.0;
    return std::abs(k) < 1e-6 ? x : std::expm1(k * x) / std::expm1(k);
}
inline double valueAt(double from, double to, double curve, double source) noexcept {
    return std::clamp(from + (to - from) * shape(source, curve), 0.0, 1.0);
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
