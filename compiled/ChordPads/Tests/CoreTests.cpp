#include "../Core/Engine.h"
#include "../../Shared/Denormals.h"
#include <iostream>
#include <map>
using namespace chords;
static int failed = 0, passed = 0;
static void check(bool ok, const std::string& what) { if (ok) ++passed; else { ++failed; std::cerr << "FAILED " << what << '\n'; } }
static Notes of(std::initializer_list<int> l) { Notes n; for (int p : l) n.add(p); return n; }
static std::string list(const Notes& n) { std::string s; for (int p : n) s += std::to_string(p) + " "; return s; }

int main() {
    const RoundsToZero likeAnAudioThread;
    Hands plain; plain.still = false;
    // Notes
    check(play(built(0, maj), plain) == of({ 60, 64, 67 }), "C");
    check(play(built(9, min), plain) == of({ 57, 60, 64 }), "Am");
    auto p = built(0, maj7); p.inversion = 1; check(play(p, plain) == of({ 64, 67, 71, 72 }), "first inversion " + list(play(p, plain)));
    p.inversion = 0; p.voicing = drop2; check(play(p, plain) == of({ 55, 60, 64, 71 }), "drop 2 " + list(play(p, plain)));
    p.voicing = shell; check(play(p, plain) == of({ 60, 64, 71 }), "shell");
    p.voicing = close; p.bass = 0; p.octave = -1; check(play(p, plain) == of({ 24, 48, 52, 55, 59 }), "bass and octave " + list(play(p, plain)));
    // Everything stays in range, is sorted, has no doubles, and has only the notes of the chord
    for (int still = 0; still < 2; ++still) for (int root = 0; root < 12; ++root) for (int t = 0; t < typeCount; ++t) for (int v = 0; v < voicingCount; ++v) for (int inv = 0; inv < 7; ++inv) for (int move : { -12, -5, 0, 7 }) {
        auto q = built(root, t); q.voicing = v; q.inversion = inv; q.bass = root;
        Hands h; h.still = still != 0; h.transpose = move; const auto n = play(q, h);
        unsigned want = 0; for (int i = 0; i < types[size_t(t)].count; ++i) if (v != shell || types[size_t(t)].count < 4 || types[size_t(t)].steps[size_t(i)] != 7) want |= 1u << ((root + move + 12 + types[size_t(t)].steps[size_t(i)]) % 12);
        bool ok = n.mask() == want && std::is_sorted(n.begin(), n.end()) && *n.begin() >= 24 && n.pitch[size_t(n.count - 1)] <= 104;
        if (!ok) check(false, nameOf(q) + " voicing " + std::to_string(v) + " inversion " + std::to_string(inv) + ": " + list(n)); else ++passed;
    }
    // Hands stay still: the middle of every chord is within a few notes of the centre
    for (int centre : { 50, 62, 74 }) for (int root = 0; root < 12; ++root) for (int t : { 0, 1, 9, 10, 11, 18 }) { Hands h; h.centre = centre; const auto n = play(built(root, t), h); const double mid = (n.pitch[0] + n.pitch[size_t(n.count - 1)]) / 2.0; check(std::abs(mid - centre) <= 3, "still " + nameOf(built(root, t)) + " " + list(n)); }
    { Hands h; double moved = 0; Notes last; for (int root : { 0, 7, 9, 5, 0 }) { const auto n = play(built(root, root == 9 ? min : maj), h); if (last.count) for (int i = 0; i < 3; ++i) moved += std::abs(n.pitch[size_t(i)] - last.pitch[size_t(i)]); last = n; } check(moved / 12 <= 2.5, "I V vi IV moves little: " + std::to_string(moved / 12)); }
    // Names
    check(nameOf(built(1, min7)) == "C#m7" && nameOf(built(1, min7), Scale { 8, 0xab5 }) == "Dbm7", "spelling follows the key");
    check(std::string(spell(10, Scale { 2, 0x5ad })) == "Bb" && std::string(spell(6, Scale { 4, 0x5ad })) == "F#" && std::string(spell(3, Scale { 0, 0x5ad })) == "Eb" && std::string(spell(10, Scale { 7, 0x6ad })) == "Bb", "minor and modes");
    for (int root = 0; root < 12; ++root) for (int t = 0; t < typeCount; ++t) {
        const auto n = play(built(root, t), plain); const auto named = identify(n);
        check(named && named->root == root && named->bass < 0 && (named->type == t || play(built(root, named->type), plain).mask() == n.mask()), "heard " + nameOf(built(root, t)) + (named ? " as " + nameOf(named->root, named->type, named->bass, {}) : ""));
    }
    { const auto named = identify(of({ 52, 60, 67 })); check(named && nameOf(named->root, named->type, named->bass, {}) == "C/E", "slash chord"); }
    check(nameOf(learn(of({ 50, 60, 64, 67 }))) == "C/D" || nameOf(learn(of({ 50, 60, 64, 67 }))) == "D11" || nameOf(learn(of({ 50, 60, 64, 67 }))) == "Cadd9/D" || nameOf(learn(of({ 50, 60, 64, 67 }))) == "D9sus4", "learned: " + nameOf(learn(of({ 50, 60, 64, 67 }))));
    check(play(learn(of({ 67, 40, 71 })), {}) == of({ 40, 67, 71 }), "a learned chord keeps its notes"); check(!identify(of({ 60 })) && learn(of({ 60 })).root == 0 && nameOf(learn(of({ 60 }))) == "C" , "one note"); check(!learn({}).on(), "nothing learned");
    { auto q = learn(of({ 48, 52, 55 })); check(nameOf(q, {}, 2) == "D", "a learned chord moves too: " + nameOf(q, {}, 2)); }
    // Keys
    const Scale c { 0, 0xab5 }, am { 9, 0x5ad };
    const char* want[] { "C", "Dm", "Em", "F", "G", "Am", "Bdim" }; const char* rich[] { "Cmaj7", "Dm7", "Em7", "Fmaj7", "G7", "Am7", "Bm7b5" };
    for (int i = 0; i < 7; ++i) check(nameOf(*onStep(c, i, false)) == want[i] && nameOf(*onStep(c, i, true)) == rich[i], std::string("step ") + want[i]);
    check(!onStep({ 0, 0x295 }, 0, false) && harmonyOf({ 0, 0x295 }) == c && harmonyOf({ 9, 0x4a9 }) == am, "a pentatonic borrows");
    for (int s = 0; s < notes::scaleCount; ++s) for (int root = 0; root < 12; ++root) { Set set {}; fillFromKey(set, 36, { root, notes::scales[s].mask }, s % 2 == 0); int n = 0; for (const auto& q : set) n += q.on(); check(n >= 9, std::string("fill ") + notes::scales[s].name); for (const auto& x : suggest(set[36], { root, notes::scales[s].mask })) check(x.pad.on() && !x.why.empty() && !(x.pad.root == set[36].root && x.pad.type == set[36].type), "suggestion"); }
    for (const auto& pr : progressions) for (int root = 0; root < 12; ++root) { const Scale k { root, notes::scales[pr.minorKey].mask }; const auto l = chordsOf(pr, k); check(int(l.size()) == pr.count, pr.name); Set set {}; for (size_t i = 0; i < l.size(); ++i) set[size_t(white(36, int(i)))] = l[i]; const auto g = guessKey(set); if (pr.count == 4 && l[0].root == root && !pr.sevenths && std::string(pr.name).find("Rock") == std::string::npos) check(g && g->root == root, std::string("guessed key of ") + pr.name); }
    { std::string s; for (const auto& q : chordsOf(progressions[5], c)) s += nameOf(q) + " "; check(s == "C Bb F C ", s); s.clear(); for (const auto& q : chordsOf(progressions[11], am)) s += nameOf(q) + " "; check(s == "Am G F E ", s); s.clear(); for (const auto& q : chordsOf(progressions[8], c)) s += nameOf(q) + " "; check(s == "Fmaj9 Em7 A7#9 Dm9 ", s); s.clear(); for (const auto& q : chordsOf(progressions[14], am)) s += nameOf(q) + " "; check(s == "Bm7b5 E7b9 Am7 ", s); }
    const auto top = [&](Pad after, Scale k, int n) { std::string s; for (const auto& x : suggest(after, k)) { if (n-- <= 0) break; s += nameOf(x.pad, k) + " "; } return s; };
    check(top(built(7, maj), c, 1) == "C ", "G leads to C: " + top(built(7, maj), c, 6)); check(top(built(2, min7), c, 1) == "G7 ", "Dm7 leads to G7: " + top(built(2, min7), c, 6)); check(top(built(4, seventh), am, 1).substr(0, 2) == "Am", "E7 leads to Am: " + top(built(4, seventh), am, 6));
    { const auto ninths = top(built(2, min9), c, 9); check(ninths.substr(0, 4) == "G13 " && ninths.find("G7alt") != std::string::npos, "Dm9 leads to G13: " + ninths); } check(top(built(7, thirteenth), c, 1) == "Cmaj9 ", "G13 leads to Cmaj9: " + top(built(7, thirteenth), c, 6)); check(top(built(11, halfDim), am, 1) == "E7 ", "Bm7b5 leads to E7: " + top(built(11, halfDim), am, 6)); check(top(built(2, min7), c, 40).find("alt") == std::string::npos, "altered chords only among rich ones");
    const auto heard = [](std::initializer_list<int> l) { const auto n = identify(of(l)); return n ? nameOf(n->root, n->type, n->bass, {}) : std::string("?"); };
    check(heard({ 43, 53, 59, 63, 68, 70 }) == "G7alt" && heard({ 48, 58, 62, 64, 66 }) == "C9#11" && heard({ 48, 58, 61, 64, 69 }) == "C13b9" && heard({ 48, 58, 62, 65, 69 }) == "C13sus4", "jazz chords are heard"); check(heard({ 48, 52, 55, 56 }) == "C" && heard({ 48, 51, 55, 58, 59 }) == "Cm7", "one wrong note doesn't make a strange chord");
    check(top({}, c, 1) == "C " && top({}, am, 1) == "Am ", "home first");
    std::cout << "After C: " << top(built(0, maj), c, 9) << "\nAfter Am7: " << top(built(9, min7), am, 9) << "\nFirst: " << top({}, c, 9) << '\n';
    // Playing
    std::vector<std::array<int, 4>> out; std::map<int, int> on; bool bad = false;
    const auto take = [&](int at, int status, int a, int b) { out.push_back({ at, status, a, b }); const int kind = status & 0xf0, id = (status & 15) * 128 + a; if (kind == 0x90) { if (on[id]) bad = true; on[id] = 1; } if (kind == 0x80) { if (!on[id]) bad = true; on[id] = 0; } };
    const auto sounding = [&] { std::string s; for (auto [k, v] : on) if (v) s += std::to_string(k % 128) + " "; return s; };
    Settings s; s.hands = plain; Set set {}; set[36] = built(0, maj); set[38] = built(9, min); Engine e;
    const auto run = [&](std::vector<Event> ev, bool running = true) { out.clear(); e.process(s, set, running, ev.data(), int(ev.size()), take); };
    run({ { 5, 0x90, 36, 90 } }); check(sounding() == "60 64 67 " && out[0][3] == 90 && e.key() == 36, "one key, a chord"); run({ { 0, 0x90, 38, 80 }, { 9, 0x80, 36, 0 } }); check(sounding() == "57 60 64 " && e.key() == 38, "the next chord takes over: " + sounding()); run({ { 0, 0x90, 38, 0 } }); check(sounding().empty() && e.key() < 0, "lifted");
    run({ { 0, 0x90, 36, 90 }, { 0, 0x90, 64, 70 } }); check(sounding() == "60 64 67 ", "a melody over it"); run({ { 0, 0x80, 64, 0 } }); check(sounding() == "60 64 67 ", "a shared note stays"); run({ { 0, 0x80, 36, 0 } }); check(sounding().empty(), "all off");
    s.silent = true; run({ { 0, 0x90, 70, 90 }, { 1, 0x80, 70, 0 }, { 2, 0xb0, 1, 64 }, { 3, 0xa0, 36, 5 } }); check(out.size() == 1 && out[0][1] == 0xb0, "other keys silent, controllers pass"); s.silent = false;
    s.holds = true; run({ { 0, 0x90, 36, 90 }, { 5, 0x80, 36, 0 } }); check(sounding() == "60 64 67 ", "held on"); run({ { 0, 0x90, 38, 90 }, { 5, 0x80, 38, 0 } }); check(sounding() == "57 60 64 ", "until the next"); run({}, false); check(sounding().empty(), "stops with the song"); run({ { 0, 0x90, 36, 90 }, { 5, 0x80, 36, 0 } }, false); check(!sounding().empty(), "held on while stopped"); s.holds = false; run({}, false); check(sounding().empty(), "until holding is switched off");
    run({ { 0, 0x90, 36, 90 } }); set[36] = built(4, maj); run({ { 0, 0x80, 36, 0 } }); check(sounding().empty(), "a chord edited while it sounds still ends"); s.on = false; run({ { 0, 0x90, 36, 90 } }); check(sounding() == "36 ", "switched off, keys are keys"); s.on = true; run({ { 0, 0x80, 36, 0 } }); check(sounding().empty(), "and end as keys");
    run({ { 0, 0x90, 36, 90 }, { 0, 0x91, 50, 90 }, { 1, 0xb0, 123, 0 }, { 2, 0xb1, 123, 0 } }); check(sounding().empty(), "all notes off");
    out.clear(); e.hear(0, play(built(2, min), plain), -1, take); check(sounding() == "62 65 69 " && e.key() == 128, "a click"); s.holds = true; run({}); e.hush(0, take); check(sounding().empty(), "a click ends"); s.holds = false; run({ { 0, 0x90, 36, 90 } }); e.hush(0, take); check(!sounding().empty(), "but not a chord that is played"); run({ { 0, 0x80, 36, 0 } });
    unsigned seed = 7; const auto random = [&](int n) { seed = seed * 1103515245u + 12345u; return int(seed >> 16 & 0x7fff) % n; };
    for (int i = 0; i < 20000; ++i) { if (random(50) == 0) s.on = !s.on; if (random(40) == 0) s.holds = !s.holds; if (random(40) == 0) s.silent = !s.silent; s.hands.transpose = random(5); s.hands.still = random(2); std::vector<Event> ev; for (int k = random(4); k > 0; --k) ev.push_back({ random(64), std::uint8_t((random(2) ? 0x90 : 0x80) | random(2)), std::uint8_t(34 + random(34)), std::uint8_t(random(127)) }); std::sort(ev.begin(), ev.end(), [](auto& a, auto& b) { return a.at < b.at; }); run(ev, random(30) != 0); }
    s = {}; run({ { 0, 0xb0, 123, 0 }, { 0, 0xb1, 123, 0 } }); check(!bad && sounding().empty(), "nothing hangs or doubles");
    // Writing gives what playing gave
    s = {}; s.hands = plain; set[36] = built(0, maj);
    { const auto w = write({ { 0, 1.5, 0, 36, 90 }, { 1, 2, 0, 38, 80 }, { 1, 2, 0, 72, 70 } }, set, s, 4); check(w.size() == 7 && w[0] == Written { 0, 1, 0, 60, 90 } && w[3] == Written { 1, 2, 0, 57, 80 } && w[6] == Written { 1, 2, 0, 72, 70 }, "written"); s.holds = true; s.silent = true; const auto h = write({ { 0, .5, 0, 36, 90 }, { 1, 1.2, 0, 38, 80 }, { 1, 2, 0, 72, 70 } }, set, s, 4); check(h.size() == 6 && h[0].end == 1 && h[5].end == 4, "written, held on"); }
    std::cout << passed << " checks passed, " << failed << " failed\n";
    return failed != 0;
}
