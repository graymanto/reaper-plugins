#include "../Core/Bands.h"
#include <chrono>
#include <iostream>
#include <random>
using namespace bands;
static int checks = 0, bad = 0;
static void check(bool ok, const char* what, double v = 0) { ++checks; if (!ok) { ++bad; std::cerr << "FAILED: " << what << " (" << v << ")\n"; } }
struct Run { std::vector<Frame> out; std::vector<std::array<float, 4>> gain; };
static Run run(Engine& e, const std::vector<float>& l, const std::vector<float>& r) {
    Run x; x.out.resize(l.size()); x.gain.resize(l.size());
    for (size_t at = 0; at < l.size(); at += 441) { const int n = int(std::min<size_t>(441, l.size() - at)); e.process(&l[at], &r[at], n, [&](int i, const Frame& f, const auto& g) { x.out[at + size_t(i)] = f; x.gain[at + size_t(i)] = g; }); }
    return x;
}
static double sum(const Frame& f, bool right = false) { double s = 0; for (float v : right ? f.right : f.left) s += v; return s; }
static double level(const std::vector<double>& x, double hz, double rate, size_t from) { double a = 0, b = 0; for (size_t i = from; i < x.size(); ++i) { a += x[i] * std::cos(2 * pi * hz * double(i) / rate); b += x[i] * std::sin(2 * pi * hz * double(i) / rate); } return 2 * std::hypot(a, b) / double(x.size() - from); }
int main() {
    constexpr std::array<float, 4> ones { 1, 1, 1, 1 };
    { auto s = tidy({ 5000, 100, 90 }, 4); check(s[0] == 5000 && s[1] > s[0] && s[2] > s[1], "in order"); s = tidy({ 20000, 20000, 20000 }, 4); check(s[2] <= 20000.01 && s[1] < s[2] && s[0] < s[1], "room at the top", s[2]); s = tidy({ 1, NAN, 1e9 }, 4); check(s[0] == 20 && s[1] == 1000 && s[2] == 20000, "limits"); }
    { std::array<Mix, 4> m {}; auto g = gains(m, 3); check(g[0] == 1 && g[2] == 1 && g[3] == 0, "unused is off"); m[1].solo = true; g = gains(m, 3); check(g[0] == 0 && g[1] == 1, "solo"); m[1].mute = true; check(gains(m, 3)[1] == 0, "mute wins"); m[3].solo = true; m[1] = {}; check(gains(m, 3)[0] == 1, "solo in an unused band counts for nothing"); m[0].level = 6; check(std::abs(gains(m, 2)[0] - 1.9953f) < .001, "level"); }
    std::mt19937 rng(5); std::uniform_real_distribution<float> noise(-.5f, .5f);
    for (double rate : { 44100., 48000., 96000. }) for (bool lin : { false, true }) for (int n = 2; n <= 4; ++n) {
        Engine e; e.prepare(rate); e.set({ 120, 900, 5000 }, n, lin, ones);
        std::vector<float> l(static_cast<size_t>(rate)), r(l.size()); for (size_t i = 0; i < l.size(); ++i) { l[i] = noise(rng); r[i] = noise(rng); }
        if (lin) { // exactly the original, later
            const auto x = run(e, l, r); const size_t d = size_t(e.delay()); double worst = 0;
            for (size_t i = d; i < l.size(); ++i) worst = std::max({ worst, std::abs(sum(x.out[i]) - l[i - d]), std::abs(sum(x.out[i], true) - r[i - d]) });
            check(worst < 2e-6, "linear adds up to the original", worst);
            check(d / rate < .07, "delay", double(d) / rate);
        }
        for (double hz : { 31., 120., 333., 900., 2000., 5000., 15000. }) {
            Engine t; t.prepare(rate); t.set({ 120, 900, 5000 }, n, lin, ones);
            for (size_t i = 0; i < l.size(); ++i) { l[i] = float(std::sin(2 * pi * hz * double(i) / rate)); r[i] = 0; }
            const auto x = run(t, l, r); std::vector<double> y(l.size()); const size_t from = l.size() / 2;
            for (size_t i = 0; i < y.size(); ++i) y[i] = sum(x.out[i]);
            check(std::abs(20 * std::log10(level(y, hz, rate, from))) < .02, "level of the sum", hz);
            for (int b = 0; b < n; ++b) {
                for (size_t i = 0; i < y.size(); ++i) y[i] = x.out[i].left[size_t(b)];
                const double want = share({ 120, 900, 5000 }, n, b, hz), got = level(y, hz, rate, from);
                if (want > (lin ? .01 : .1)) check(std::abs(20 * std::log10(got / want)) < .8, "a band's share", 20 * std::log10(got / want)); else check(got < want + .01, "a band's rejection", got); // near the top, digital filters fall faster
            }
            check(std::abs(x.out.back().right[0]) < (lin ? 1e-6 : 1e-30), "sides stay apart", x.out.back().right[0]);
        }
    }
    { // moving everything doesn't click, blow up, or lose the sum
        for (bool lin : { false, true }) {
            Engine e; e.prepare(48000); std::vector<float> l(480), r(480); double last = 0, step = 0, top = 0; size_t at = 0;
            for (int k = 0; k < 600; ++k) {
                const int n = k < 300 ? 3 : 2 + k / 20 % 3;
                e.set({ 60 + 50. * (k % 20), 1000 + 400. * (k % 7), 9000 }, n, lin, { 1, k % 9 ? 1.f : 0.f, 1, 1 });
                for (size_t i = 0; i < 480; ++i, ++at) l[i] = r[i] = float(.5 * std::sin(2 * pi * 100 * double(at) / 48000));
                e.process(l.data(), r.data(), 480, [&](int, const Frame& f, const auto& g) { double v = 0; for (int b = 0; b < 4; ++b) v += double(f.left[size_t(b)]) * g[size_t(b)]; if (k > 20) { step = std::max(step, std::abs(v - last)); top = std::max(top, std::abs(v)); } last = v; });
            }
            check(step < .03, "no clicks", step); check(top < .9, "stays in hand", top);
        }
    }
    { Engine e; e.prepare(48000); e.set({ 150, 1500, 6000 }, 4, true, ones); std::vector<float> l(64), r(64); double worst = 0, all = 0; for (int k = 0; k < 7500; ++k) { const auto t = std::chrono::steady_clock::now(); e.process(l.data(), r.data(), 64, [](int, const Frame&, const auto&) {}); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); worst = std::max(worst, ms); all += ms; } std::cout << "linear: " << all / 100 << "% of one core, slowest 64 samples " << worst << " ms\n"; }
    { Engine e; e.prepare(48000); e.set({ 150, 1500, 6000 }, 4, false, ones); std::vector<float> l(480000, .1f), r = l; const auto t = std::chrono::steady_clock::now(); e.process(l.data(), r.data(), 480000, [](int, const Frame&, const auto&) {}); std::cout << "live: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / 100 << "% of one core\n"; }
    std::cout << checks << " checks, " << bad << " failed\n"; return bad != 0;
}
