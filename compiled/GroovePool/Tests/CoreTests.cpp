#include "../Core/Engine.h"
#include <cstdlib>
#include "../../Shared/Denormals.h"
#include <iostream>
#include <map>
#include <random>
using namespace groove;
static int checks = 0;
static void check(bool ok, const char* what, int line = __builtin_LINE()) { ++checks; if (!ok) { std::cerr << "Failed: " << what << " (line " << line << ")\n"; std::exit(1); } }
static bool near(double a, double b, double by = 1e-6) { return std::abs(a - b) <= by; }

struct Out { long long at; int status, a, b; bool operator==(const Out&) const = default; };
using In = Out;
// 48 kHz and 120 bpm: a quarter is 24000 samples and a sixteenth 6000.
static std::vector<Out> through(Engine& e, const Settings& s, const std::vector<In>& in, long long length, int ahead = 0, int block = 512, bool playing = true, double beat = 0, double bar = 4) {
    std::vector<Out> out; size_t n = 0;
    for (long long t = 0; t < length; t += block) {
        const int size = int(std::min<long long>(block, length - t)); std::vector<Event> events; int last = 0;
        for (; n < in.size() && in[n].at < t + size; ++n) events.push_back({ int(in[n].at - t), std::uint8_t(in[n].status), std::uint8_t(in[n].a), std::uint8_t(in[n].b) });
        const double b = beat + double(t) / 24000;
        e.process(s, { playing, b, 120, std::floor(b / bar) * bar, bar }, ahead, events.data(), int(events.size()), size, [&](int at, int st, int x, int y) { check(at >= last && at < size, "in order"); last = at; out.push_back({ t + at, st, x, y }); });
    }
    return out;
}
static std::vector<Out> fresh(const Settings& s, const std::vector<In>& in, long long length, int ahead = 0, int block = 512, bool playing = true, double beat = 0, double bar = 4) { Engine e; e.prepare(48000); return through(e, s, in, length, ahead, block, playing, beat, bar); }
static std::vector<long long> times(const std::vector<Out>& out) { std::vector<long long> p; for (auto& o : out) if ((o.status & 0xf0) == 0x90) p.push_back(o.at); return p; }
static std::vector<int> levels(const std::vector<Out>& out) { std::vector<int> p; for (auto& o : out) if ((o.status & 0xf0) == 0x90) p.push_back(o.b); return p; }
static void balanced(const std::vector<Out>& out) {
    std::map<int, int> on;
    for (auto& o : out) { const int key = (o.status & 15) * 128 + o.a; if ((o.status & 0xf0) == 0x90) check(++on[key] == 1, "no note starts twice"); else if ((o.status & 0xf0) == 0x80) check(--on[key] == 0, "no stray release"); }
    for (auto& [key, n] : on) check(n == 0, "nothing left sounding");
}
static std::vector<In> sixteenthNotes(int count, int length = 3000) { std::vector<In> in; for (int i = 0; i < count; ++i) { in.push_back({ i * 6000LL, 0x90, 60, 100 }); in.push_back({ i * 6000LL + length, 0x80, 60, 0 }); } return in; }
using T = std::vector<long long>;
static Groove made(std::vector<int> timing, std::vector<int> velocity = {}) { Groove g; g.length = int(timing.size()); for (size_t i = 0; i < timing.size(); ++i) g.steps[i] = { timing[i], i < velocity.size() ? velocity[i] : 100, true }; return g; }

static void textTests() {
    for (auto& g : builtIn()) { Groove b; check(fromText(toText(g), b) && b == g, "there and back"); }
    auto g = made({ 0, 320, -100 }); g.name = "A|b\n"; g.tidy(); g.steps[1] = { 0, 100, false }; check(toText(g) == "A b |2|3|0,100 - -100,100", "text");
    std::mt19937 rng(9); for (int trial = 0; trial < 500; ++trial) { Groove r; r.grid = int(rng() % 7) - 1; r.length = int(rng() % 70); for (auto& st : r.steps) st = { int(rng() % 1400) - 700, int(rng() % 260) - 20, rng() % 4 != 0 }; r.tidy(); Groove b; check(fromText(toText(r), b) && b == r, "tidy is what is saved"); }
    Groove kept = g; for (const char* bad : { "", "x", "x|2|2|0,100", "x|2|1|0,100 0,100", "x|9|1|0,100", "x|2|65|", "x|2|0|", "x|2|1|a,1", "x|2|1|1", "x|2|1|1,2,3", "x|-1|1|0,1" }) check(!fromText(bad, g) && g == kept, bad);
    check(fromText("x|2|1|9000,-5", g) && g.steps[0].timing == 500 && g.steps[0].velocity == 0, "out of range");
}
static void timingTests() {
    Settings s; check(times(fresh(s, sixteenthNotes(4), 30000)) == T { 0, 6000, 12000, 18000 }, "no groove");
    s.shape = Shape(builtIn()[3]); auto out = fresh(s, sixteenthNotes(4), 30000); check(times(out) == T { 0, 7920, 12000, 19920 } && out[3].at == 10920, "66% swing, lengths kept"); balanced(out);
    for (int block : { 1, 13, 6000, 30000 }) check(fresh(s, sixteenthNotes(4), 30000, 0, block) == out, "any block size");
    s.timing = .5; check(times(fresh(s, sixteenthNotes(2), 12000)) == T { 0, 6960 }, "half"); s.timing = 0; check(times(fresh(s, sixteenthNotes(2), 12000)) == T { 0, 6000 }, "none"); s.timing = 1;
    check(times(fresh(s, sixteenthNotes(4), 30000, 0, 512, true, 7.5)) == T { 0, 7920, 12000, 19920 }, "from anywhere in the song"); check(times(fresh(s, sixteenthNotes(2), 12000, 0, 512, true, -.25)) == T { 1920, 6000 }, "before the start");
    check(times(fresh(s, { { 3000, 0x90, 60, 100 } }, 12000)) == T { 3960 }, "between two lines"); s.on = false; check(times(fresh(s, sixteenthNotes(2), 12000)) == T { 0, 6000 }, "off"); s.on = true;
    check(times(fresh(s, sixteenthNotes(2), 12000, 0, 512, false)) == T { 0, 6000 }, "nothing to follow when stopped");
    // Early notes need the look-ahead
    s.shape = Shape(made({ 0, -200 })); check(near(earliest(s, 120), .025) && times(fresh(s, sixteenthNotes(2), 12000)) == T { 0, 6000 }, "too late to be early"); check(times(fresh(s, sixteenthNotes(2), 12000, 1200)) == T { 1200, 6000 }, "early");
    out = fresh(s, { { 0, 0xb0, 1, 5 }, { 0, 0xb0, 1, 6 }, { 10, 0xe0, 0, 64 } }, 5000, 1200); check(out == std::vector<Out> { { 1200, 0xb0, 1, 5 }, { 1200, 0xb0, 1, 6 }, { 1210, 0xe0, 0, 64 } }, "controllers keep their place");
    s.shape = Shape(builtIn()[3]); check(earliest(s, 120) == 0, "swing needs none"); s.quantize = 1; check(near(earliest(s, 60), .125), "quantize does");
    s.shape = Shape(); check(times(fresh(s, { { 500, 0x90, 60, 1 }, { 5600, 0x90, 61, 1 } }, 12000, 3000)) == T { 3000, 9000 }, "quantized"); s.quantize = .5; check(times(fresh(s, { { 500, 0x90, 60, 1 } }, 12000, 3000)) == T { 3250 }, "half way");
    // 3/4 bars of twelve steps, starting on any bar
    s = {}; auto waltz = made(std::vector<int>(12, 0)); waltz.steps[0].timing = 100; s.shape = Shape(waltz); check(times(fresh(s, sixteenthNotes(13), 80000, 0, 512, true, 9, 3)) == T { 600, 6000, 12000, 18000, 24000, 30000, 36000, 42000, 48000, 54000, 60000, 66000, 72600 }, "waltz");
    auto gaps = made({ 0, 0, 0, 0 }); gaps.steps[0].timing = 100; gaps.steps[2].timing = 300; gaps.steps[1].set = gaps.steps[3].set = false; const Shape filled(gaps); check(near(filled.timing[1], .2) && near(filled.timing[3], .2) && filled.velocity[1] == 1, "gaps are filled in");
    std::mt19937 rng(3); for (int trial = 0; trial < 300; ++trial) { Groove g; g.length = 1 + int(rng() % 64); for (auto& st : g.steps) st = { int(rng() % 1001) - 500, 100, rng() % 3 != 0 }; s = {}; s.shape = Shape(g); s.timing = (rng() % 150) * .01; s.quantize = trial % 3 ? 0 : (rng() % 100) * .01; double last = -1e9; for (double p = -3; p < 70; p += .013) { const double m = move(s, p); check(m >= last - 1e-9, "order never changes"); check(p - m <= earliest(s, 60) / s.shape.beats + 1e-6, "never earlier than promised"); last = m; } }
}
static void velocityTests() {
    Settings s; s.shape = Shape(made({ 0, 0 }, { 120, 50 })); check(levels(fresh(s, sixteenthNotes(3), 20000)) == std::vector<int> { 120, 50, 120 }, "velocity"); s.velocity = .5; check(levels(fresh(s, sixteenthNotes(2), 20000)) == std::vector<int> { 110, 75 }, "half as much"); s.velocity = 0; check(levels(fresh(s, sixteenthNotes(2), 20000)) == std::vector<int> { 100, 100 }, "none");
    s.random = 1; const auto a = fresh(s, sixteenthNotes(64), 400000, 2000); check(a == fresh(s, sixteenthNotes(64), 400000, 2000, 77), "random, the same every time"); balanced(a); const auto t = times(a); long long low = 0, high = 0; for (size_t i = 0; i < t.size(); ++i) { const auto d = t[i] - 2000 - (long long)i * 6000; low = std::min(low, d); high = std::max(high, d); } check(low < -600 && low >= -960 && high > 600 && high <= 960, "within 20 ms");
}
static void extractTests() {
    const auto swing = builtIn()[2]; std::vector<Hit> hits; for (int i = 0; i < 32; ++i) hits.push_back({ (i + (i % 2 ? .24 : 0)) * .25, i % 4 ? 80. : 110. });
    auto g = extract(hits, sixteenths, 4, 8); check(g.length == 32 && g.steps[1].timing == 240 && g.steps[2].timing == 0 && g.steps[0].velocity == 126 && g.steps[1].velocity == 91, "from notes"); check(swing.steps[1].timing == 240, "as made");
    check(extract(hits, sixteenths, 4, 4).length == 16 && extract(hits, 4, 4, 16).length == 64 && extract(hits, 4, 4, 16).steps[2].timing == 480 && extract(hits, 0, 3, 3).length == 6, "lengths");
    g = extract({ { 0, 1 }, { 2.02, 1 } }, sixteenths, 4, 4); check(!g.steps[1].set && g.steps[8].timing == 80 && g.steps[0].set, "gaps"); check(!extract({}, sixteenths, 4, 4).steps[0].set, "nothing"); const Shape none(extract({}, sixteenths, 4, 4)); check(none.timing[3] == 0 && none.velocity[3] == 1, "does nothing"); g = extract({ { -.02, 1 } }, sixteenths, 4, 4); check(g.steps[0].timing == -80, "just before the bar");
    // One bar that starts half way through one stays one bar, and a two-bar groove from an odd bar plays back where it was
    hits.clear(); for (int i = 8; i < 24; ++i) hits.push_back({ i * .25 + (i % 16 == 3 ? .05 : 0), 1 }); g = extract(hits, sixteenths, 4, 4); check(g.length == 16 && g.steps[3].timing == 200 && g.steps[15].set, "from the middle of a bar");
    hits.clear(); for (int i = 16; i < 48; ++i) hits.push_back({ i * .25 + (i == 20 ? .05 : 0), 1 }); g = extract(hits, sixteenths, 4, 8); check(g.length == 32 && g.steps[20].timing == 200 && g.steps[4].timing == 0, "from an odd bar");
    // Drums over a held note, with known starts
    std::mt19937 rng(5); std::normal_distribution<float> noise(0, 1); const double rate = 44100; std::vector<float> audio(size_t(rate * 4)); std::vector<double> starts;
    for (size_t i = 0; i < audio.size(); ++i) audio[i] = .05f * float(std::sin(double(i) * .03)) + .0005f * noise(rng);
    for (int i = 0; i < 30; ++i) { const double at = (i + (i % 2 ? .24 : 0)) * .125 + .1; starts.push_back(at); const float loud = i % 4 ? .3f : .8f; const auto from = size_t(at * rate); for (size_t n = 0; n < 4000 && from + n < audio.size(); ++n) audio[from + n] += loud * std::exp(-float(n) / 700) * (i % 2 ? noise(rng) * .4f : float(std::sin(double(n) * .02 * (1 + 3 * std::exp(-double(n) / 200))))); }
    const auto found = onsets(audio, rate); std::cout << "found " << found.size() << " of " << starts.size(); double worst = 0; for (size_t i = 0; i < std::min(found.size(), starts.size()); ++i) worst = std::max(worst, std::abs(found[i].seconds - starts[i])); std::cout << ", worst " << worst * 1000 << " ms\n"; check(found.size() == starts.size() && worst < .003, "drum starts"); check(found[0].strength > found[2].strength, "and how loud");
    check(onsets(std::vector<float>(44100, 0.f), rate).empty() && onsets({}, rate).empty(), "silence");
}
static void regridTests() {
    const auto swing = builtIn()[3]; auto g = regrid(swing, 4);
    check(g.length == 4 && g.steps[2].timing == 640 - 140 && g.steps[1].timing == 320, "finer"); // 640 is past the limit of half a step
    g = regrid(builtIn()[4], sixteenths); check(g.length == 4 && g.steps[2].timing == 320 && g.steps[1].timing == 160, "1/8 to 1/16"); check(regrid(g, 0).steps[1].timing == 160 && regrid(g, 0).length == 2, "and back");
    for (auto& b : builtIn()) check(regrid(b, b.grid) == b, "no change");
    check(regrid(made(std::vector<int>(64, 0)), 4).length == 64, "never too long");
}
static void filterTests() {
    Filter f; check(!f.any() && f.has(1, 0) && f.has(16, 127) && toText(f) == "0|", "everything"); f.notes.set(42); check(f.any() && f.has(10, 42) && !f.has(10, 36), "one note"); f.channel = 10; f.notes.set(127); check(f.has(10, 42) && !f.has(1, 42) && toText(f) == "10|42 127", "one channel");
    Filter b; check(fromText(toText(f), b) && b == f && fromText("0|", b) && !b.any(), "there and back"); b = f; for (const char* bad : { "", "0", "x|", "17|", "-1|", "0|128", "0|-1", "0|1,2", "0|1 ", "0|1  2", "0| 1" }) check(!fromText(bad, b) && b == f, bad); check(noteName(42) == "F#2" && noteName(60) == "C4" && noteName(0) == "C-1", "names");
    // A kick and hats together: only the hats swing and change level, and an early groove keeps the kick in step
    std::vector<In> in; for (int i = 0; i < 4; ++i) { in.push_back({ i * 6000LL, 0x99, 36, 90 }); in.push_back({ i * 6000LL, 0x99, 42, 100 }); in.push_back({ i * 6000LL + 2000, 0x89, 36, 0 }); in.push_back({ i * 6000LL + 2000, 0x89, 42, 0 }); }
    Settings s; s.shape = Shape(made({ 0, -200 }, { 100, 50 })); s.filter.notes.set(42); s.random = 0;
    const auto only = [&](int pitch) { std::vector<Out> kept; for (auto& o : fresh(s, in, 40000, 1200)) if (o.a == pitch) kept.push_back(o); return kept; };
    check(times(only(42)) == T { 1200, 6000, 13200, 18000 } && levels(only(42)) == std::vector<int> { 100, 50, 100, 50 }, "hats"); check(times(only(36)) == T { 1200, 7200, 13200, 19200 } && levels(only(36)) == std::vector<int> { 90, 90, 90, 90 }, "kick"); balanced(fresh(s, in, 40000, 1200));
    s.random = 1; s.quantize = 1; check(times(only(36)) == T { 1200, 7200, 13200, 19200 }, "nothing touches the rest"); s.random = s.quantize = 0;
    s.filter.channel = 9; check(times(only(42)) == T { 1200, 7200, 13200, 19200 }, "another channel"); s.filter.channel = 10; check(times(only(42))[1] == 6000, "its channel");
}
static void storm() {
    std::mt19937 rng(11); const auto pick = [&](int n) { return int(rng() % unsigned(n)); };
    for (int trial = 0; trial < 300; ++trial) {
        Engine e; e.prepare(48000); Settings s; std::vector<Out> out; double beat = 0; bool playing = true; long long t = 0; int ahead = 0;
        for (int b = 0; b < 200; ++b) {
            if (pick(10) == 0) { Groove g; g.grid = pick(gridCount); g.length = 1 + pick(64); for (auto& st : g.steps) st = { pick(1001) - 500, pick(201), pick(3) != 0 }; s.shape = Shape(g); s.timing = pick(151) * .01; s.velocity = pick(151) * .01; s.quantize = pick(101) * .01; s.random = pick(101) * .01; s.on = pick(5) != 0; s.filter = {}; s.filter.channel = pick(3); for (int n = pick(8); --n >= 0;) s.filter.notes.set(size_t(pick(12))); ahead = pick(3) * 2000; }
            if (pick(30) == 0) playing = !playing; if (pick(30) == 0) beat = pick(64) * .5 - 4;
            std::vector<Event> in; const int size = 1 + pick(2048); for (int n = pick(6); --n >= 0;) in.push_back({ pick(size), std::uint8_t((pick(2) ? 0x90 : pick(4) ? 0x80 : 0xb0) | pick(2)), std::uint8_t(pick(12)), std::uint8_t(pick(128)) });
            std::sort(in.begin(), in.end(), [](auto& a, auto& d) { return a.at < d.at; }); int last = 0;
            e.process(s, { playing, beat, 60.0 + pick(120), std::floor(beat / 3) * 3, 3 }, ahead, in.data(), int(in.size()), size, [&](int at, int st, int a, int d) { check(at >= last && at < size && a < 128 && d < 128, "well formed"); last = at; out.push_back({ t + at, st, a, d }); }); t += size; if (playing) beat += size / 24000.;
        }
        const Event stop { 0, 0xb0, 123, 0 }; e.process(s, { playing, beat, 120, 0, 4 }, 0, &stop, 1, 64, [&](int at, int st, int a, int d) { out.push_back({ t + at, st, a, d }); }); balanced(out);
    }
}
int main() {
    const RoundsToZero likeAnAudioThread; textTests(); timingTests(); velocityTests(); extractTests(); regridTests(); filterTests(); storm(); std::cout << checks << " checks passed\n"; }
