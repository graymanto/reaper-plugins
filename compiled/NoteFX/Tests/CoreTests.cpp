#include "../Core/Chain.h"
#include <cstdlib>
#include "../../Shared/Denormals.h"
#include <iostream>
#include <map>
#include <random>
#include <vector>
using namespace notes;
static int checks = 0;
static void check(bool ok, const char* what, int line = __builtin_LINE()) { ++checks; if (!ok) { std::cerr << "Failed: " << what << " (line " << line << ")\n"; std::exit(1); } }

struct Out { long long at; int status, a, b; bool operator==(const Out&) const = default; };
struct In { long long at; int status, a, b; };
// Runs MIDI through in blocks. Times are samples at 48 kHz and 120 bpm, so a quarter is 24000.
static std::vector<Out> run(Engine& e, const Settings& s, const std::vector<In>& in, long long length, int block = 512, bool playing = true, double startBeat = 0, long long offset = 0) {
    std::vector<Out> out;
    size_t n = 0;
    for (long long t = 0; t < length; t += block) {
        const int size = int(std::min<long long>(block, length - t));
        std::vector<Event> events;
        for (; n < in.size() && in[n].at < t + size; ++n) events.push_back({ int(in[n].at - t), std::uint8_t(in[n].status), std::uint8_t(in[n].a), std::uint8_t(in[n].b) });
        int last = 0;
        e.process(s, { playing, startBeat + double(t) / 24000.0, 120 }, events.data(), int(events.size()), size, [&](int at, int status, int a, int b) {
            check(at >= last && at < size, "in order, inside the block"); last = at; out.push_back({ offset + t + at, status, a, b }); });
    }
    return out;
}
static std::vector<Out> fresh(const Settings& s, const std::vector<In>& in, long long length, int block = 512, bool playing = true, double beat = 0) { Engine e; e.prepare(48000); return run(e, s, in, length, block, playing, beat); }
static std::vector<int> pitches(const std::vector<Out>& out) { std::vector<int> p; for (auto& o : out) if ((o.status & 0xf0) == 0x90) p.push_back(o.a); return p; }
static std::vector<long long> times(const std::vector<Out>& out) { std::vector<long long> p; for (auto& o : out) if ((o.status & 0xf0) == 0x90) p.push_back(o.at); return p; }
static void balanced(const std::vector<Out>& out, bool finished = true) {
    std::map<int, int> on;
    for (auto& o : out) { const int key = (o.status & 15) * 128 + o.a; if ((o.status & 0xf0) == 0x90) check(++on[key] == 1, "no note starts twice"); else if ((o.status & 0xf0) == 0x80) check(--on[key] == 0, "no stray release"); }
    if (finished) for (auto& [key, n] : on) check(n == 0, "nothing left sounding");
}
using V = std::vector<int>;
static const std::vector<In> chord { { 0, 0x90, 60, 100 }, { 0, 0x90, 67, 80 }, { 0, 0x90, 64, 90 }, { 48000, 0x80, 60, 0 }, { 48000, 0x80, 64, 0 }, { 48000, 0x80, 67, 0 } };

static void scaleTests() {
    const Scale c { 0, scales[0].mask }, am { 9, scales[1].mask };
    for (int p : { 0, 60, 62, 64, 65, 67, 69, 71, 127 }) check(c.has(p) && am.has(p), "C major and A minor share notes");
    for (int p : { 61, 63, 66, 68, 70 }) check(!c.has(p), "not in C major");
    check(c.snap(61, Snap::nearest) == 60 && c.snap(61, Snap::up) == 62 && c.snap(61, Snap::down) == 60 && c.snap(61, Snap::drop) == -1 && c.snap(62, Snap::drop) == 62, "snapping");
    check(c.shift(60, 2) == 64 && c.shift(60, -1) == 59 && c.shift(60, 7) == 72 && c.shift(61, 1) == 62 && c.shift(60, 0) == 60, "along the scale");
    for (const auto& named : scales) for (int root = 0; root < 12; ++root) for (int p = 0; p < 128; ++p) for (auto how : { Snap::nearest, Snap::down, Snap::up }) {
        const Scale s { root, named.mask }; const int q = s.snap(p, how); check(q == -1 ? (p < 12 || p > 115) : s.has(q) && std::abs(q - p) < 5, "always lands in the scale"); }
    Scale k; check(readKey("9 1453", k) && k == Scale({ 9, 1453 }) && keyText(k) == "9 1453" && scaleNumber(1453) == 1, "key text");
    for (const char* bad : { "", "9", "12 1453", "-1 5", "0 0", "0 4096", "a b", "1 5 x" }) check(!readKey(bad, k), "bad key text"); check(k.root == 9, "left alone");
}
static void arpTests() {
    Settings s; s.pattern.length = 4;
    auto out = fresh(s, chord, 60000);
    check(pitches(out) == V { 60, 64, 67, 60, 64, 67, 60, 64 }, "up"); check(times(out)[1] == 6000 && times(out)[7] == 42000, "sixteenths"); balanced(out);
    check(out[0].b == 100 && out[2].b == 90 && out[1].at == 4800, "velocity, and 80% length");
    for (int block : { 1, 7, 64, 480, 6000, 60000 }) check(fresh(s, chord, 60000, block) == out, "the same for any block size");
    s.order = Order::down; check(pitches(fresh(s, chord, 24000)) == V { 67, 64, 60, 67 }, "down");
    s.order = Order::upDown; check(pitches(fresh(s, chord, 36000)) == V { 60, 64, 67, 64, 60, 64 }, "up and down"); s.order = Order::downUp; check(pitches(fresh(s, chord, 30000)) == V { 67, 64, 60, 64, 67 }, "down and up");
    s.order = Order::played; check(pitches(fresh(s, chord, 18000)) == V { 60, 67, 64 }, "as played"); s.order = Order::chord; check(pitches(fresh(s, chord, 6000)).size() == 3, "chord"); balanced(fresh(s, chord, 60000));
    s.order = Order::up; s.octaves = 2; check(pitches(fresh(s, chord, 42000)) == V { 60, 64, 67, 72, 76, 79, 60 }, "octaves"); s.octaves = 1;
    s.swing = .5; check(times(fresh(s, chord, 24000)) == std::vector<long long> { 0, 9000, 12000, 21000 }, "swing"); s.swing = 0;
    s.rate = 1.0 / 3; check(times(fresh(s, chord, 24000)) == std::vector<long long> { 0, 8000, 16000 }, "triplets"); s.rate = .25;
    s.pattern.steps[1].on = false; s.pattern.steps[2].repeats = 3; s.pattern.steps[3].shift = 12;
    out = fresh(s, chord, 24000); check(pitches(out) == V { 60, 64, 64, 64, 79 } && times(out) == std::vector<long long> { 0, 12000, 14000, 16000, 18000 }, "rest, repeats and shift"); s.pattern = {}; s.pattern.length = 4;
    s.pattern.steps[0].gate = 200; s.pattern.steps[0].velocity = 50; out = fresh(s, chord, 60000); check(out[0].b == 50 && out[1].status == 0x90 && out[2].status == 0x80 && out[2].a == 64, "long steps overlap"); balanced(out);
    const std::vector<In> one { { 0, 0x90, 60, 100 }, { 48000, 0x80, 60, 0 } }; out = fresh(s, one, 60000); check(out[1] == Out({ 6000, 0x80, 60, 0 }) && out[2] == Out({ 6000, 0x90, 60, 100 }), "a repeated note stops first"); balanced(out); s.pattern = {}; s.pattern.length = 4;
}
static void conditionTests() {
    Settings s; s.pattern.length = 2; s.pattern.steps[1].every = 3; s.pattern.steps[1].turn = 2;
    const std::vector<In> one { { 0, 0x90, 60, 100 } };
    check(times(fresh(s, one, 72000)) == std::vector<long long> { 0, 12000, 18000, 24000, 36000, 48000, 54000, 60000 }, "every third time"); s.pattern = {}; s.pattern.length = 1; s.pattern.steps[0].chance = 30;
    const auto all = times(fresh(s, one, 24000LL * 1000)); check(all.size() > 1080 && all.size() < 1320, "30% of 4000");
    // Starting later in the song gives the same notes.
    Settings r; r.order = Order::random; r.pattern.length = 5; r.pattern.steps[2].chance = 50; r.pattern.steps[3].on = false; r.pattern.steps[1].every = 2; r.octaves = 3;
    auto whole = fresh(r, chord, 48000); const std::vector<In> held { { 0, 0x90, 60, 100 }, { 0, 0x90, 67, 80 }, { 0, 0x90, 64, 90 } }; const auto later = fresh(r, held, 24000, 512, true, 1);
    std::vector<std::pair<long long, int>> a, b; for (auto& o : whole) if ((o.status & 0xf0) == 0x90 && o.at >= 24000) a.push_back({ o.at - 24000, o.a }); for (auto& o : later) if ((o.status & 0xf0) == 0x90) b.push_back({ o.at, o.a }); check(a == b && !a.empty(), "the same from any bar");
}
static void timingTests() {
    Settings s; s.pattern.length = 4;
    // Late, but close enough for the step it was meant for; and too late for it.
    check(times(fresh(s, { { 1000, 0x90, 60, 100 } }, 12000)) == std::vector<long long> { 1000, 6000 }, "a late note is caught"); check(times(fresh(s, { { 3000, 0x90, 60, 100 } }, 12000)) == std::vector<long long> { 6000 }, "a very late one waits");
    s.order = Order::chord; check(times(fresh(s, { { 200, 0x90, 60, 100 }, { 500, 0x90, 64, 100 } }, 6000)) == std::vector<long long> { 200, 500 }, "a loose chord"); s.order = Order::up;
    s.followSong = false; check(times(fresh(s, { { 2000, 0x90, 60, 100 } }, 12000)) == std::vector<long long> { 2000, 8000 }, "from the first note"); check(times(fresh(s, { { 2000, 0x90, 60, 100 } }, 12000, 512, false)) == std::vector<long long> { 2000, 8000 }, "when stopped"); s.followSong = true;
    check(times(fresh(s, { { 2000, 0x90, 60, 100 } }, 12000, 512, false)) == std::vector<long long> { 2000, 8000 }, "following the song, when stopped");
    // A change of chord on the beat: no step from the old chord
    check(pitches(fresh(s, { { 0, 0x90, 60, 100 }, { 12000, 0x80, 60, 0 }, { 12000, 0x90, 72, 100 }, { 24000, 0x80, 72, 0 } }, 30000)) == V { 60, 60, 72, 72 }, "chords change cleanly");
    // Looping and stopping leave nothing sounding.
    s.pattern.steps[0].gate = 200; Engine e; e.prepare(48000); auto out = run(e, s, { { 0, 0x90, 60, 100 } }, 24500); auto more = run(e, s, {}, 24000, 512, true, 0, 24500); out.insert(out.end(), more.begin(), more.end()); more = run(e, s, { { 0, 0x80, 60, 0 } }, 4800, 512, false, 0, 48500); out.insert(out.end(), more.begin(), more.end()); balanced(out);
    // The host's position is a little out in every block.
    Engine j; j.prepare(48000); std::mt19937 rng(1); std::vector<long long> at; const Event on { 0, 0x90, 60, 100 }; for (int i = 0; i < 4000; ++i) j.process(s, { true, i * 60 / 24000.0 + (int(rng() % 200) - 100) * 1e-9, 120 }, &on, i == 0 ? 1 : 0, 60, [&](int t, int st, int, int) { if (st == 0x90) at.push_back(i * 60 + t); });
    check(at.size() == 40, "no step lost or doubled"); for (size_t i = 0; i < at.size(); ++i) check(std::abs(at[i] - (long long)i * 6000) <= 1, "steady");
}
static void holdTests() {
    Settings s; s.pattern.length = 4; s.latch = true;
    auto out = fresh(s, { { 0, 0x90, 60, 100 }, { 3000, 0x80, 60, 0 }, { 20000, 0x90, 72, 100 }, { 21000, 0x90, 76, 100 }, { 22000, 0x80, 72, 0 }, { 22000, 0x80, 76, 0 } }, 36000); check(pitches(out) == V { 60, 60, 60, 60, 72, 76 } || pitches(out) == V { 60, 60, 60, 60, 76, 72 }, "latch, then a new chord"); balanced(out, false);
    Engine e; e.prepare(48000); run(e, s, { { 0, 0x90, 60, 100 }, { 3000, 0x80, 60, 0 } }, 12000); check(e.heldNotes() == 1, "latched"); s.latch = false; run(e, s, {}, 512, 512, true, .5); check(e.heldNotes() == 0, "unlatched");
    out = fresh(s, { { 0, 0xb0, 64, 127 }, { 0, 0x90, 60, 100 }, { 3000, 0x80, 60, 0 }, { 14000, 0xb0, 64, 0 } }, 36000); check(pitches(out) == V { 60, 60, 60 }, "the pedal holds"); for (auto& o : out) check(o.status != 0xb0, "and isn't passed on");
}
static void passTests() {
    Settings s; s.arp = false; s.snap = true; s.scale = { 0, scales[0].mask };
    auto out = fresh(s, { { 0, 0x90, 61, 100 }, { 10, 0x90, 60, 90 }, { 20, 0xe0, 1, 64 }, { 30, 0xb0, 64, 127 }, { 100, 0x80, 61, 0 }, { 200, 0x80, 60, 0 } }, 512);
    check(out == std::vector<Out> { { 0, 0x90, 60, 100 }, { 10, 0x80, 60, 0 }, { 10, 0x90, 60, 90 }, { 20, 0xe0, 1, 64 }, { 30, 0xb0, 64, 127 }, { 200, 0x80, 60, 0 } }, "two keys on one note"); s.how = Snap::drop; check(pitches(fresh(s, { { 0, 0x90, 61, 100 }, { 5, 0x80, 61, 0 }, { 6, 0x90, 62, 1 } }, 512)) == V { 62 }, "left out");
    // The scale changing under a held note must not leave it sounding.
    s.how = Snap::up; Engine e; e.prepare(48000); out = run(e, s, { { 0, 0x90, 61, 100 } }, 512); s.scale = { 1, scales[0].mask }; auto more = run(e, s, { { 0, 0x80, 61, 0 } }, 512, 512, true, 512 / 24000.0); out.insert(out.end(), more.begin(), more.end()); check(out.back() == Out({ 0, 0x80, 62, 0 }), "released as it was played");
    s.arp = true; s.scale = { 0, scales[0].mask }; s.pattern.length = 3; s.pattern.steps[1].shift = 2; s.pattern.steps[2].shift = -1; check(pitches(fresh(s, { { 0, 0x90, 60, 100 } }, 18000)) == V { 60, 64, 59 }, "steps move along the scale");
}
// Anything at all: every note that starts must stop, whatever changes on the way.
static void stormTests() {
    std::mt19937 rng(7); const auto pick = [&](int n) { return int(rng() % unsigned(n)); };
    for (int trial = 0; trial < 300; ++trial) {
        Engine e; e.prepare(48000); Settings s; std::vector<Out> out; double beat = 0; bool playing = true; long long t = 0;
        for (int b = 0; b < 200; ++b) {
            if (pick(12) == 0) { s.arp = pick(4) != 0; s.latch = pick(3) == 0; s.followSong = pick(2) != 0; s.order = Order(pick(7)); s.octaves = 1 + pick(4); s.rate = 1.0 / (1 + pick(16)); s.swing = pick(6) * .1; s.gate = .1 + pick(20) * .1; s.snap = pick(2) != 0; s.scale = { pick(12), scales[size_t(pick(scaleCount))].mask }; s.how = Snap(pick(4)); s.pattern.length = 1 + pick(32);
                for (auto& p : s.pattern.steps) { p.on = pick(4) != 0; p.gate = 5 + pick(196); p.shift = pick(25) - 12; p.repeats = 1 + pick(8); p.chance = pick(101); p.every = 1 + pick(8); p.turn = 1 + pick(p.every); p.velocity = 1 + pick(200); } }
            if (pick(30) == 0) playing = !playing; if (pick(30) == 0) beat = pick(64) * .5 - 4;
            std::vector<Event> in; const int size = 1 + pick(2048); for (int n = pick(4); --n >= 0;) in.push_back({ pick(size), std::uint8_t((pick(2) ? 0x90 : 0x80) | pick(2)), std::uint8_t(pick(128)), std::uint8_t(pick(128)) }); if (pick(20) == 0) in.push_back({ size - 1, 0xb0, 64, std::uint8_t(pick(128)) });
            std::sort(in.begin(), in.end(), [](auto& a, auto& c) { return a.at < c.at; }); int last = 0;
            e.process(s, { playing, beat, 60.0 + pick(120) }, in.data(), int(in.size()), size, [&](int at, int st, int a, int c) { check(at >= last && at < size && a < 128 && c < 128, "well formed"); last = at; out.push_back({ t + at, st, a, c }); }); t += size; if (playing) beat += size * 120.0 / 60 / 48000;
        }
        e.process(s, { playing, beat, 120 }, std::array<Event, 1> { Event { 0, 0xb0, 123, 0 } }.data(), 1, 64, [&](int at, int st, int a, int c) { out.push_back({ t + at, st, a, c }); }); balanced(out);
    }
}
// The whole chain, with the arpeggio off unless a test turns it on.
static ChainSettings plain() { ChainSettings s; s.arp.arp = false; s.key = { 0, scales[0].mask }; return s; }
static std::vector<Out> through(Chain& c, const ChainSettings& s, const std::vector<In>& in, long long length, int block = 512, bool playing = true, double beat = 0) {
    std::vector<Out> out; size_t n = 0;
    for (long long t = 0; t < length; t += block) {
        const int size = int(std::min<long long>(block, length - t)); std::vector<Event> events; int last = 0;
        for (; n < in.size() && in[n].at < t + size; ++n) events.push_back({ int(in[n].at - t), std::uint8_t(in[n].status), std::uint8_t(in[n].a), std::uint8_t(in[n].b) });
        const double b = beat + double(t) / 24000; c.process(s, { playing, b, 120 }, std::floor(b / 4) * 4, 4, events.data(), int(events.size()), size, [&](int at, int st, int x, int y) { check(at >= last && at < size, "chain in order"); last = at; out.push_back({ t + at, st, x, y }); });
    }
    return out;
}
static std::vector<Out> chained(const ChainSettings& s, const std::vector<In>& in, long long length, int block = 512, bool playing = true, double beat = 0) { Chain c; c.prepare(48000); return through(c, s, in, length, block, playing, beat); }
static const std::vector<In> single { { 100, 0x90, 60, 100 }, { 12100, 0x80, 60, 0 } };
static void chainTests() {
    std::vector<long long> t3;
    auto s = plain();
    check(chained(s, single, 24000) == std::vector<Out> { { 100, 0x90, 60, 100 }, { 12100, 0x80, 60, 0 } }, "nothing on, nothing changed");
    s.chord = true; s.voices = { 2, 4, 6 }; s.added = 50; auto out = chained(s, single, 24000); check(pitches(out) == V { 60, 64, 67, 71 } && out[0].b == 100 && out[1].b == 50, "a seventh, in the scale"); balanced(out);
    check(pitches(chained(s, { { 0, 0x90, 62, 100 } }, 512)) == V { 62, 65, 69, 72 }, "minor on the second"); s.invert = 1; check(pitches(chained(s, single, 512)) == V { 64, 67, 71, 72 }, "inverted"); s.invert = 0;
    s.inScale = false; s.voices = { 4, 7, -12 }; check(pitches(chained(s, single, 512)) == V { 48, 60, 64, 67 }, "semitones"); s.voices = { 12 }; check(pitches(chained(s, { { 0, 0x90, 120, 100 } }, 512)) == V { 120 }, "off the top");
    // Two keys share a note: it lasts until both are let go.
    s.voices = { 4 }; out = chained(s, { { 0, 0x90, 60, 100 }, { 100, 0x90, 64, 100 }, { 200, 0x80, 60, 0 }, { 300, 0x80, 64, 0 } }, 512); balanced(out); check(out.back().at == 300 && std::none_of(out.begin(), out.end(), [](auto& o) { return o.at == 200 && o.a == 64; }), "shared notes");
    // Changing the chord while a key is down
    { Chain c; c.prepare(48000); out = through(c, s, { { 0, 0x90, 60, 100 } }, 512); s.voices = { 7 }; auto more = through(c, s, { { 0, 0x80, 60, 0 } }, 512, 512, true, 512 / 24000.0); out.insert(out.end(), more.begin(), more.end()); balanced(out); }
    s.voices = { 4, 7 }; s.arp.arp = true; check(pitches(chained(s, { { 0, 0x90, 60, 100 } }, 24000)) == V { 60, 64, 67, 60 }, "a chord through the arpeggio"); s.arp.arp = false;
    // Strum
    s.added = 100; s.strum = true; s.gap = .01; s.fade = 50; out = chained(s, single, 24000); check(times(out) == std::vector<long long> { 100, 580, 1060 } && out[0].b == 100 && out[1].b == 75 && out[2].b == 50 && out.back().at == 13060, "strum up, each as long as played"); balanced(out);
    for (int block : { 1, 33, 480, 24000 }) check(chained(s, single, 24000, block) == out, "strum for any block size");
    s.way = ChainSettings::Way::down; check(pitches(chained(s, single, 24000)) == V { 67, 64, 60 }, "strum down"); s.way = ChainSettings::Way::alternate; check(pitches(chained(s, { { 0, 0x90, 60, 100 }, { 6000, 0x80, 60, 0 }, { 12000, 0x90, 60, 100 }, { 18000, 0x80, 60, 0 } }, 24000)) == V { 60, 64, 67, 67, 64, 60 }, "up on the beat, down off it");
    out = chained(s, { { 0, 0x90, 60, 100 }, { 50, 0x80, 60, 0 } }, 4800); balanced(out); check(pitches(out).size() == 3, "shorter than the strum");
    // Played by hand: never quite together
    s = plain(); s.strum = true; s.gap = .05;
    out = chained(s, { { 0, 0x90, 60, 100 }, { 1, 0x90, 67, 100 }, { 300, 0x90, 64, 100 }, { 9000, 0x80, 60, 0 }, { 9001, 0x80, 64, 0 }, { 9002, 0x80, 67, 0 } }, 24000); balanced(out);
    check(pitches(out) == V { 60, 64, 67 } && times(out) == std::vector<long long> { 0, 2400, 4800 }, "a loose chord, in order");
    for (int block : { 1, 77, 4096 }) check(chained(s, { { 0, 0x90, 60, 100 }, { 1, 0x90, 67, 100 }, { 300, 0x90, 64, 100 }, { 9000, 0x80, 60, 0 }, { 9001, 0x80, 64, 0 }, { 9002, 0x80, 67, 0 } }, 24000, block) == out, "loose, any block size");
    check(times(chained(s, { { 0, 0x90, 67, 100 }, { 240, 0x90, 60, 100 }, { 480, 0x90, 64, 100 } }, 24000)) == std::vector<long long> { 0, 2400, 4800 }, "the first one never waits");
    check(times(chained(s, { { 0, 0x90, 60, 100 }, { 6000, 0x90, 62, 100 }, { 12000, 0x90, 64, 100 } }, 24000)) == std::vector<long long> { 0, 6000, 12000 }, "a tune isn't a chord");
    s.gap = .001; check(times(chained(s, { { 0, 0x90, 60, 100 }, { 960, 0x90, 64, 100 } }, 24000)) == std::vector<long long> { 0, 960 }, "never before it is played");
    s.gap = .05; s.fade = 50; out = chained(s, { { 0, 0x90, 60, 100 }, { 10, 0x90, 64, 100 }, { 20, 0x90, 67, 100 } }, 24000); check(out[0].b == 100 && out[1].b == 75 && out[2].b == 50, "a loose chord fades"); s.fade = 0;
    s.echo = true; s.echoes = 1; s.echoBeats = 1; check(times(chained(s, { { 0, 0x90, 60, 100 }, { 10, 0x90, 64, 100 } }, 96000)) == std::vector<long long> { 0, 2400, 24000, 26400 }, "echoes are strummed too"); s.echo = false;
    s.way = ChainSettings::Way::alternate; const std::vector<In> twice { { 0, 0x90, 60, 100 }, { 0, 0x90, 64, 100 }, { 9000, 0x80, 60, 0 }, { 9000, 0x80, 64, 0 }, { 20000, 0x90, 60, 100 }, { 20000, 0x90, 64, 100 } }; check(pitches(chained(s, twice, 48000, 512, false)) == V { 60, 64, 64, 60 }, "takes turns when stopped");
    s = plain(); s.strum = true; s.gap = .01; s.arp.arp = true; s.arp.order = Order::chord; s.arp.rate = .25; t3 = times(chained(s, { { 0, 0x90, 60, 100 }, { 0, 0x90, 64, 100 } }, 12000)); check(t3 == std::vector<long long> { 0, 480, 6000, 6480 }, "the arpeggio's chords");
}
static void echoTests() {
    auto s = plain(); s.echo = true; s.echoBeats = .25; s.echoes = 3; s.keep = 50;
    auto out = chained(s, { { 0, 0x90, 60, 100 }, { 3000, 0x80, 60, 0 } }, 48000); check(times(out) == std::vector<long long> { 0, 6000, 12000, 18000 } && out[2].b == 50 && out[4].b == 25 && out[6].b == 13 && out[3].at == 9000, "echoes"); balanced(out);
    out = chained(s, single, 48000); balanced(out); check(pitches(out).size() == 4 && out.back().at == 30100, "echoes over a held note");
    s.echoShift = 7; check(pitches(chained(s, single, 48000)) == V { 60, 67, 74, 81 }, "rising in semitones"); s.arp.snap = true; s.arp.scale = s.key; s.echoShift = 2; check(pitches(chained(s, single, 48000)) == V { 60, 64, 67, 71 }, "rising in the scale"); s.echoShift = 0;
    // Stopping cuts the echoes, looping doesn't.
    Chain c; c.prepare(48000); through(c, s, { { 0, 0x90, 60, 100 }, { 3000, 0x80, 60, 0 } }, 6000); out = through(c, s, {}, 24000, 512, true, 0); check(pitches(out).size() == 3, "echoes carry over a loop"); through(c, s, { { 0, 0x90, 60, 100 } }, 3000); out = through(c, s, {}, 24000, 512, false); check(pitches(out).empty() && out.size() == 1, "and end when stopped");
}
static void chanceTests() {
    auto s = plain(); s.chance = true; s.odds = 40; std::vector<In> in; for (int i = 0; i < 2000; ++i) for (int p : { 60, 64, 67 }) in.push_back({ i * 6000LL, 0x90, p, 100 }); for (int i = 0; i < 2000; ++i) for (int p : { 60, 64, 67 }) in.push_back({ i * 6000LL + 3000, 0x80, p, 0 }); std::stable_sort(in.begin(), in.end(), [](auto& a, auto& b) { return a.at < b.at; });
    auto out = chained(s, in, 12000000, 6000); auto t = times(out); check(t.size() > 2220 && t.size() < 2580 && t.size() % 3 == 0, "40%, whole chords"); balanced(out); check(chained(s, in, 12000000, 1000) == out, "the same each time");
    s.together = false; t = times(chained(s, in, 12000000, 6000)); int alone = 0; for (size_t i = 0; i < t.size(); ++i) alone += (i == 0 || t[i - 1] != t[i]) && (i + 1 == t.size() || t[i + 1] != t[i]); check(alone > 500, "each note for itself"); s.together = true;
    s.odds = 100; s.bars = 4; s.barsOn = 0b0101; std::vector<In> bars; for (int i = 0; i < 8; ++i) { bars.push_back({ i * 96000LL, 0x90, 60, 100 }); bars.push_back({ i * 96000LL + 50000, 0x80, 60, 0 }); } check(times(chained(s, bars, 768000)) == std::vector<long long> { 0, 192000, 384000, 576000 }, "only in some bars");
    s.bars = 1; s.vary = 50; int low = 127, high = 0; for (auto& o : chained(s, in, 1200000)) if (o.status == 0x90) { low = std::min(low, o.b); high = std::max(high, o.b); } check(low >= 50 && low < 60 && high <= 127 && high > 120, "varied velocity"); s.odds = 0; check(pitches(chained(s, in, 48000)).empty(), "never");
}
static void chainStorm() {
    std::mt19937 rng(11); const auto pick = [&](int n) { return int(rng() % unsigned(n)); };
    for (int trial = 0; trial < 200; ++trial) {
        Chain c; c.prepare(48000); auto s = plain(); std::vector<Out> out; double beat = 0; bool playing = true; long long t = 0;
        for (int b = 0; b < 200; ++b) {
            if (pick(10) == 0) { s.arp.arp = pick(2) != 0; s.arp.latch = pick(3) == 0; s.arp.order = Order(pick(7)); s.arp.rate = 1.0 / (1 + pick(16)); s.arp.snap = pick(2) != 0; s.arp.scale = s.key = { pick(12), scales[size_t(pick(scaleCount))].mask }; s.arp.how = Snap(pick(4)); s.chance = pick(3) == 0; s.odds = pick(101); s.bars = 1 + pick(8); s.barsOn = unsigned(pick(256)); s.vary = pick(101); s.together = pick(2) != 0;
                s.chord = pick(2) != 0; s.inScale = pick(2) != 0; for (auto& v : s.voices) v = pick(49) - 24; s.invert = pick(6); s.added = 1 + pick(200); s.strum = pick(2) != 0; s.way = ChainSettings::Way(pick(3)); s.gap = pick(200) * .001; s.fade = pick(101); s.echo = pick(2) != 0; s.echoBeats = 1.0 / (1 + pick(16)); s.echoes = 1 + pick(8); s.keep = 10 + pick(91); s.echoShift = pick(25) - 12; }
            if (pick(30) == 0) playing = !playing; if (pick(30) == 0) beat = pick(64) * .5 - 4;
            std::vector<Event> in; const int size = 1 + pick(2048); for (int n = pick(5); --n >= 0;) in.push_back({ pick(size), std::uint8_t((pick(2) ? 0x90 : 0x80) | pick(2)), std::uint8_t(pick(128)), std::uint8_t(pick(128)) });
            std::sort(in.begin(), in.end(), [](auto& a, auto& d) { return a.at < d.at; }); int last = 0;
            c.process(s, { playing, beat, 60.0 + pick(120) }, std::floor(beat / 3) * 3, 3, in.data(), int(in.size()), size, [&](int at, int st, int a, int d) { check(at >= last && at < size && a < 128 && d < 128, "well formed"); last = at; out.push_back({ t + at, st, a, d }); }); t += size; if (playing) beat += size * 120.0 / 60 / 48000;
        }
        const Event stop { 0, 0xb0, 123, 0 }; c.process(s, { playing, beat, 120 }, 0, 4, &stop, 1, 64, [&](int at, int st, int a, int d) { out.push_back({ t + at, st, a, d }); }); balanced(out);
    }
}
int main() {
    const RoundsToZero likeAnAudioThread; chainTests(); echoTests(); chanceTests(); chainStorm(); scaleTests(); arpTests(); conditionTests(); timingTests(); holdTests(); passTests(); stormTests(); std::cout << checks << " checks passed\n"; }
