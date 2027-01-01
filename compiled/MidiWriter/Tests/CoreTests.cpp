#include "../Core/Heard.h"
#include "../../Shared/Denormals.h"
#include <iostream>
#include <random>
using namespace writer;
static int checks = 0;
static void check(bool ok, const char* what) { ++checks; if (!ok) { std::cerr << "FAILED: " << what << '\n'; std::exit(1); } }
static bool near(double a, double b) { return std::abs(a - b) < 1e-6; }
static void play(Heard& h, double from, double to, std::vector<Message> events, double block = .1) {
    size_t n = 0;
    for (int i = 0; from + i * block < to - 1e-9; ++i) {
        const double a = from + i * block, b = std::min(to, a + block);
        h.add({ a, b });
        for (; n < events.size() && events[n].at < b - 1e-9; ++n) h.add(events[n]);
    }
}
static Message on(double at, int p, int v = 100, int ch = 0) { return { at, 0, Message::event, std::uint8_t(0x90 | ch), std::uint8_t(p), std::uint8_t(v) }; }
static Message off(double at, int p, int ch = 0) { return { at, 0, Message::event, std::uint8_t(0x80 | ch), std::uint8_t(p), 0 }; }
int main() {
    RoundsToZero rounding;
    { // plain notes, a chord, an unfinished one
        Heard h; play(h, 0, 4, { on(0, 60), on(1, 64), on(1, 67, 90, 3), off(1, 60), off(2, 64), off(2.5, 67, 3), on(3, 72) }); h.add({ 0, 0, Message::stop });
        const auto g = gather(h.passes(), { 0, 4 });
        check(g.missing.empty() && g.part.notes.size() == 4, "four notes"); check(near(g.part.notes[0].start, 0) && near(g.part.notes[0].end, 1) && g.part.notes[0].pitch == 60 && g.part.notes[0].velocity == 100, "the first"); check(g.part.notes[2].channel == 3 && g.part.notes[2].velocity == 90 && near(g.part.notes[2].end, 2.5), "its channel"); check(near(g.part.notes[3].end, 4), "the stop ends it");
    }
    { // a note struck twice, and a stray end
        Heard h; play(h, 0, 4, { off(0, 60), on(0, 60, 80), on(1, 60, 90), off(1.5, 60), off(2, 60), on(3, 60, 0) });
        const auto g = gather(h.passes(), { 0, 4 }); check(g.part.notes.size() == 2 && near(g.part.notes[0].end, 1) && near(g.part.notes[1].end, 1.5), "struck twice");
    }
    { // all notes off, controllers, and others
        Heard h; play(h, 0, 2, { on(0, 60), { .5, 0, Message::event, 0xe0, 1, 70 }, { .5, 0, Message::event, 0xb0, 1, 99 }, { .6, 0, Message::event, 0xc2, 5, 0 }, { 1, 0, Message::event, 0xb0, 123, 0 }, { 1, 0, Message::event, 0xf8, 0, 0 }, off(1.5, 60) });
        const auto g = gather(h.passes(), { 0, 2 }); check(g.part.notes.size() == 1 && near(g.part.notes[0].end, 1), "all notes off"); check(g.part.controls.size() == 3 && g.part.controls[2].status == 0xc2, "controllers");
    }
    { // a loop: what was played last counts, and old passes go
        Heard h; for (int i = 0; i < 500; ++i) play(h, 4, 8, { on(4, 40 + i % 50), off(5, 40 + i % 50) });
        play(h, 4, 6, { on(5, 90), off(5.5, 90) });
        const auto all = h.passes(); check(all.size() == 2, "old passes go"); const auto g = gather(all, { 0, 12 });
        check(g.part.notes.size() == 1 && g.part.notes[0].pitch == 90, "the newest counts"); check(g.missing.size() == 2 && near(g.missing[0].to, 4) && near(g.missing[1].from, 8), "what wasn't played");
    }
    { // a note that still sounds, and one from before the span
        Heard h; play(h, 0, 3, { on(1, 60) }); auto g = gather(h.passes(), { 2, 8 }); check(g.part.notes.size() == 1 && near(g.part.notes[0].start, 2) && near(g.part.notes[0].end, 3), "still sounding"); check(g.missing.size() == 1 && near(g.missing[0].from, 3), "not there yet");
    }
    { // several items, one after another, touching and overlapping
        Heard h(true); play(h, 0, 2, { on(0, 60), off(1, 60) }); play(h, 2, 4, { on(2, 61), off(3, 61) }); play(h, 8, 9, { on(8, 62) }); play(h, 8, 10, { on(8.5, 63), off(9, 63) }); h.finish();
        const auto parts = sortOut(h.passes(), { { 0, 2 }, { 2, 4 }, { 8, 9 }, { 8, 10 }, { 20, 24 } });
        check(parts.size() == 5, "a part each"); const int want[] { 60, 61, 62, 63 }; for (size_t i = 0; i < 4; ++i) check(parts[i].notes.size() == 1 && parts[i].notes[0].pitch == want[i], "its own notes"); check(parts[4].empty(), "nothing for one that wasn't played");
    }
    { // the list REAPER gets
        Part p; p.notes = { { 4, 5, 0, 60, 100 }, { 4.5, 6, 0, 60, 90 }, { 5, 6, 1, 64, 1 } }; p.controls = { { 4, 0xb0, 1, 64 }, { 5, 0xd0, 30, 0 } }; tidy(p);
        const auto list = toList(p, [](double q) { return (q - 4) * 960; }, 1920); const auto events = midi::readList(list);
        check(near(p.notes[0].end, 4.5), "no overlaps"); check(events.size() == 9 && events.back().at == 1920 && events.back().bytes == std::string("\xb0\x7b\x00", 3), "it ends where the item does"); check(events[0].bytes[0] == char(0xb0), "controllers come before notes"); bool pressure = false; for (const auto& e : events) pressure = pressure || e.bytes.size() == 2; check(pressure, "two bytes for pressure");
        auto chosen = events; chosen[1].flags |= midi::chosen; check(stampOf(midi::writeList(chosen)) == stampOf(list), "selecting isn't a change"); chosen[1].bytes[1]++; check(stampOf(midi::writeList(chosen)) != stampOf(list), "a moved note is");
        check(midi::readList(toList({}, [](double q) { return q; }, 960)).size() == 1, "an empty part");
    }
    // Anything may come in. It must stay in order, without overlaps, and never hang.
    std::mt19937 random(5); const auto r = [&](int n) { return int(random() % unsigned(n)); };
    for (int round = 0; round < 400; ++round) {
        Heard h; double at = r(40) * .5;
        for (int i = 0; i < 600; ++i) {
            if (r(30) == 0) at = r(6) ? r(400) * .1 : (r(2) ? 1e300 : std::nan(""));
            if (r(60) == 0) h.add({ 0, 0, Message::stop });
            const double to = at + r(20) * .01; h.add({ at, to });
            for (int k = r(4); k > 0; --k) h.add({ at + r(25) * .01, 0, Message::event, std::uint8_t(random()), std::uint8_t(random()), std::uint8_t(random()) });
            at = to;
        }
        const Span s { r(20) * 1., 20. + r(20) }; const auto g = gather(h.passes(), s);
        std::array<double, 2048> end {}; double last = -1;
        for (const auto& n : g.part.notes) { auto& e = end[size_t(n.channel * 128 + n.pitch)]; check(n.start >= s.from - 1e-9 && n.end <= s.to + 1e-9 && n.end > n.start && n.start >= last && n.start >= e && n.velocity > 0, "tidy notes"); e = n.end; last = n.start; }
        for (size_t i = 1; i < g.missing.size(); ++i) check(g.missing[i].from > g.missing[i - 1].to, "tidy gaps");
    }
    std::cout << checks << " checks passed\n";
}
