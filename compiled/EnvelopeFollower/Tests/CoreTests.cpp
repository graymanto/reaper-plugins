#include "../Core/Follower.h"
#include <iostream>
#include <random>
static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::cerr << "line " << __LINE__ << ": " #x "\n"; } } while (0)
using namespace env;
constexpr double pi = 3.14159265358979323846;
struct Range { double low = 1e9, high = -1e9; };
// Plays a sine and returns the lowest and highest envelope in dB during the last part.
static Range sine(Settings s, double hz, double gain, double seconds, double rate = 48000, double after = .5) {
    Follower f; f.prepare(rate); f.set(s); Range r;
    for (int i = 0; i < int(seconds * rate); ++i) {
        const double x = gain * std::sin(2 * pi * hz * i / rate); f.tick(x, x);
        if (i > seconds * rate * after) { r.low = std::min(r.low, toDb(f.envelope())); r.high = std::max(r.high, toDb(f.envelope())); }
    }
    return r;
}
int main() {
    for (double rate : { 44100., 48000., 96000. }) {
        for (double hz : { 45., 60., 110., 440., 3000. }) for (double gain : { 1., .1, .01 }) {
            const auto r = sine({}, hz, gain, 1, rate); CHECK(std::abs(r.high - toDb(gain)) < .3 && std::abs(r.low - toDb(gain)) < .3);
            Settings s; s.rms = true; const auto q = sine(s, hz, gain, 1, rate); CHECK(std::abs((q.low + q.high) / 2 - (toDb(gain) - 3.01)) < .5);
        }
        // Attack: 90% of the way at its time. Release: 20 dB down at its time, after the peak window. Hold waits first.
        for (double attack : { 1., 10., 100. }) for (double release : { 50., 300. }) for (double hold : { 0., 80. }) {
            Settings s; s.attack = attack; s.release = release; s.hold = hold; Follower f; f.prepare(rate); f.set(s);
            const auto run = [&](double ms, double x) { for (int i = 0; i < int(std::lround(ms * .001 * rate)); ++i) f.tick(x, -x); };
            run(attack, 1); CHECK(std::abs(f.envelope() - .9) < .01); run(1000, 1); CHECK(f.envelope() > .999);
            run(hold, 0); CHECK(f.envelope() > .999); run(release, 0); CHECK(std::abs(toDb(f.envelope()) + 20) < 20 * 21 / release + .2);
            run(release * 6, 0); CHECK(f.envelope() < 1e-4 || release > 299);
        }
        // Filters: what is outside is at least 20 dB down two octaves away, and what is inside is kept.
        Settings s; s.highCut = 150; CHECK(std::abs(sine(s, 40, 1, 1, rate).high) < .5 && sine(s, 600, 1, 1, rate).high < -20 && sine(s, 5000, 1, 1, rate).high < -50);
        s = {}; s.lowCut = 4000; CHECK(std::abs(sine(s, 13700, 1, 1, rate).high) < .5 && sine(s, 1000, 1, 1, rate).high < -20 && sine(s, 60, 1, 1, rate).high < -60);
    }
    // One channel is enough
    { Follower f; f.prepare(48000); f.set({}); for (int i = 0; i < 9000; ++i) f.tick(0, i % 2 ? .5 : -.5); CHECK(std::abs(f.envelope() - .5) < .01); }
    // The value
    CHECK(toValue(-40, -40, -6) == 0 && toValue(-6, -40, -6) == 1 && toValue(-23, -40, -6) == .5 && toValue(0, -40, -6) == 1 && toValue(silence, -40, -6) == 0);
    CHECK(toValue(-10, -10, -10) == 0 && toValue(-7, -10, -20) == 1);
    // Rubbish in, sense out, whatever the settings change to meanwhile
    std::mt19937 rng(4); std::uniform_real_distribution<double> u(0, 1);
    Follower f; f.prepare(48000); bool sane = true;
    for (int i = 0; i < 400000; ++i) {
        if (i % 500 == 0) { Settings s; s.rms = u(rng) < .5; s.lowCut = 20 * std::pow(1000, u(rng)); s.highCut = 20 * std::pow(1000, u(rng)); s.attack = 200 * u(rng); s.hold = 100 * u(rng); s.release = 10 + 900 * u(rng); s.floor = -72 * u(rng); s.ceiling = -72 * u(rng); f.set(s); }
        const double x = i % 9973 == 0 ? NAN : i % 7919 == 0 ? INFINITY : 2 * u(rng) - 1; f.tick(x, -x);
        sane = sane && std::isfinite(f.envelope()) && f.envelope() >= 0 && f.envelope() < 8 && f.value() >= 0 && f.value() <= 1;
    }
    CHECK(sane);
    Settings plain; f.set(plain); for (int i = 0; i < 96000 * 4; ++i) f.tick(0, 0); CHECK(f.value() == 0 && f.envelope() < 1e-6);
    // Fitting
    double lo = -1, hi = -1; CHECK(!fitRange({}, lo, hi) && !fitRange(std::vector<double>(500, silence), lo, hi) && lo == -1);
    std::vector<double> levels; for (int i = 0; i <= 1000; ++i) levels.push_back(-50 + i * .04); levels.insert(levels.end(), 3000, silence);
    CHECK(fitRange(levels, lo, hi) && lo == -48 && hi == -10); CHECK(fitRange(std::vector<double>(100, -20.), lo, hi) && lo == -26 && hi == -20); CHECK(fitRange(std::vector<double>(100, 5.), lo, hi) && hi <= 0 && hi - lo >= leastRange);
    // Targets
    Targets all; for (int n = 0; n < maxTargets; ++n) { CHECK(freeOutput(all) == n); { Target t; t.output = n; all.push_back(t); } } CHECK(freeOutput(all) == -1); all.erase(all.begin() + 5); CHECK(freeOutput(all) == 5);
    for (double v = 0; v <= 1; v += .05) { const auto [a, b] = range::firstRange(v, false); CHECK(a == v && b >= 0 && b <= 1 && std::abs(a - b) > .249); const auto [c, d] = range::firstRange(v, true); CHECK(c == v && d <= c && d >= 0); }
    CHECK(range::isLoud("Adjustment (dB)", "6.0") && range::isLoud("Gain-Band 2", "0.0") && range::isLoud("Threshold", "-20.0 dB") && range::isLoud("Wet", "1.00") && range::isLoud("Feedback", "30%") && !range::isLoud("Freq-Low Shelf", "100.0 Hz") && !range::isLoud("Cutoff", "40%") && !range::isLoud("Pan", "C"));
    CHECK(range::valueAt(.8, .2, 0, .5) == .5 && range::valueAt(0, 1, 1, .5) < .1 && range::valueAt(0, 1, -1, .5) > .9 && range::valueAt(.3, .9, .7, 0) == .3 && std::abs(range::valueAt(.3, .9, .7, 1) - .9) < 1e-12);
    std::cout << checks << " checks, " << failures << " failed\n"; return failures != 0;
}
