#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// What a band is, and the shape it gives the sound. Nothing here depends on JUCE or REAPER.
namespace eq {
constexpr int maxBands = 8, maxInputs = 4; // other tracks it can hear at once
constexpr double silence = -100;           // dB, the lowest level told apart
constexpr double lowest = 20, highest = 20000, mostGain = 24, knee = 6;
constexpr double pi = 3.14159265358979323846;

enum class Type { bell, lowShelf, highShelf, lowCut, highCut };
struct Band {
    bool on = false;
    Type type = Type::bell;
    double freq = 1000, gain = 0, q = 1;    // Hz, dB
    int slope = 1;                          // of a cut: 12, 24 or 48 dB per octave
    double range = 0;                       // dB, how far the gain moves. Below 0 it goes down
    double threshold = -30, ratio = 4, attack = 10, release = 120;
    bool below = false;                     // moves when it's quieter than the threshold, not louder
    int source = 0;                         // 0 is this track, then the sidechain inputs
    bool wide = false;                      // hears everything, not just its own range
    bool cuts() const noexcept { return type == Type::lowCut || type == Type::highCut; }
    bool moves() const noexcept { return !cuts() && range != 0; }
    bool operator==(const Band&) const = default;
};
using Bands = std::array<Band, maxBands>;

inline double toDb(double gain) noexcept { return gain > 1e-5 ? 20 * std::log10(gain) : silence; }

// How far the gain moves at a level, in dB
inline double movement(const Band& b, double level) noexcept {
    const double over = b.below ? b.threshold - level : level - b.threshold;
    if (!b.moves() || over <= -knee / 2) return 0;
    const double bent = over >= knee / 2 ? over : (over + knee / 2) * (over + knee / 2) / (2 * knee);
    return std::copysign(std::min(bent * (1 - 1 / std::max(1.0, b.ratio)), std::abs(b.range)), b.range);
}

// A state variable filter, which stays smooth while its settings move.
struct Shape {
    double g = 0, k = 1, m0 = 1, m1 = 0, m2 = 0, a1 = 1, a2 = 0, a3 = 0;
    void finish() noexcept { a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
};
inline double warp(double hz, double rate) noexcept { return std::tan(pi * std::clamp(hz / rate, 1e-5, .49)); }
inline Shape shapeOf(Type type, double g, double q, double db) noexcept { // g comes from warp()
    Shape s; s.g = g; s.k = 1 / q;
    const double a = std::exp(db * .05756462732485115); // the square root of the gain
    switch (type) {
        case Type::bell: s.k = 1 / (q * a); s.m1 = s.k * (a * a - 1); break;
        case Type::lowShelf: s.g = g / std::sqrt(a); s.m1 = s.k * (a - 1); s.m2 = a * a - 1; break;
        case Type::highShelf: s.g = g * std::sqrt(a); s.m0 = a * a; s.m1 = s.k * (1 - a) * a; s.m2 = 1 - a * a; break;
        case Type::lowCut: s.m1 = -s.k; s.m2 = -1; break;
        case Type::highCut: s.m0 = 0; s.m2 = 1; break;
    }
    s.finish();
    return s;
}
inline double gainAt(const Shape& s, double warped) noexcept { // the size of the response at warp(hz)
    const double x = warped / s.g, re = 1 - x * x, im = s.k * x, size = re * re + im * im;
    const double top = s.m0 + (s.m2 * re + s.m1 * x * im) / size, side = (s.m1 * x * re - s.m2 * im) / size;
    return std::sqrt(top * top + side * side);
}
// The stages of a cut, each a Butterworth part
constexpr int mostStages = 4;
inline int stagesOf(int slope) noexcept { return slope <= 0 ? 1 : slope == 1 ? 2 : 4; }
inline double stageQ(int slope, int stage) noexcept {
    constexpr double q[3][mostStages] { { .70710678, 0, 0, 0 }, { .54119610, 1.30656296, 0, 0 }, { .50979558, .60134489, .89997622, 2.56291545 } };
    return q[std::clamp(slope, 0, 2)][stage];
}
// What a band does at a frequency, in dB. moved is how far its gain has moved.
inline double responseAt(const Band& b, double hz, double rate, double moved = 0) noexcept {
    const double w = warp(hz, rate), g = warp(b.freq, rate);
    if (!b.cuts()) return 20 * std::log10(std::max(1e-9, gainAt(shapeOf(b.type, g, b.q, b.gain + moved), w)));
    double all = 1;
    for (int n = 0; n < stagesOf(b.slope); ++n) all *= gainAt(shapeOf(b.type, g, stageQ(b.slope, n), 0), w);
    return 20 * std::log10(std::max(1e-9, all));
}
}
