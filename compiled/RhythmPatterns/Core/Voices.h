#pragma once
#include "../../Shared/Chords.h"

// Which note each row of a pattern plays, for the chord that is held.
namespace rhythm {
using chords::Notes;
enum Row { all, note6, note5, note4, note3, note2, note1, octave, fifth, bass, rowCount }; // from the top of the grid down
inline constexpr const char* rowNames[] { "All notes", "6", "5", "4", "3", "2", "1", "Octave", "Fifth", "Root" };

struct Voices {
    chords::Notes every;                                // what a full stroke plays, low to high
    std::array<int, rowCount> pitch { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    std::array<int, 6> frets { -1, -1, -1, -1, -1, -1 }; // low E first, -1 for a string that isn't played
    bool guitar = false;
    unsigned mask = 0;
};

// A shape for the left hand: the root on one of the three lowest strings, then the lowest fret that fits on each string above.
inline std::array<int, 6> guitarShape(int root, unsigned mask, bool majorThird) {
    static constexpr int strings[] { 4, 9, 2, 7, 11, 4 };
    const auto fretOf = [&](int string) { return ((root - strings[string]) % 12 + 12) % 12; };
    const auto pcAt = [&](int string, int fret) { return (strings[string] + fret) % 12; };
    const auto build = [&](int first, int low) { // the root is on string first, and the hand starts at fret low
        std::array<int, 6> f { -1, -1, -1, -1, -1, -1 };
        f[size_t(first)] = fretOf(first);
        for (int s = first + 1; s < 6; ++s) for (int k = low; k <= low + 3; ++k) if (mask >> pcAt(s, k) & 1) { f[size_t(s)] = k; break; }
        // Every note should be there. The fifth can go.
        const auto count = [&](int pc) { int n = 0; for (int s = 0; s < 6; ++s) n += f[size_t(s)] >= 0 && pcAt(s, f[size_t(s)]) == pc; return n; };
        for (int pc = 0; pc < 12; ++pc) {
            if (!(mask >> pc & 1) || pc == (root + 7) % 12 || count(pc) > 0) continue;
            [&] { for (bool strict : { true, false }) for (int s : { 3, 4, 5, 2, 1 }) {
                if (s <= first || (f[size_t(s)] >= 0 && count(pcAt(s, f[size_t(s)])) < 2 && (strict || pcAt(s, f[size_t(s)]) != (root + 7) % 12))) continue;
                for (int k = low; k <= low + 3 + (strict ? 0 : 1); ++k) if (pcAt(s, k) == pc) { f[size_t(s)] = k; return; }
            } }();
        }
        return f;
    };
    if (root == 2 || (majorThird && (root == 0 || root == 7))) { // D, C and G have open shapes, if the whole chord fits one
        const auto f = build(root == 2 ? 2 : root == 0 ? 1 : 0, 0);
        unsigned got = 1u << (root + 7) % 12; int count = 0;
        for (int s = 0; s < 6; ++s) if (f[size_t(s)] >= 0) { got |= 1u << pcAt(s, f[size_t(s)]); ++count; }
        if (count >= 4 && !(mask & ~got)) return f;
    }
    const int e = fretOf(0), a = fretOf(1);
    return e <= a ? build(0, e) : build(1, a);
}

// What to call sorted notes. A minor seventh upside down has the notes of a sixth, and is much more common. A bass note well below the rest settles it.
inline std::optional<chords::Named> named(const Notes& notes) {
    auto n = chords::identify(notes);
    if (n && (n->type == chords::six || n->type == chords::min6) && (notes.count < 2 || notes.pitch[1] - notes.pitch[0] < 7)) { n->type = n->type == chords::six ? chords::min7 : chords::halfDim; n->root = (n->root + 9) % 12; }
    return n;
}
inline int rootOf(const Notes& notes) { const auto n = named(notes); return n ? n->root : notes.pitch[0] % 12; }

inline Voices voicesOf(const Notes& held, bool guitar, int bassOctave) {
    Voices v;
    if (held.count == 0) return v;
    auto notes = held; notes.sort();
    v.mask = notes.mask();
    const auto named = rhythm::named(notes);
    const int root = named ? named->root : notes.pitch[0] % 12;
    int up = 7; // the fifth of this chord, flat in a diminished one
    if (named) { bool plain = false; for (int i = 0; i < chords::types[size_t(named->type)].count; ++i) plain = plain || chords::types[size_t(named->type)].steps[size_t(i)] == 7;
        if (!plain) for (int i = 0; i < chords::types[size_t(named->type)].count; ++i) if (const int s = chords::types[size_t(named->type)].steps[size_t(i)]; s == 6 || s == 8) up = s; }
    const auto within = [](int p) { while (p < 0) p += 12; while (p > 127) p -= 12; return p; };
    const int low = (root >= 4 ? 24 + root : 36 + root) + 12 * bassOctave; // E1 to Eb2, as on a bass
    v.pitch[bass] = within(low); v.pitch[fifth] = within(low + up); v.pitch[octave] = within(low + 12);
    if (guitar && named) {
        static constexpr int open[] { 40, 45, 50, 55, 59, 64 };
        v.guitar = true;
        v.frets = guitarShape(root, v.mask, (v.mask >> (root + 4) % 12 & 1) != 0);
        for (int s = 0; s < 6; ++s) if (v.frets[size_t(s)] >= 0) { v.pitch[size_t(note1 - s)] = open[s] + v.frets[size_t(s)]; v.every.add(open[s] + v.frets[size_t(s)]); }
        // A string that isn't in the chord leaves its part to the one below, or to the lowest there is, as a thumb would.
        for (int s = 0, last = v.every.pitch[0]; s < 6; ++s) { auto& p = v.pitch[size_t(note1 - s)]; if (p < 0) p = last; else last = p; }
        return v;
    }
    v.every = notes;
    // A chord of three carries on an octave up, so a pattern for six notes always has something to play.
    for (int i = 0; i < 6; ++i) if (const int p = notes.pitch[size_t(i % notes.count)] + 12 * (i / notes.count); p < 128) v.pitch[size_t(note1 - i)] = p;
    return v;
}
}
