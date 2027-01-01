// The names of chords and scales, and what counts at each place of a song.
#include "../Song.h"
#include <fstream>
#include <iostream>
#include <sstream>
using namespace song;
static int passed = 0, failed = 0;
static void check(bool ok, const std::string& what) { if (ok) ++passed; else { ++failed; std::cerr << "FAILED " << what << '\n'; } }

int main(int, char** argv) {
    std::ifstream file(argv[1]); std::string line; int names = 0; size_t families = 0; unsigned long long seen = 0;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> f; std::stringstream words(line); for (std::string w; std::getline(words, w, '|');) f.push_back(w);
        f.resize(4); ++names;
        if (f[0] == "family") {
            const auto& row = chords::families[families++]; std::stringstream kinds(f[2]); int n = 0;
            for (std::string w; kinds >> w; ++n) { const auto k = readChord(("C" + w).c_str()); check(k && n < row.count && row.types[size_t(n)] == k->type, "the row " + f[1] + " has " + w); if (k) seen |= 1ull << k->type; }
            check(f[1] == row.name && n == row.count, "the row " + f[1]); continue;
        }
        const auto s = readScale(f[1].c_str()); const auto c = readChord(f[1].c_str());
        if (f[0] == "none") { check(!s && !c, "not a name: " + f[1]); continue; }
        if (f[0] == "scale") { check(s && nameOf(*s) == f[2] && std::to_string(s->root) + " " + std::to_string(s->mask) == f[3], "scale " + f[1] + (s ? " gives " + nameOf(*s) + " " + std::to_string(s->mask) : " isn't read")); continue; }
        check(c && nameOf(*c) == f[2] && std::to_string(c->root) + " " + std::to_string(maskOf(*c)) + " " + std::to_string(c->bass) == f[3], "chord " + f[1] + (c ? " gives " + nameOf(*c) + " " + std::to_string(maskOf(*c)) : " isn't read"));
    }
    check(names > 50, "the list of names was found"); check(families == std::size(chords::families) && seen == (1ull << chords::typeCount) - 1, "every kind can be chosen");
    // Whatever a plugin or the script writes can be read again
    for (int r = 0; r < 12; ++r) {
        for (const auto& s : notes::scales) check(readScale(nameOf(Scale { r, s.mask }).c_str()) == Scale { r, s.mask }, "scale comes back: " + nameOf(Scale { r, s.mask }));
        for (unsigned mask = 1; mask < 0x1000; mask += 2) if (readScale(nameOf(Scale { r, mask }).c_str()) != Scale { r, mask }) check(false, "any mask comes back");
        for (int t = 0; t < chords::typeCount; ++t) for (int b = -1; b < 12; ++b) if (b != r) for (const auto& key : { Scale { 0, 0xab5 }, Scale { 5, 0x5ad }, Scale { 4, 0xab5 } }) { const Chord c { r, t, b }; if (readChord(nameOf(c, key).c_str()) != c) check(false, "chord comes back: " + nameOf(c, key)); else ++passed; }
    }
    check(readChord("Am7\nfor the verse") == Chord { 9, chords::min7, -1 }, "only the first line counts");
    // A line plays the root of every chord
    for (int r = 0; r < 12; ++r) for (int t = 0; t < chords::typeCount; ++t) { const auto n = lineOf({ r, t, -1 }); const auto id = chords::identify(n); check(id && id->root == r && n.pitch[0] % 12 == r && n.pitch[0] >= 28 && n.pitch[0] < 40, "root of " + nameOf(Chord { r, t, -1 })); }
    check(lineOf({ 0, 0, 7 }).count == 1 && lineOf({ 0, 0, 7 }).pitch[0] == 31, "C/G plays G");

    Song s; const Scale c { 0, 0xab5 }, am { 9, 0x5ad }, d { 2, 0xab5 };
    s.scales = { { 32, 64, d }, { 0, 16, c }, { 16, 40, am } }; s.chords = { { 0, 4, { 0, 0, -1 } }, { 4, 8, { 9, 1, -1 } }, { 7, 7.0000001, { 2, 0, -1 } } }; s.tidy();
    check(s.scales.size() == 3 && s.scales[1].to == 32, "the later one wins"); check(s.chords.size() == 2, "nothing without a length");
    check(partAt(s.scales, 0)->what == c && partAt(s.scales, 15.99)->what == c && partAt(s.scales, 16)->what == am && partAt(s.scales, 32)->what == d && !partAt(s.scales, 64) && !partAt(s.scales, -1), "what counts where");
    check(edgeAfter(s.scales, -5) == 0 && edgeAfter(s.scales, 0) == 16 && edgeAfter(s.scales, 40) == 64 && edgeAfter(s.scales, 64) > 1e200, "where it changes next");
    const auto back = read(write(s.scales), write(s.chords)); check(back == s, "saved and loaded"); check(read("rubbish;1 2;", "0 4 99 1 1;0 4 1 99 1;") == Song {}, "bad text is left out");

    // Every sample of every block has the right scale, whatever the size of a block
    for (int size : { 1, 17, 64, 512, 4096 }) {
        const double per = 120 / 60.0 / 480; double beat = 0; long long bad = 0, total = 0;
        for (long long at = 0; at < 480 * 34; at += size, beat = double(at) * per) {
            int next = 0;
            split(s, true, beat, per, size, [&](int first, int count, double b, double place) {
                bad += first != next || count < 1 || std::abs(b - (beat + first * per)) > 1e-9; next = first + count; ++total;
                const auto* here = partAt(s.scales, place);
                for (int i = 0; i < count; ++i) { const auto* want = partAt(s.scales, beat + (first + i) * per + early + 1e-7); if (want != here) ++bad; }
            });
            bad += next != size;
        }
        check(bad == 0 && total > 0, "split in blocks of " + std::to_string(size) + ": " + std::to_string(bad));
    }
    int runs = 0; split(s, false, 15.9, .01, 512, [&](int, int count, double, double) { ++runs; check(count == 512, "a stopped song isn't split"); }); check(runs == 1, "once when stopped");
    std::cout << passed << " checks passed, " << failed << " failed\n";
    return failed != 0;
}
