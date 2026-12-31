#include "../Core/Engine.h"
#include <iostream>
#include <map>
using namespace rhythm; using chords::built;
static int failed = 0, passed_ = 0;
static void check(bool ok, const std::string& what) { if (ok) ++passed_; else { ++failed; std::cerr << "FAILED " << what << '\n'; } }
static Notes of(std::initializer_list<int> l) { Notes n; for (int p : l) n.add(p); return n; }
static std::string shape(int root, int type) { chords::Hands h; h.still = false; const auto v = voicesOf(chords::play(built(root, type), h), true, 0); std::string s; for (int f : v.frets) s += f < 0 ? "x" : std::to_string(f); return s; }

struct Player { // plays events in blocks, and remembers what came out in beats
    Engine e; Settings s; Patterns p {}; double tempo = 120, rate = 48000, bar = 4; std::vector<Note> notes; std::map<int, int> open; bool bad = false; double beat = 0; bool running = true;
    Player() { e.prepare(rate); }
    void run(double beats, std::vector<std::pair<double, Event>> events, int block = 512) {
        const double per = tempo / 60 / rate; long long total = std::llround(beats / per), done = 0; const double from = beat; size_t next = 0;
        std::stable_sort(events.begin(), events.end(), [](auto& a, auto& b) { return a.first < b.first; });
        while (done < total) {
            const int n = int(std::min<long long>(block, total - done)); std::vector<Event> now;
            for (; next < events.size(); ++next) { const long long at = std::llround((events[next].first - from) / per); if (at >= done + n && (done + n < total || at > total)) break; auto x = events[next].second; x.at = int(std::clamp(at - done, 0LL, (long long)n - 1)); now.push_back(x); }
            const double here = from + double(done) * per; Transport t { running, here, tempo, std::floor(here / bar + 1e-9) * bar, bar }; int last = 0;
            e.process(s, p, t, now.data(), int(now.size()), n, [&](int at, int status, int a, int b) {
                if (at < last || at >= n) { if (!bad) std::cerr << "order " << at << " " << last << " " << n << "\n"; bad = true; } last = at; const double when = here + at * per; const int kind = status & 0xf0, id = (status & 15) * 128 + a;
                if (kind == 0x90) { if (open.count(id)) { if (!bad) std::cerr << "double " << a << "\n"; bad = true; } open[id] = int(notes.size()); notes.push_back({ when, -1, status & 15, a, b }); }
                if (kind == 0x80) { if (!open.count(id)) { if (!bad) std::cerr << "off alone " << a << " ch " << (status & 15) << "\n"; bad = true; } else { notes[size_t(open[id])].end = when; open.erase(id); } }
            });
            done += n;
        }
        beat = from + beats;
    }
    std::string starts(int pitch) const { std::string r; for (const auto& n : notes) if (n.pitch == pitch) { char t[32]; std::snprintf(t, sizeof t, "%g ", std::round(n.start * 100) / 100); r += t; } return r; }
};
static std::vector<std::pair<double, Event>> chord(double at, double until, std::initializer_list<int> l, double spread = 0) { std::vector<std::pair<double, Event>> v; int i = 0; for (int p : l) { v.push_back({ at + spread * i++, { 0, 0x90, std::uint8_t(p), 100 } }); v.push_back({ until, { 0, 0x80, std::uint8_t(p), 0 } }); } return v; }
template <class T> static T join(T a, const T& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

int main() {
    // Shapes a guitarist would know
    const std::pair<std::string, std::string> shapes[] { { shape(0, 0), "x32010" }, { shape(9, 0), "x02220" }, { shape(7, 0), "320003" }, { shape(4, 0), "022100" }, { shape(2, 0), "xx0232" }, { shape(9, 1), "x02210" }, { shape(4, 1), "022000" }, { shape(2, 1), "xx0231" }, { shape(5, 0), "133211" }, { shape(6, 1), "244222" }, { shape(11, 1), "x24432" }, { shape(10, 0), "x13331" }, { shape(0, 1), "x35543" }, { shape(0, 10), "x32000" }, { shape(9, 11), "x02010" }, { shape(4, 9), "020100" }, { shape(2, 9), "xx0212" }, { shape(7, 9), "320001" }, { shape(0, 9), "x32310" }, { shape(5, 11), "131111" }, { shape(9, 9), "x02020" }, { shape(2, 11), "xx0211" }, { shape(4, 11), "020000" } };
    for (const auto& [got, want] : shapes) check(got == want, "shape " + want + ", got " + got);
    chords::Hands h; h.still = false;
    for (int root = 0; root < 12; ++root) for (int t = 0; t < chords::typeCount; ++t) {
        const auto held = chords::play(built(root, t), h); const auto v = voicesOf(held, true, 0); int fretted = 0, low = 99, high = 0; unsigned got = 0;
        for (int i = 0; i < 6; ++i) if (const int f = v.frets[size_t(i)]; f >= 0) { ++fretted; if (f) { low = std::min(low, f); high = std::max(high, f); } got |= 1u << (v.pitch[size_t(note1 - i)] % 12); }
        const unsigned missing = held.mask() & ~got; check(fretted >= 4 && high <= 13 && (high == 0 || high - low <= 4) && !(got & ~held.mask()) && std::popcount(missing) <= (std::popcount(held.mask()) > 4 ? 2 : 1), "playable " + chords::nameOf(built(root, t)) + " " + shape(root, t));
        const auto w = voicesOf(held, false, 0); check(w.every == held && w.pitch[note1] == held.pitch[0] && w.pitch[note6] >= 0 && w.pitch[bass] >= 28 && w.pitch[bass] < 40, "as played");
    }
    { const auto v = voicesOf(of({ 60, 64, 67 }), false, 0); check(v.pitch[bass] == 36 && v.pitch[fifth] == 43 && v.pitch[octave] == 48 && v.pitch[note4] == 72, "rows"); check(voicesOf(chords::play(built(11, chords::dim), h), false, 0).pitch[fifth] == 41, "a flat fifth"); check(voicesOf(of({ 50 }), true, 0).pitch[bass] == 38, "one note"); check(voicesOf({}, true, 0).every.count == 0, "none"); }
    { chords::Hands still; for (int root = 0; root < 12; ++root) for (int t : { 0, 1, 5, 9, 10, 11, 13 }) check(voicesOf(chords::play(built(root, t), still), false, 0).pitch[bass] % 12 == root, "the root of an inverted " + chords::nameOf(built(root, t)));
      check(voicesOf(of({ 48, 64, 67, 69 }), false, 0).pitch[bass] == 36, "a sixth, with its bass"); }
    // Patterns
    for (const auto& w : library) { const auto p = read(w.rate, w.rows); check(!p.empty() && (p.length == 8 || p.length == 16 || p.length == 12 || p.length == 6 || p.length == 4), std::string(w.name) + " " + std::to_string(p.length)); check(readSaved(write(p)) == p, std::string("saved ") + w.name); std::string_view t = w.rows; int size = -1; while (!t.empty()) { const auto e = t.find(' '); const auto x = t.substr(0, e); t = e == std::string_view::npos ? "" : t.substr(e + 1); if (size >= 0 && int(x.size()) != size) check(false, std::string(w.name) + " has uneven rows"); size = int(x.size()); } }
    for (const char* junk : { "", "=", "A:", "Q:xxxx", "A:xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx =99,5,-7,99999", "A:---- =1,,,,", ":::: :: =a" }) { auto p = readSaved(junk); check(p.length >= 1 && p.length <= maxSteps && p.rate < rateCount, "junk"); }
    { Pattern p; p.put(0, 0, 8); p.put(0, 4, 2); check(p.steps[0].rows[0].length == 4 && p.blockAt(0, 5) == 4 && p.blockAt(0, 6) == -1 && p.blockAt(0, 3) == 0, "drawing"); p.put(0, 2, 30); check(p.steps[2].rows[0].length == 14 && !p.steps[4].rows[0].length, "over another"); }
    // Playing
    const auto quarter = read(5, "A:xxxx"), whole = read(5, "A:x---"), eighths = read(0, "R:xxxxxxxx"), strum = read(0, "A:x-x-x-x- S:d.u.....");
    { Player x; x.p[0] = quarter; x.run(8, join(chord(0, 4, { 60, 64, 67 }), chord(4, 8, { 57, 60, 64 }))); check(x.starts(60) == "0 1 2 3 4 5 6 7 " && x.starts(67) == "0 1 2 3 " && x.starts(57) == "4 5 6 7 ", "a chord on every beat: " + x.starts(60)); check(!x.bad && x.open.empty(), "clean"); check(std::abs(x.notes[0].start) < 1e-4, "on time"); }
    { Player x; x.p[0] = whole; x.run(8, join(chord(0, 2, { 60, 64, 67 }), chord(2, 4, { 57, 60, 64 }))); check(x.starts(67) == "0 " && x.starts(57) == "2 " && x.starts(60) == "0 2 ", "a new chord in the middle of a long block: " + x.starts(57)); }
    for (double off : { -.0001, 0., .0001, .02 }) { Player x; x.p[0] = whole; x.run(4, join(chord(0, 3 + off, { 60, 64, 67 }), chord(3 + off, 4, { 57, 60, 64 }))); check(x.notes.size() == 6, "a chord with a beat left, give or take"); }
    for (double off : { -.00005, 0., .00005 }) { Player x; x.bar = 3; x.s.fillEvery = 2; x.p[0] = read(5, "R:x---"); x.p[1] = read(3, "A:x......"); // four beats in 3/4: its note from 4 is still on at the bar on 6
        x.beat = 3; x.run(6, join(chord(3, 6 + off, { 60, 64, 67 }), chord(6 + off, 9, { 57, 60, 64 }))); check(x.starts(33) == "6 8 ", "after a fill, with a chord a sample early or late: " + x.starts(33)); }
    { Player x; x.p[0] = quarter; auto ev = join(chord(0, 2.2, { 60, 64, 67 }), chord(2, 4, { 57 })); ev = join(ev, chord(2.03, 4, { 62, 65 })); x.run(4, ev); check(x.starts(57) == "2 3 " && x.starts(65) == "2.05 3 " && x.starts(64).find("3") == std::string::npos, "one chord, its first note on the beat: " + x.starts(57) + "| " + x.starts(65)); }
    { Player x; x.p[0] = quarter; x.run(4, chord(1.05, 3.9, { 60, 64, 67 }, .005)); check(x.starts(60) == "1.07 2 3 " && x.starts(67) == "1.07 2 3 ", "played a little late, by hand: " + x.starts(60) + x.starts(67)); }
    { Player x; x.p[0] = quarter; x.run(4, chord(.97, 3.9, { 60, 64, 67 }, .005)); check(x.starts(60) == "1 2 3 ", "a little early: " + x.starts(60)); }
    { Player x; x.p[0] = read(0, "A:x.x.x.x."); x.run(4, chord(1.3, 3.9, { 60, 64, 67 })); check(x.starts(60) == "2 3 ", "too late waits for the next: " + x.starts(60)); }
    { Player x; x.p[0] = strum; x.s.strum = .03; x.run(2, chord(0, 4, { 60, 64, 67 })); check(x.notes.size() == 6 && x.notes[0].pitch == 60 && x.notes[2].pitch == 67 && x.notes[2].start > .03 && x.notes[2].start < .05 && x.notes[3].pitch == 67 && x.notes[5].pitch == 60, "down, then up"); }
    { Player x; x.p[0] = strum; x.s.guitar = true; x.run(2, chord(0, 4, { 60, 64, 67 })); check(x.notes.size() == 9 && x.notes[0].pitch == 48 && x.notes[4].pitch == 64 && x.notes[5].pitch == 64 && x.notes[8].pitch == 52, "a guitar, C, with four strings up"); }
    { Player x; x.p[0] = read(0, "1:x------- 2:x------- 5:..x-----"); x.s.guitar = true; x.run(4, chord(0, 4, { 57, 60, 64 })); check(x.notes.size() == 2 && x.notes[0].pitch == 45 && x.notes[1].pitch == 60, "the thumb finds the lowest string, once"); }
    { Player x; x.p[0] = quarter; x.run(4, join(chord(0, 2.1, { 60, 64, 67 }), chord(2, 4, { 65, 69, 72 }))); check(x.starts(60) == "0 1 " && x.starts(65) == "2 3 " && x.starts(72) == "2 3 ", "overlapping chords don't mix: " + x.starts(60) + "| " + x.starts(65)); }
    { Player x; x.p[0] = quarter; x.s.guitar = true; auto ev = chord(0, 5, { 60, 64, 67 }); ev[1].first = 1.98; ev[3].first = 2.02; ev[5].first = 2.01; x.run(4, ev); check(x.starts(48) == "0 1 2 " , "lifting fingers one by one: " + x.starts(48)); check(x.open.empty(), "and all stops"); }
    { Player x; x.p[0] = eighths; x.s.swing = .33; x.run(1, chord(0, 4, { 60, 64, 67 })); check(x.starts(36) == "0 0.67 ", "swing: " + x.starts(36)); }
    { Player x; x.p[0] = quarter; x.p[1] = eighths; x.s.fillEvery = 4; x.run(20, chord(0, 20, { 60, 64, 67 })); check(x.starts(36) == "12 12.5 13 13.5 14 14.5 15 15.5 ", "a fill in the 4th bar: " + x.starts(36)); check(x.starts(60) == "0 1 2 3 4 5 6 7 8 9 10 11 16 17 18 19 ", "around it: " + x.starts(60)); }
    { Player x; x.p[0] = quarter; x.p[1] = eighths; x.s.keysFrom = 24; auto ev = chord(0, 8, { 60, 64, 67 }); ev = join(ev, chord(2, 2.2, { 25 })); ev = join(ev, chord(3, 3.2, { 24 })); x.run(4, ev); check(x.starts(60) == "0 1 3 " && x.starts(36) == "2 2.5 " && x.starts(25).empty(), "keys choose the pattern: " + x.starts(60) + "| " + x.starts(36)); x.s.pattern = 1; x.run(1, {}); check(x.e.keyed() < 0 && x.starts(36) == "2 2.5 4 4.5 ", "until it is chosen another way"); }
    { Player x; x.p[0] = read(1, "R:x.........x."); x.bar = 3; x.run(6, chord(0, 6, { 60, 64, 67 })); check(x.starts(36) == "0 2.5 3 5.5 ", "three four: " + x.starts(36)); }
    { Player x; x.p[0] = read(0, "R:x..x...."); x.s.withChord = true; x.run(4, chord(1.3, 4, { 60, 64, 67 })); check(x.starts(36).substr(0, 9) == "1.32 2.8 ", "starts with the chord: " + x.starts(36)); }
    { Player x; x.running = false; x.p[0] = eighths; x.run(3, chord(.7, 2.1, { 60, 64, 67 })); check(x.starts(36) == "0.72 1.2 1.7 ", "while stopped: " + x.starts(36)); check(x.open.empty() && !x.bad, "ends"); }
    { Player x; x.p[0] = quarter; x.s.latch = true; x.run(4, chord(0, .5, { 60, 64, 67 })); check(x.starts(60) == "0 1 2 3 ", "latched"); x.running = false; x.run(2, {}); check(x.starts(60) == "0 1 2 3 " && x.open.empty(), "until the song stops: " + x.starts(60)); }
    { Player x; x.p[0] = quarter; x.s.channel = 0; std::vector<std::pair<double, Event>> ev { { .1, { 0, 0x92, 80, 90 } }, { .3, { 0, 0xb0, 1, 5 } }, { .9, { 0, 0x82, 80, 0 } } }; x.run(1, ev); check(x.notes.size() == 1 && x.notes[0].channel == 2 && x.open.empty(), "another channel passes"); x.s.on = false; x.run(1, chord(1.1, 1.9, { 60 })); check(x.starts(60) == "1.1 " && x.open.empty(), "off, all passes"); }
    // The same whatever the blocks and wherever it starts, with everything on
    const auto all16 = [](Player& x) { x.p[0] = read(library[6].rate, library[6].rows); x.p[1] = read(library[17].rate, library[17].rows); x.s.guitar = true; x.s.human = .7; x.s.swing = .2; x.s.fillEvery = 2; };
    std::vector<std::pair<double, Event>> song; for (int b = 0; b < 4; ++b) song = join(song, b % 2 ? chord(b * 4, b * 4 + 4, { 57, 60, 64 }) : chord(b * 4, b * 4 + 4, { 55, 59, 62, 65 }));
    std::vector<Note> want; for (int block : { 512, 64, 1021, 4096 }) { Player x; all16(x); x.run(16, song, block); check(!x.bad && x.open.empty(), "clean, block " + std::to_string(block)); if (want.empty()) { want = x.notes; check(want.size() > 100, "many notes"); } bool same = want.size() == x.notes.size(); for (size_t i = 0; same && i < want.size(); ++i) same = want[i].pitch == x.notes[i].pitch && want[i].velocity == x.notes[i].velocity && std::abs(want[i].start - x.notes[i].start) < 2e-4 && std::abs(want[i].end - x.notes[i].end) < 2e-4; check(same, "the same in blocks of " + std::to_string(block)); }
    { Player x; all16(x); x.beat = 8; std::vector<std::pair<double, Event>> later; for (auto& e : song) if (e.first >= 8 && !(e.first == 8 && (e.second.status & 0xf0) == 0x80)) later.push_back(e); x.run(8, later); size_t k = 0; while (k < want.size() && want[k].start < 8 - 1e-6) ++k; bool same = want.size() - k == x.notes.size(); for (size_t i = 0; same && i < x.notes.size(); ++i) same = want[k + i].pitch == x.notes[i].pitch && std::abs(want[k + i].start - x.notes[i].start) < 2e-4; check(same, "the same from bar 3"); }
    { Player x; all16(x); std::vector<Note> in; for (int b = 0; b < 4; ++b) for (int n : b % 2 ? std::vector<int> { 57, 60, 64 } : std::vector<int> { 55, 59, 62, 65 }) in.push_back({ b * 4.0, b * 4.0 + 4, 0, n, 100 });
      const auto got = render(in, x.p, x.s, 16, [](double beat) { return Transport { true, beat, 120, std::floor(beat / 4 + 1e-9) * 4, 4 }; }); bool same = got.size() == want.size(); for (size_t i = 0; same && i < got.size(); ++i) same = got[i].pitch == want[i].pitch && std::abs(got[i].start - want[i].start) < 1e-3 && std::abs(got[i].end - want[i].end) < 2e-3; check(same, "written as it is played: " + std::to_string(got.size()) + " of " + std::to_string(want.size())); }
    // Every library pattern with every kind of chord, and random fingers
    for (int l = 0; l < libraryCount; ++l) for (int g = 0; g < 2; ++g) { Player x; x.p[0] = read(library[l].rate, library[l].rows); x.s.guitar = g; x.run(4, chord(0, 3.99, { 60, 64, 67, 71 })); check(!x.bad && x.open.empty() && x.notes.size() >= 2, std::string("plays ") + library[l].name); }
    unsigned seed = 3; const auto random = [&](int n) { seed = seed * 1103515245u + 12345u; return int(seed >> 16 & 0x7fff) % n; };
    { Player x; for (int i = 0; i < patternCount; ++i) x.p[size_t(i)] = read(library[i * 5].rate, library[i * 5].rows);
      for (int i = 0; i < 6000; ++i) { auto& s = x.s; if (!random(30)) s.guitar = !s.guitar; if (!random(60)) s.on = !s.on; if (!random(40)) s.latch = !s.latch; if (!random(40)) s.withChord = !s.withChord; if (!random(20)) s.pattern = random(8); if (!random(40)) s.fillEvery = random(5); if (!random(50)) s.keysFrom = random(2) ? 24 : -1; if (!random(50)) s.channel = random(3) - 1; if (!random(40)) x.running = !x.running; if (!random(60)) x.beat = random(400) * .37; if (!random(50)) x.tempo = 60 + random(140); if (!random(30)) s.bassOctave = random(3) - 1; s.human = random(2) * .5; s.swing = random(3) * .2; s.strum = random(4) * .04; x.bar = random(3) ? 4 : 3;
        std::vector<std::pair<double, Event>> ev; for (int k = random(5); k > 0; --k) ev.push_back({ x.beat + random(100) * .0002, { 0, std::uint8_t((std::array { 0x90, 0x90, 0x80, 0x80, 0xb0 }[size_t(random(5))]) | random(2)), std::uint8_t(random(20) ? 20 + random(60) : 64), std::uint8_t(random(128)) } }); x.run(.05, ev, 1 + random(900)); if (x.notes.size() > 5000) { std::vector<Note> keep; std::map<int, int> o; for (auto [id, n] : x.open) { o[id] = int(keep.size()); keep.push_back(x.notes[size_t(n)]); } x.notes = keep; x.open = o; } }
      x.running = false; x.run(.1, { { x.beat, { 0, 0xb0, 123, 0 } } }); check(!x.bad && x.open.empty(), "nothing hangs, doubles or comes out of order"); }
    std::cout << libraryCount << " patterns in the library\n" << passed_ << " checks passed, " << failed << " failed\n";
    return failed != 0;
}
