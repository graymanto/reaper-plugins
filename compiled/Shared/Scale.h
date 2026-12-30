#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

namespace notes {
enum class Snap { nearest, down, up, drop };

// A key: bit n of the mask is the note n semitones above the root. REAPER's MIDI editor uses the same masks.
struct Scale {
    int root = 0;
    unsigned mask = 0xfff;

    bool operator==(const Scale&) const = default;
    bool valid() const { return root >= 0 && root < 12 && mask > 0 && mask < 0x1000; }
    bool has(int pitch) const { return (mask >> (((pitch - root) % 12 + 12) % 12) & 1) != 0; }

    // The pitch to play instead, or -1 for none. A tie goes down.
    int snap(int pitch, Snap how) const {
        if (!valid() || has(pitch)) return pitch;
        if (how == Snap::drop) return -1;
        for (int d = 1; d < 12; ++d) {
            if (how != Snap::up && pitch - d >= 0 && has(pitch - d)) return pitch - d;
            if (how != Snap::down && pitch + d < 128 && has(pitch + d)) return pitch + d;
        }
        return -1;
    }
    // Moves along the notes of the scale. From outside it, the first step lands on it.
    int shift(int pitch, int degrees) const {
        const int way = degrees < 0 ? -1 : 1;
        for (int left = std::abs(degrees); left > 0 && pitch >= 0 && pitch < 128;) { pitch += way; if (has(pitch)) --left; }
        return pitch;
    }
};

struct NamedScale { const char* name; unsigned mask; };
// Saved by number, so only ever add at the end.
inline constexpr NamedScale scales[] {
    { "Major", 0xab5 }, { "Minor", 0x5ad }, { "Harmonic minor", 0x9ad }, { "Melodic minor", 0xaad },
    { "Dorian", 0x6ad }, { "Phrygian", 0x5ab }, { "Lydian", 0xad5 }, { "Mixolydian", 0x6b5 }, { "Locrian", 0x56b },
    { "Major pentatonic", 0x295 }, { "Minor pentatonic", 0x4a9 }, { "Blues", 0x4e9 },
    { "Whole tone", 0x555 }, { "Diminished", 0xb6d }, { "Phrygian dominant", 0x5b3 }, { "Chromatic", 0xfff } };
inline constexpr int scaleCount = int(std::size(scales));
inline constexpr const char* noteNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
inline int scaleNumber(unsigned mask) { for (int i = 0; i < scaleCount; ++i) if (scales[i].mask == mask) return i; return -1; }

// How the project's key is kept, for example "9 1453": root, then mask.
inline std::string keyText(const Scale& s) { return std::to_string(s.root) + " " + std::to_string(s.mask); }
inline bool readKey(const char* text, Scale& into) {
    Scale s; char extra;
    if (std::sscanf(text, "%d %u %c", &s.root, &s.mask, &extra) != 2 || !s.valid()) return false;
    into = s;
    return true;
}
}
