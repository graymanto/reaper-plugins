#include "../Core/Engine.h"
#include "../Core/Room.h"
#include <chrono>
#include <iostream>
#include <random>
static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::cerr << "line " << __LINE__ << ": " #x "\n"; } } while (0)
using namespace eq;
struct Sound { std::vector<float> l, r; };
static Sound sine(double hz, double gain, double seconds, double rate) { Sound s; for (int i = 0; i < int(seconds * rate); ++i) { const auto v = float(gain * std::sin(2 * pi * hz * i / rate)); s.l.push_back(v); s.r.push_back(v); } return s; }
static void run(Engine& e, Sound& s, const Sound* side = nullptr, int input = 0) {
    for (size_t at = 0; at < s.l.size(); at += 512) {
        Engine::Sides sides; if (side) { sides.left[size_t(input)] = side->l.data() + at; sides.right[size_t(input)] = side->r.data() + at; }
        e.process(s.l.data() + at, s.r.data() + at, sides, int(std::min<size_t>(512, s.l.size() - at)));
    }
}
// The level of a sine in the last quarter, in dB, from its energy at that frequency
static double level(const std::vector<float>& x, double hz, double rate) {
    const size_t from = x.size() * 3 / 4; double re = 0, im = 0;
    const size_t whole = size_t(std::floor(double(x.size() - from) * hz / rate) * rate / hz);
    for (size_t i = from; i < from + whole; ++i) { re += x[i] * std::cos(2 * pi * hz * double(i) / rate); im += x[i] * std::sin(2 * pi * hz * double(i) / rate); }
    return toDb(2 * std::sqrt(re * re + im * im) / double(whole));
}
static double jump(const std::vector<float>& x, size_t from = 0) { double most = 0; for (size_t i = from + 2; i < x.size(); ++i) most = std::max(most, std::abs(double(x[i]) - 2.0 * x[i - 1] + x[i - 2])); return most; }

static void shapes() { // the sound matches the drawn curve
    for (double rate : { 44100., 96000. }) for (int type = 0; type < 5; ++type) for (double freq : { 60., 1000., 9000. }) for (double gain : { -12., 6. }) for (double q : { .5, 3. }) {
        Bands all; auto& b = all[2]; b.on = true; b.type = Type(type); b.freq = freq; b.gain = gain; b.q = q; b.slope = q < 1 ? 0 : 2;
        if (b.cuts() && gain > 0) continue;
        for (double hz : { 50., 400., 1000., 7000. }) {
            Engine e; e.prepare(rate); e.set(all, true, 0, 0); auto s = sine(hz, .5, .6, rate); run(e, s);
            const double want = responseAt(b, hz, rate), got = level(s.l, hz, rate) - toDb(.5);
            CHECK(std::abs(want - got) < .1 || (want < -60 && got < -55));
        }
    }
    Band b; b.gain = 9; b.freq = 1000; CHECK(std::abs(responseAt(b, 1000, 48000) - 9) < 1e-6 && std::abs(responseAt(b, 20, 48000)) < .1);
    b.type = Type::lowShelf; CHECK(std::abs(responseAt(b, 20, 48000) - 9) < .1 && std::abs(responseAt(b, 1000, 48000) - 4.5) < .01 && std::abs(responseAt(b, 18000, 48000)) < .1);
    b.type = Type::highShelf; CHECK(std::abs(responseAt(b, 20, 48000)) < .1 && std::abs(responseAt(b, 1000, 48000) - 4.5) < .01 && std::abs(responseAt(b, 18000, 48000) - 9) < .1);
    for (int slope = 0; slope < 3; ++slope) { b.type = Type::lowCut; b.slope = slope; CHECK(std::abs(responseAt(b, 1000, 48000) + 3.01) < .02); CHECK(std::abs(responseAt(b, 125, 48000) - responseAt(b, 250, 48000) + (slope == 0 ? 12 : slope == 1 ? 24 : 48)) < .4); }
}
static void dynamics() {
    Band b; b.range = -6; b.threshold = -30; b.ratio = 4;
    CHECK(movement(b, -60) == 0 && movement(b, -33) == 0 && movement(b, 0) == -6 && std::abs(movement(b, -26) + 3) < 1e-9);
    CHECK(movement(b, -30) < 0 && movement(b, -30) > -1); b.range = 6; CHECK(movement(b, 0) == 6);
    b.below = true; CHECK(movement(b, 0) == 0 && movement(b, -90) == 6); b.type = Type::lowCut; CHECK(movement(b, -90) == 0);
    double last = 0; b = {}; b.range = -20; for (double l = -60; l < 0; l += .1) { const double m = movement(b, l); CHECK(m <= last && last - m < .08); last = m; }
    for (double rate : { 44100., 48000. }) for (double hz : { 50., 100., 1000., 6000. }) for (auto type : { Type::bell, Type::lowShelf, Type::highShelf }) {
        // A tone at its own frequency reads right, and is turned down by what the rule says
        Bands all; auto& a = all[0]; a.on = true; a.type = type; a.freq = type == Type::bell ? hz : type == Type::lowShelf ? hz * 4 : hz / 4; if (a.freq > 18000 || a.freq < 20) continue;
        a.range = -12; a.threshold = -24; a.ratio = 2; Engine e; e.prepare(rate); e.set(all, true, 0, 0); auto s = sine(hz, .25, 1, rate); run(e, s);
        CHECK(std::abs(e.level(0) - toDb(.25)) < .6); CHECK(std::abs(e.moved(0) - movement(a, toDb(.25))) < .3); CHECK(std::abs(level(s.l, hz, rate) - toDb(.25) - responseAt(a, hz, rate, e.moved(0))) < .3);
    }
    { // It hears only its own range, unless it's told to hear everything
        Bands all; auto& a = all[7]; a.on = true; a.freq = 3000; a.range = -12; a.threshold = -30; a.q = 2; Engine e; e.prepare(48000); e.set(all, true, 0, 0); auto s = sine(100, .5, .5, 48000); run(e, s); CHECK(e.moved(7) == 0 && e.level(7) < -30);
        a.wide = true; e.set(all, true, 0, 0); s = sine(100, .5, .5, 48000); run(e, s); CHECK(e.moved(7) == -12);
    }
    for (int input = 0; input < maxInputs; ++input) { // another track
        Bands all; auto& a = all[0]; a.on = true; a.freq = 100; a.range = -9; a.source = input + 1; Engine e; e.prepare(48000); e.set(all, true, 0, 0);
        auto s = sine(100, .5, 1, 48000); auto quiet = sine(100, 0, 1, 48000), kick = sine(100, .8, 1, 48000);
        run(e, s, &quiet, input); CHECK(e.moved(0) == 0 && std::abs(level(s.l, 100, 48000) - toDb(.5)) < .01);
        s = sine(100, .5, 1, 48000); run(e, s, &kick, input); CHECK(std::abs(level(s.l, 100, 48000) - toDb(.5) + 9) < .05);
        s = sine(100, .5, 1, 48000); run(e, s, &kick, (input + 1) % maxInputs); CHECK(e.moved(0) == 0); s = sine(100, .5, .1, 48000); run(e, s); CHECK(e.moved(0) == 0);
    }
    { // Attack and release take the time they say
        Bands all; auto& a = all[0]; a.on = true; a.freq = 1000; a.wide = true; a.range = -24; a.ratio = 20; a.attack = 50; a.release = 200; Engine e; e.prepare(48000); e.set(all, true, 0, 0);
        auto s = sine(1000, 1, .05, 48000); run(e, s); CHECK(std::abs(e.level(0) - toDb(.9)) < .3); s = sine(1000, 1, 1, 48000); run(e, s); s = sine(1000, 0, .216, 48000); run(e, s); CHECK(std::abs(e.level(0) + 20) < 2);
    }
}
static void quiet() { // nothing clicks, and nothing changes when there's nothing to do
    const double rate = 48000; std::mt19937 rng(5); std::uniform_real_distribution<float> noise(-.7f, .7f);
    { Sound s; for (int i = 0; i < 9600; ++i) { s.l.push_back(noise(rng)); s.r.push_back(noise(rng)); } const auto was = s; Engine e; e.prepare(rate); e.set({}, true, 0, 0); run(e, s); CHECK(s.l == was.l && s.r == was.r);
      Bands all; all[0].on = true; all[0].range = -12; all[0].threshold = -90; s = was; e.set(all, false, 6, 0); e.reset(); e.set(all, false, 6, 0); run(e, s); CHECK(s.l == was.l); }
    for (int wait : { 1, 96, 480 }) { Sound s; for (int i = 0; i < 9600; ++i) { s.l.push_back(noise(rng)); s.r.push_back(noise(rng)); } const auto was = s; Engine e; e.prepare(rate); e.set({}, wait != 96, 0, wait); run(e, s); bool same = true; for (size_t i = size_t(wait); i < s.l.size(); ++i) same = same && s.l[i] == was.l[i - size_t(wait)]; CHECK(same); }
    const double smooth = jump(sine(200, .5, .2, rate).l);
    const auto change = [&](auto act) { Bands all; all[0].on = true; all[0].freq = 200; all[0].gain = 6; bool on = true; double out = 0; Engine e; e.prepare(rate); e.set(all, on, out, 0);
        auto s = sine(200, .5, .6, rate); for (size_t at = 0; at + 480 <= s.l.size(); at += 480) { if (at == 14400) { act(all, on, out); e.set(all, on, out, 0); } else e.set(all, on, out, 0); e.process(s.l.data() + at, s.r.data() + at, {}, 480); } return jump(s.l, 9600); };
    CHECK(change([](auto&, bool&, double&) {}) < smooth * 2.2);
    for (int what = 0; what < 9; ++what) CHECK(change([what](auto& all, bool& on, double& out) {
        auto& b = all[0];
        if (what == 0) b.on = false; else if (what == 1) b.gain = -18; else if (what == 2) b.freq = 2000; else if (what == 3) b.q = 8; else if (what == 4) b.type = Type::lowCut; else if (what == 5) { b.type = Type::highShelf; b.freq = 100; } else if (what == 6) on = false; else if (what == 7) out = -12; else all[3] = Band { true, Type::lowShelf, 400, 12 };
    }) < (what == 8 ? .008 : .004));
    { // Look-ahead catches the start of a hit
        double heard[2]; for (int n = 0; n < 2; ++n) { Bands all; auto& b = all[0]; b.on = true; b.freq = 1000; b.wide = true; b.range = -24; b.ratio = 20; b.threshold = -40; b.attack = 3; const int wait = n ? 480 : 0; Engine e; e.prepare(rate); e.set(all, true, 0, wait);
            auto s = sine(1000, 0, .1, rate); auto hit = sine(1000, .5, .1, rate); s.l.insert(s.l.end(), hit.l.begin(), hit.l.end()); s.r = s.l; run(e, s); heard[n] = 0; for (size_t i = 4800 + size_t(wait); i < 4800 + size_t(wait) + 96; ++i) heard[n] = std::max(heard[n], std::abs(double(s.l[i]))); }
        CHECK(heard[0] > .25 && heard[1] < .15);
    }
    { // Listening to a band gives what it hears
        Bands all; all[1].on = true; all[1].freq = 3000; all[1].q = 4; all[1].source = 2; Engine e; e.prepare(rate); e.set(all, true, 0, 0); e.listen(1); auto s = sine(500, .5, .5, rate), side = sine(3000, .25, .5, rate); run(e, s, &side, 1); CHECK(std::abs(level(s.l, 3000, rate) - toDb(.25)) < .1 && level(s.l, 500, rate) < -60);
        e.listen(-1); s = sine(500, .5, .5, rate); run(e, s, &side, 1); CHECK(std::abs(level(s.l, 500, rate) - toDb(.5)) < .1); }
    { // Bad numbers don't stay
        Bands all; for (auto& b : all) { b.on = true; b.range = -6; b.gain = 3; } Engine e; e.prepare(rate); e.set(all, true, 0, 0); auto s = sine(500, .5, .1, rate); s.l[100] = NAN; s.r[200] = INFINITY; run(e, s); s = sine(500, .5, .5, rate); run(e, s); bool fine = true; for (float v : s.l) fine = fine && std::isfinite(v) && std::abs(v) < 40; CHECK(fine); }
    { // Anything, moving all the time, stays in bounds
        Engine e; e.prepare(rate); std::uniform_real_distribution<double> u(0, 1); bool fine = true; Bands all;
        for (int block = 0; block < 3000; ++block) {
            if (block % 3 == 0) { auto& b = all[size_t(u(rng) * 7.99)]; b = { u(rng) > .2, Type(int(u(rng) * 4.99)), 20 * std::pow(1000, u(rng)), u(rng) * 24 - 12, .1 * std::pow(200, u(rng)), int(u(rng) * 2.99), u(rng) * 48 - 24, -60 * u(rng), 1 + 19 * u(rng), .1 + 100 * u(rng), 5 + 500 * u(rng), u(rng) > .5, 0, u(rng) > .5 }; if (b.gain > 0) b.gain = -b.gain; if (b.range > 0) b.range = -b.range; }
            e.set(all, u(rng) > .05, 0, block / 100 % 2 * 240); Sound s; for (int i = 0; i < 64; ++i) { s.l.push_back(noise(rng)); s.r.push_back(noise(rng)); } run(e, s); for (float v : s.l) fine = fine && std::isfinite(v) && std::abs(v) < 30;
        } CHECK(fine); }
    { Bands all; for (size_t n = 0; n < all.size(); ++n) { all[n].on = true; all[n].freq = 60 * std::pow(2, double(n)); all[n].range = -12; all[n].threshold = -50; all[n].type = Type(n % 3); } Engine e; e.prepare(rate); e.set(all, true, 0, 0); Sound s; for (int i = 0; i < 480000; ++i) { s.l.push_back(noise(rng)); s.r.push_back(noise(rng)); }
      const auto t = std::chrono::steady_clock::now(); run(e, s); const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() / 10; std::cout << "8 moving bands use " << used * 100 << "% of one core\n"; CHECK(used < .1); }
}
static void room() {
    Room::Frame own, other; const auto hump = [](double hz, double at, double level) { return level - 14 * std::abs(std::log2(hz / at)); };
    for (int n = 0; n < Room::points; ++n) { const double hz = Room::freqOf(n), lean = -3.0 * n / 8; own[size_t(n)] = std::max({ hump(hz, 200, -12), hump(hz, 2500, -16), -70. }) + lean; other[size_t(n)] = std::max({ hump(hz, 900, -14), hump(hz, 2600, -10), -70. }) + lean; }
    Room r; CHECK(r.suggest(1).empty()); Room::Frame silent; silent.fill(-90); CHECK(!r.add(silent, other, other) && !r.add(own, silent, silent) && r.progress() == 0);
    for (int i = 0; i < Room::framesNeeded; ++i) CHECK(r.add(own, other, other)); CHECK(r.progress() == 1);
    const auto s = r.suggest(2); CHECK(!s.empty() && s.size() <= 3);
    bool found = false; for (const auto& b : s) { found = found || std::abs(std::log2(b.freq / 2500)) < .3; CHECK(b.on && b.source == 2 && b.range < 0 && b.threshold < -10 && b.freq > 300); } CHECK(found); CHECK(r.suggest(1, 1).size() == 1 && r.suggest(1, 0).empty()); r.clear(); CHECK(r.progress() == 0);
    // Two tones far apart only touch at their edges, so there's nothing to do
    for (double apart : { 60., 100., 250. }) { const auto tone = [](double at, double hz) { const double x = hz / at, side = Room::sharpQ * (x - 1 / x); return -6 - 10 * std::log10(1 + side * side); }; for (int n = 0; n < Room::points; ++n) { own[size_t(n)] = tone(1000, Room::freqOf(n)); other[size_t(n)] = tone(apart, Room::freqOf(n)); } Room far; far.add(own, other, other); CHECK(far.suggest(1).empty()); }
}
int main() { shapes(); dynamics(); quiet(); room(); std::cout << checks << " checks, " << failures << " failed\n"; return failures ? 1 : 0; }
