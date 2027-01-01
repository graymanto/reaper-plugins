#pragma once
#include "Scale.h"
#include <bit>
#include <cmath>
#include <optional>
#include <vector>

// What a chord is, which notes it plays, what it's called, and what goes well after it.
namespace chords {
using notes::Scale;
inline constexpr int maxNotes = 12, padCount = 128, setCount = 8, typeCount = 50;

struct Type { const char* suffix; const char* name; int count; std::array<int, 7> steps; };
// Saved by number, so only ever add at the end.
inline constexpr std::array<Type, typeCount> types { {
    { "", "Major", 3, { 0, 4, 7 } }, { "m", "Minor", 3, { 0, 3, 7 } }, { "5", "Fifth", 2, { 0, 7 } }, { "sus2", "Sus 2", 3, { 0, 2, 7 } },
    { "sus4", "Sus 4", 3, { 0, 5, 7 } }, { "dim", "Diminished", 3, { 0, 3, 6 } }, { "aug", "Augmented", 3, { 0, 4, 8 } }, { "6", "Sixth", 4, { 0, 4, 7, 9 } },
    { "m6", "Minor sixth", 4, { 0, 3, 7, 9 } }, { "7", "Seventh", 4, { 0, 4, 7, 10 } }, { "maj7", "Major seventh", 4, { 0, 4, 7, 11 } }, { "m7", "Minor seventh", 4, { 0, 3, 7, 10 } },
    { "mMaj7", "Minor, major seventh", 4, { 0, 3, 7, 11 } }, { "m7b5", "Half diminished", 4, { 0, 3, 6, 10 } }, { "dim7", "Diminished seventh", 4, { 0, 3, 6, 9 } }, { "7sus4", "Seventh sus 4", 4, { 0, 5, 7, 10 } },
    { "add9", "Added ninth", 4, { 0, 4, 7, 14 } }, { "madd9", "Minor, added ninth", 4, { 0, 3, 7, 14 } }, { "9", "Ninth", 5, { 0, 4, 7, 10, 14 } }, { "maj9", "Major ninth", 5, { 0, 4, 7, 11, 14 } },
    { "m9", "Minor ninth", 5, { 0, 3, 7, 10, 14 } }, { "6/9", "Six nine", 5, { 0, 4, 7, 9, 14 } }, { "9sus4", "Ninth sus 4", 5, { 0, 5, 7, 10, 14 } }, { "11", "Eleventh", 5, { 0, 7, 10, 14, 17 } },
    { "m11", "Minor eleventh", 6, { 0, 3, 7, 10, 14, 17 } }, { "13", "Thirteenth", 5, { 0, 4, 10, 14, 21 } }, { "maj13", "Major thirteenth", 5, { 0, 4, 11, 14, 21 } }, { "7b9", "Seventh, flat ninth", 5, { 0, 4, 7, 10, 13 } },
    { "7#9", "Seventh, sharp ninth", 5, { 0, 4, 7, 10, 15 } }, { "7b5", "Seventh, flat fifth", 4, { 0, 4, 6, 10 } }, { "7#5", "Seventh, sharp fifth", 4, { 0, 4, 8, 10 } }, { "maj7#11", "Major seventh, sharp eleventh", 5, { 0, 4, 7, 11, 18 } },
    { "7#11", "Seventh, sharp eleventh", 5, { 0, 4, 7, 10, 18 } }, { "9#11", "Ninth, sharp eleventh", 6, { 0, 4, 7, 10, 14, 18 } }, { "13#11", "Thirteenth, sharp eleventh", 6, { 0, 4, 10, 14, 18, 21 } }, { "7b13", "Seventh, flat thirteenth", 5, { 0, 4, 7, 10, 20 } },
    { "9#5", "Ninth, sharp fifth", 5, { 0, 4, 8, 10, 14 } }, { "13b9", "Thirteenth, flat ninth", 5, { 0, 4, 10, 13, 21 } }, { "7b5b9", "Seventh, flat fifth and ninth", 5, { 0, 4, 6, 10, 13 } }, { "7#5b9", "Seventh, sharp fifth, flat ninth", 5, { 0, 4, 8, 10, 13 } },
    { "7#5#9", "Seventh, sharp fifth and ninth", 5, { 0, 4, 8, 10, 15 } }, { "7alt", "Altered: both ninths, sharp fifth", 6, { 0, 4, 8, 10, 13, 15 } }, { "maj7#5", "Major seventh, sharp fifth", 4, { 0, 4, 8, 11 } }, { "maj9#11", "Major ninth, sharp eleventh", 6, { 0, 4, 7, 11, 14, 18 } },
    { "m13", "Minor thirteenth", 5, { 0, 3, 10, 14, 21 } }, { "m6/9", "Minor six nine", 5, { 0, 3, 7, 9, 14 } }, { "mMaj9", "Minor, major ninth", 5, { 0, 3, 7, 11, 14 } }, { "13sus4", "Thirteenth sus 4", 5, { 0, 5, 10, 14, 21 } },
    { "7b9sus4", "Seventh sus 4, flat ninth", 5, { 0, 5, 7, 10, 13 } }, { "m9b5", "Half diminished, ninth", 5, { 0, 3, 6, 10, 14 } } } };
enum TypeNumber { maj, min, fifth, sus2, sus4, dim, aug, six, min6, seventh, maj7, min7, minMaj7, halfDim, dim7, ninth = 18, maj9, min9, thirteenth = 25, flatNinth = 27, seventhSharp11 = 32, altered = 41, min69 = 45 };
// As they are laid out to choose from. Each type is in one of them. Harmony_lib.lua has the same.
struct Family { const char* name; int count; std::array<int, 9> types; };
inline constexpr Family families[] {
    { "Simple", 9, { 0, 1, 2, 3, 4, 5, 6, 16, 17 } },
    { "Major", 8, { 7, 21, 10, 19, 26, 31, 43, 42 } },
    { "Minor", 8, { 8, 45, 11, 20, 24, 44, 12, 46 } },
    { "Dominant", 9, { 9, 18, 23, 25, 32, 33, 34, 29, 30 } },
    { "Altered", 9, { 27, 28, 35, 36, 37, 38, 39, 40, 41 } },
    { "Sus, dim", 7, { 15, 22, 47, 48, 13, 49, 14 } } };
inline unsigned maskOf(const Type& t) { unsigned m = 0; for (int i = 0; i < t.count; ++i) m |= 1u << (t.steps[size_t(i)] % 12); return m; }

enum Voicing { close, drop2, drop3, spread, shell, voicingCount };
inline constexpr const char* voicingNames[] { "Close", "Drop 2", "Drop 3", "Spread", "Shell" };

struct Pad {
    int root = -1;              // 0 to 11, or -1 for a key without a chord
    int type = 0;
    int inversion = 0;
    int voicing = close;
    int octave = 0;
    int bass = -1;              // a note to add below, 0 to 11, or -1
    int count = 0;              // more than none for a chord learned as it was played
    std::array<int, maxNotes> played {}; // low to high

    bool operator==(const Pad&) const = default;
    bool on() const { return root >= 0; }
    bool learned() const { return count > 0; }
    void tidy() {
        const auto within = [](int& v, int low, int high) { v = std::clamp(v, low, high); };
        within(root, -1, 11); within(type, 0, typeCount - 1); within(inversion, 0, 6); within(voicing, 0, voicingCount - 1); within(octave, -3, 3); within(bass, -1, 11); within(count, 0, maxNotes);
        for (auto& p : played) within(p, 0, 127);
        std::sort(played.begin(), played.begin() + count);
        for (int i = count; i < maxNotes; ++i) played[size_t(i)] = 0;
    }
};
using Set = std::array<Pad, padCount>;

struct Notes {
    int count = 0;
    std::array<int, maxNotes> pitch {};
    void add(int p) { if (p >= 0 && p < 128 && count < maxNotes && std::find(begin(), end(), p) == end()) pitch[size_t(count++)] = p; }
    void sort() { std::sort(pitch.begin(), pitch.begin() + count); }
    const int* begin() const { return pitch.data(); }
    const int* end() const { return pitch.data() + count; }
    bool has(int p) const { return std::find(begin(), end(), p) != end(); }
    unsigned mask() const { unsigned m = 0; for (int p : *this) m |= 1u << (p % 12); return m; }
    bool operator==(const Notes& o) const { return count == o.count && std::equal(begin(), end(), o.begin()); }
};

struct Hands { bool still = true; int centre = 62; int transpose = 0; };

// Every chord is worked out by itself, never from the one before, so a song sounds the same from wherever it is started.
inline Notes play(const Pad& pad, const Hands& hands) {
    Notes out;
    if (!pad.on()) return out;
    if (pad.learned()) { for (int i = 0; i < pad.count; ++i) out.add(pad.played[size_t(i)] + hands.transpose); return out; }
    const auto& type = types[size_t(pad.type)];
    const int root = ((pad.root + hands.transpose) % 12 + 12) % 12;
    std::array<int, 7> v {};
    int n = 0;
    for (int i = 0; i < type.count; ++i) if (pad.voicing != shell || type.count < 4 || type.steps[size_t(i)] != 7) v[size_t(n++)] = type.steps[size_t(i)];
    const int home = root < 7 ? 60 + root : 48 + root; // G3 to F#4
    for (int i = 0; i < n; ++i) v[size_t(i)] += home;
    const auto turn = [&] { v[0] += 12; while (v[0] <= v[size_t(n - 1)] - 12) v[0] += 12; std::sort(v.begin(), v.begin() + n); };
    if (hands.still) {
        // Of all the ways up, the one whose middle is nearest to the centre. Extensions are folded in first, or a ninth would stretch every hand.
        for (int i = 0; i < n; ++i) v[size_t(i)] = home + (v[size_t(i)] - home) % 12;
        std::sort(v.begin(), v.begin() + n);
        for (int i = 0; i < n; ++i) v[size_t(i)] -= 48;
        auto best = v; int least = 1 << 20;
        for (int i = 0; i < n * 9; ++i) {
            if (const int off = std::abs(v[0] + v[size_t(n - 1)] - 2 * hands.centre); off < least) { least = off; best = v; }
            v[0] += 12; std::sort(v.begin(), v.begin() + n);
        }
        v = best;
    } else for (int i = 0; i < pad.inversion % std::max(1, n); ++i) turn();
    const auto lower = [&](int fromTop) { if (n >= 3 && fromTop <= n) { v[size_t(n - fromTop)] -= 12; std::sort(v.begin(), v.begin() + n); } };
    if (pad.voicing == drop2) lower(2);
    if (pad.voicing == drop3) lower(3);
    if (pad.voicing == spread) for (int i = 1; i < n; i += 2) v[size_t(i)] += 12;
    std::sort(v.begin(), v.begin() + n);
    if (pad.bass >= 0) {
        const int note = ((pad.bass + hands.transpose) % 12 + 12) % 12;
        int low = 36 + note;
        while (low >= v[0]) low -= 12;
        out.add(low + pad.octave * 12);
    }
    for (int i = 0; i < n; ++i) out.add(v[size_t(i)] + pad.octave * 12);
    out.sort();
    return out;
}

// C# or Db: what the key uses, or the commoner one.
inline const char* spell(int note, const std::optional<Scale>& key = {}) {
    static constexpr const char* sharps[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static constexpr const char* flats[] { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    static constexpr const char* common[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    note = (note % 12 + 12) % 12;
    if (!key || key->mask == 0xfff) return common[note];
    // The major key with the same notes, more or less: a minor third above a minor one
    const int parent = (key->root + (key->has(key->root + 4) ? key->has(key->root + 10) ? 5 : 0 : key->has(key->root + 1) ? 8 : key->has(key->root + 9) && key->has(key->root + 10) ? 10 : 3)) % 12;
    constexpr unsigned sharpKeys = 1u << 7 | 1u << 2 | 1u << 9 | 1u << 4 | 1u << 11 | 1u << 6;
    if (parent == 0) return common[note];
    return (sharpKeys >> parent & 1 ? sharps : flats)[note];
}

struct Named { int root = -1, type = 0, bass = -1; }; // the bass only if it isn't the root
// The best name for some notes. Needs two different ones.
inline std::optional<Named> identify(const Notes& n) {
    if (n.count < 2) return {};
    const int low = *std::min_element(n.begin(), n.end()) % 12;
    const unsigned mask = n.mask();
    std::optional<Named> best;
    double most = -1e9;
    for (int root = 0; root < 12; ++root) {
        if (!(mask >> root & 1)) continue;
        for (int t = 0; t < typeCount; ++t) {
            unsigned want = 0;
            for (int i = 0; i < types[size_t(t)].count; ++i) want |= 1u << ((root + types[size_t(t)].steps[size_t(i)]) % 12);
            const unsigned missing = want & ~mask, extra = mask & ~want;
            const unsigned fifthOf = 1u << ((root + 7) % 12);
            // A missing fifth is common, but a full chord upside down is likelier. A bass that isn't in the chord is a slash chord.
            double score = -3.0 * std::popcount(missing & ~fifthOf) - 1.1 * std::popcount(missing & fifthOf) - 3.0 * std::popcount(extra & ~(1u << low)) - 1.6 * std::popcount(extra & (1u << low)) + (root == low ? 1.0 : t >= seventhSharp11 ? -2.4 : 0.0) - t * .005; // the rarer ones are seldom upside down
            if (score > most) { most = score; best = Named { root, t, root == low ? -1 : low }; }
        }
    }
    return most > -3.0 ? best : std::nullopt;
}
inline std::string nameOf(int root, int type, int bass, const std::optional<Scale>& key) {
    std::string s = spell(root, key);
    s += types[size_t(type)].suffix;
    if (bass >= 0 && bass != root) { s += "/"; s += spell(bass, key); }
    return s;
}
inline std::string nameOf(const Pad& pad, const std::optional<Scale>& key = {}, int transpose = 0) {
    if (!pad.on()) return {};
    const auto moved = [&](int n) { return n < 0 ? -1 : ((n + transpose) % 12 + 12) % 12; };
    if (!pad.learned()) return nameOf(moved(pad.root), pad.type, moved(pad.bass), key);
    Hands as; as.transpose = transpose;
    const auto n = play(pad, as);
    if (const auto named = identify(n)) return nameOf(named->root, named->type, named->bass, key);
    std::string s;
    for (int i = 0; i < std::min(3, n.count); ++i) { if (i) s += " "; s += spell(n.pitch[size_t(i)], key); }
    return n.count > 3 ? s + ".." : s;
}
// A learned chord keeps its notes exactly, and is given the nearest name.
inline Pad learn(const Notes& from) {
    Pad pad;
    if (!from.count) return pad;
    pad.count = from.count; pad.played = from.pitch; pad.root = 0;
    pad.tidy();
    pad.root = pad.played[0] % 12;
    if (const auto named = identify(from)) { pad.root = named->root; pad.type = named->type; pad.bass = named->bass; }
    return pad;
}
inline Pad built(int root, int type) { Pad p; p.root = (root % 12 + 12) % 12; p.type = type; return p; }

// The chord on a step of the scale, by taking every second note. Empty for a scale that makes none.
inline std::optional<Pad> onStep(const Scale& key, int step, bool sevenths) {
    std::array<int, 12> tones {}; int count = 0;
    for (int i = 0; i < 12; ++i) if (key.mask >> i & 1) tones[size_t(count++)] = i;
    if (count != 7) return {};
    unsigned want = 0; const int root = tones[size_t(step % 7)];
    for (int i = 0; i < (sevenths ? 4 : 3); ++i) want |= 1u << ((tones[size_t((step + i * 2) % 7)] - root + 12) % 12);
    for (int t = 0; t < typeCount; ++t) {
        unsigned has = 0;
        for (int i = 0; i < types[size_t(t)].count; ++i) has |= 1u << (types[size_t(t)].steps[size_t(i)] % 12);
        if (has == want) return built(key.root + root, t);
    }
    return sevenths ? onStep(key, step, false) : std::nullopt;
}
// A scale without seven notes borrows its chords from the major or minor one it is closest to.
inline Scale harmonyOf(const Scale& key) {
    if (std::popcount(key.mask) == 7) return key;
    return { key.root, notes::scales[key.has(key.root + 3) && !key.has(key.root + 4) ? 1 : 0].mask };
}

// The key that the chords of a set are most likely in, for a project that has none.
inline std::optional<Scale> guessKey(const Set& set) {
    std::array<int, 12> weight {}; int first = -1, any = 0;
    for (const auto& p : set) if (p.on()) { ++any; if (first < 0) first = p.root; for (int n : play(p, {})) ++weight[size_t(n % 12)]; weight[size_t(p.root)] += 1; }
    if (!any) return {};
    std::optional<Scale> best; double most = -1e9;
    for (int root = 0; root < 12; ++root) for (int m = 0; m < 2; ++m) {
        const Scale s { root, notes::scales[m].mask };
        double score = 0;
        for (int i = 0; i < 12; ++i) score += s.has(i) ? weight[size_t(i)] : -2.0 * weight[size_t(i)];
        const int third = m ? 3 : 4;
        for (const auto& p : set) if (p.on() && p.root == root && !p.learned() && types[size_t(p.type)].steps[1] == third) score += first == root ? 3 : 1;
        if (score > most) { most = score; best = s; }
    }
    return best;
}

// A seventh chord with its ninth, or more, as far as the key has the notes
inline int extended(int type, int root, const Scale& key) {
    const bool nine = key.has(root + 2), six = key.has(root + 9);
    if (type == seventh) return nine ? six ? thirteenth : ninth : key.has(root + 1) ? flatNinth : seventh;
    if (type == maj7 && nine) return maj9;
    if (type == min7 && nine) return min9;
    return type == chords::min6 && nine ? min69 : type;
}

struct Suggestion { Pad pad; double score = 0; bool inKey = true; std::string why; };
// What could come after a chord, best first. Without one, what could come first.
inline std::vector<Suggestion> suggest(const Pad& after, const Scale& from) {
    const Scale key = harmonyOf(from);
    std::vector<Suggestion> all;
    const bool rich = after.on() && types[size_t(after.type)].count > 3, full = after.on() && types[size_t(after.type)].count > 4; // answered in kind
    const auto same = [&](const Pad& p) { return after.on() && p.root == after.root && p.type == after.type; };
    const auto put = [&](Pad p, double score, bool inKey, std::string why) {
        if (full) p.type = extended(p.type, p.root, key);
        if (same(p)) return;
        for (auto& s : all) if (s.pad.root == p.root && s.pad.type == p.type) { if (score > s.score) { s.score = score; s.why = why; } return; }
        if (after.on()) {
            unsigned a = play(after, {}).mask(), b = play(p, {}).mask();
            score += .25 * std::popcount(a & b); // notes that stay
        }
        all.push_back({ p, score, inKey, std::move(why) });
    };
    const bool minorKey = key.has(key.root + 3) && !key.has(key.root + 4);
    static constexpr double home[] { 2.0, 1.0, .6, 1.8, 1.8, 1.6, .2 };
    for (int step = 0; step < 7; ++step) {
        const auto p = onStep(key, step, rich);
        if (!p) continue;
        double score = 2 + home[step]; std::string why = step == 0 ? "Home" : "In the key";
        if (after.on()) {
            const int move = ((p->root - after.root) % 12 + 12) % 12;
            if (move == 0) score -= 1.5;
            if (move == 5) { score += 2; why = step == 0 ? "Comes home" : "A fifth down, the strongest move"; }
            else if (move == 1 || move == 2) { score += 1; why = "A step up"; }
            else if (move == 8 || move == 9) { score += 1.2; why = "Shares most of its notes"; }
            else if (move == 7) score += 1;
            if (step == 0 && move != 5) why = "Home";
        }
        if (!after.on() && step == 0) score += 4; // most songs start there
        if (p->type == dim || p->type == halfDim) { score -= 1; why = "Tense, wants to move"; }
        put(*p, score, true, why);
    }
    const auto at = [&](int up, int type, int richType, double score, const char* why) { put(built(key.root + up, rich ? richType : type), score, false, why); };
    const double toFifth = after.on() && after.root == (key.root + 2) % 12 ? 2 : 0; // two, five, one
    if (minorKey) {
        at(7, maj, seventh, 4.2 + toFifth, "Pulls home harder than the minor one");
        at(5, maj, seventh, 2.4, "Brighter, from Dorian");
        at(1, maj, maj7, 2.0, "Dark, from Phrygian");
        at(0, maj, maj7, 1.6, "Ends on a major chord");
    } else {
        at(5, min, min6, 3.0, "Wistful, from the minor key");
        at(10, maj, seventh, 2.8, "Open, from Mixolydian");
        at(8, maj, maj7, 2.6, "Lifts, from the minor key");
        at(3, maj, maj7, 2.0, "Bold, from the minor key");
    }
    if (after.on()) {
        // The seventh chord that pulls to each chord of the key
        for (int step = 1; step < 6; ++step) if (const auto to = onStep(key, step, false); to && to->type != dim && to->type != aug) {
            const auto p = built(to->root + 7, seventh);
            put(p, 1.6 + (p.root == after.root ? .6 : 0) + (step == 4 || step == 5 ? .8 : 0), false, "Pulls to " + nameOf(*to, key));
        }
        if ((maskOf(types[size_t(after.type)]) & 0x410) == 0x410)
            put(built(after.root + 5, minorKey ? min7 : maj7), 4.5, key.has(after.root + 5), "Where this chord pulls");
        put(built(key.root + 1, full ? seventhSharp11 : seventh), rich ? 1.8 : .8, false, "Slides down to home");
        if (full) put(built(key.root + 7, altered), 2.8 + toFifth, false, "Pulls home as hard as it can");
    }
    std::stable_sort(all.begin(), all.end(), [](const Suggestion& a, const Suggestion& b) { return a.score > b.score; });
    return all;
}

// Whole sets to start from. A progression is written as steps of the key: 1 to 7, with a type where it isn't the key's own.
struct Move { int step; int type = -1; int shift = 0; };
struct Progression { const char* name; bool minorKey; bool sevenths; int count; std::array<Move, 8> moves; };
inline constexpr Progression progressions[] {
    { "Pop: I V vi IV", false, false, 4, { { { 1 }, { 5 }, { 6 }, { 4 } } } },
    { "Ballad: vi IV I V", false, false, 4, { { { 6 }, { 4 }, { 1 }, { 5 } } } },
    { "Doo-wop: I vi IV V", false, false, 4, { { { 1 }, { 6 }, { 4 }, { 5 } } } },
    { "Canon: I V vi iii IV I IV V", false, false, 8, { { { 1 }, { 5 }, { 6 }, { 3 }, { 4 }, { 1 }, { 4 }, { 5 } } } },
    { "Wistful: I iii IV iv", false, false, 4, { { { 1 }, { 3 }, { 4 }, { 4, min } } } },
    { "Rock: I bVII IV I", false, false, 4, { { { 1 }, { 7, maj, -1 }, { 4 }, { 1 } } } },
    { "Royal road: IV V iii vi", false, true, 4, { { { 4 }, { 5 }, { 3 }, { 6 } } } },
    { "Jazz: ii V I vi", false, true, 4, { { { 2 }, { 5 }, { 1 }, { 6 } } } },
    { "Neo soul: IV iii VI7 ii", false, true, 4, { { { 4, 19 }, { 3 }, { 6, 28 }, { 2, 20 } } } },
    { "Blues: I7 IV7 V7", false, true, 3, { { { 1, seventh }, { 4, seventh }, { 5, seventh } } } },
    { "Epic: i bVI bIII bVII", true, false, 4, { { { 1 }, { 6 }, { 3 }, { 7 } } } },
    { "Andalusian: i bVII bVI V", true, false, 4, { { { 1 }, { 7 }, { 6 }, { 5, maj } } } },
    { "House: i bVII bVI bVII", true, true, 4, { { { 1 }, { 7 }, { 6 }, { 7 } } } },
    { "Deep: i iv", true, true, 2, { { { 1, 20 }, { 4, 20 } } } },
    { "Minor jazz: ii V i", true, true, 3, { { { 2 }, { 5, 27 }, { 1 } } } },
    { "Circle: i iv bVII bIII bVI ii V", true, true, 7, { { { 1 }, { 4 }, { 7 }, { 3 }, { 6 }, { 2 }, { 5, seventh } } } } };

inline constexpr int whiteKeys[] { 0, 2, 4, 5, 7, 9, 11 };
inline int white(int first, int n) { return first + n / 7 * 12 + whiteKeys[n % 7]; } // first is a C
inline std::vector<Pad> chordsOf(const Progression& p, const Scale& key) {
    const Scale as { key.root, notes::scales[p.minorKey ? 1 : 0].mask };
    std::vector<Pad> out;
    for (int i = 0; i < p.count; ++i) {
        const auto& m = p.moves[size_t(i)];
        auto pad = onStep(as, m.step - 1, p.sevenths).value_or(built(key.root, 0));
        pad.root = ((pad.root + m.shift) % 12 + 12) % 12;
        if (m.type >= 0) pad.type = m.type;
        out.push_back(pad);
    }
    return out;
}
// The key's own chords on the white keys, and useful ones from outside it on the black keys.
inline void fillFromKey(Set& set, int first, const Scale& from, bool sevenths) {
    const Scale key = harmonyOf(from);
    for (int i = 0; i < 12; ++i) set[size_t(first + i)] = {};
    for (int i = 0; i < 7; ++i) if (const auto p = onStep(key, i, sevenths)) set[size_t(first + whiteKeys[i])] = *p;
    Pad none; std::array<int, 5> black { 1, 3, 6, 8, 10 }; size_t n = 0;
    for (const auto& s : suggest(none, key)) if (!s.inKey && n < black.size()) { auto p = s.pad; if (sevenths && p.type == maj) p.type = p.root == (key.root + 7) % 12 || p.root == (key.root + 10) % 12 ? seventh : maj7; if (sevenths && p.type == min) p.type = min6; set[size_t(first + black[n++])] = p; }
}
}
