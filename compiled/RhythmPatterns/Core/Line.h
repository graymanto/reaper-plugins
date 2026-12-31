#pragma once
#include "Voices.h"
#include "../../Shared/Scale.h"

// The other way to use a pattern: one held note, and the steps of the scale around it. For bass lines, plucks and anything else that repeats.
namespace rhythm {
enum LineRow { octaveUp, seventh, sixth, fifthUp, fourth, third, second, note, fifthBelow, octaveBelow }; // from the top of the grid down
inline constexpr const char* lineNames[] { "Octave up", "7th", "6th", "5th", "4th", "3rd", "2nd", "Note", "5th below", "Octave below" };
static_assert(std::size(lineNames) == rowCount);

enum class Steps { key, major, minor };
struct Follow { Steps steps = Steps::key; notes::Scale key { 0, 0 }; bool operator==(const Follow&) const = default; }; // an empty key: the project has none
struct Lead { int pitch = -1; unsigned chord = 0; bool operator==(const Lead&) const = default; }; // chord: the notes it came from, if there were several

// How many semitones above the held note the 2nd to the 7th are.
inline std::array<int, 6> stepsAbove(const Lead& lead, const Follow& follow) {
    static constexpr std::array<int, 6> major { 2, 4, 5, 7, 9, 11 }, minor { 2, 3, 5, 7, 8, 10 };
    if (follow.steps != Steps::key) return follow.steps == Steps::major ? major : minor;
    static constexpr int either[6][3] { { 2, 1, 2 }, { 3, 4, 3 }, { 5, 6, 5 }, { 7, 6, 8 }, { 8, 9, 8 }, { 10, 11, 10 } };
    auto r = minor;
    const auto inKey = [&](int up) { return follow.key.valid() && follow.key.has(lead.pitch + up); };
    const auto inChord = [&](int up) { return (lead.chord >> (lead.pitch + up) % 12 & 1) != 0; };
    if (inKey(4) && !inKey(3)) r = major;
    for (int i = 0; i < 6; ++i) {
        const bool pure = i == 2 || i == 3; // a note from outside the key keeps its own fourth and fifth
        if (!pure || inKey(0)) if (!inKey(r[size_t(i)])) for (int up : either[i]) if (inKey(up)) { r[size_t(i)] = up; break; }
        if (i == 2) continue; // in a chord, a tritone is a flat fifth
        if (i == 1 && inChord(4)) r[1] = 4; // with a sharp ninth as well, it is still a major third
        else if (!inChord(r[size_t(i)])) for (int up : either[i]) if (inChord(up)) { r[size_t(i)] = up; break; }
    }
    return r;
}
inline Voices voicesOf(const Lead& lead, const Follow& follow, int octaves) {
    Voices v;
    if (lead.pitch < 0) return v;
    const auto within = [](int p) { while (p < 0) p += 12; while (p > 127) p -= 12; return p; };
    const int at = lead.pitch + 12 * octaves; const auto up = stepsAbove(lead, follow);
    v.pitch[note] = within(at); v.pitch[octaveUp] = within(at + 12); v.pitch[octaveBelow] = within(at - 12); v.pitch[fifthBelow] = within(at + up[3] - 12);
    for (int i = 0; i < 6; ++i) v.pitch[size_t(second - i)] = within(at + up[size_t(i)]);
    return v;
}
// The note to follow when several were played at once: the root of their chord, or else the lowest.
inline Lead leadOf(Notes played) {
    if (!played.count) return {};
    played.sort();
    if (played.count == 1) return { played.pitch[0], 0 };
    const int root = rootOf(played);
    for (int p : played) if (p % 12 == root) return { p, played.mask() };
    return { played.pitch[0], played.mask() };
}
}
