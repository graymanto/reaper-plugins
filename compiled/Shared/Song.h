#pragma once
#include "Chords.h"
#include <cctype>
#include <cstring>

// The chords and scales of a song, place by place. In REAPER they are items on two tracks, and an item's text is the chord's or the scale's name.
// Scripts/Grayman/Harmony_lib.lua reads the same names. tests/song_names.txt checks both.
namespace song {
using notes::Scale;
struct Chord { int root = 0, type = 0, bass = -1; bool operator==(const Chord&) const = default; };

inline std::string firstLine(std::string s) {
    const auto from = s.find_first_not_of(" \t\r\n");
    if (from == std::string::npos) return {};
    s = s.substr(from, s.find_first_of("\r\n", from) - from);
    return s.substr(0, s.find_last_not_of(" \t") + 1);
}
inline void replaceAll(std::string& s, const char* what, const char* with) { for (size_t at = 0; (at = s.find(what, at)) != std::string::npos; at += std::strlen(with)) s.replace(at, std::strlen(what), with); }
inline bool starts(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }
inline std::string lower(std::string s) { for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }
// Takes a note's name off the front. -1 if there is none.
inline int takeNote(std::string& s) {
    static constexpr int letters[] { 9, 11, 0, 2, 4, 5, 7 };
    if (s.empty() || s[0] < 'A' || s[0] > 'G') return -1;
    int n = letters[s[0] - 'A']; size_t at = 1;
    if (at < s.size() && (s[at] == '#' || s[at] == 'b')) n += s[at++] == '#' ? 1 : 11;
    s.erase(0, at);
    return n % 12;
}
inline std::string plain(const char* text) {
    auto s = firstLine(text);
    replaceAll(s, "\u266f", "#"); replaceAll(s, "\u266d", "b");
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'g') s[0] = char(s[0] - 32);
    return s;
}

// "D Dorian", "F# minor", "Bb", "Am", or a note and twelve digits for a scale without a name
inline std::optional<Scale> readScale(const char* text) {
    auto s = plain(text);
    const int root = takeNote(s);
    if (root < 0) return {};
    replaceAll(s, " ", ""); replaceAll(s, "-", ""); replaceAll(s, "_", "");
    if (s == "M") s = "major";
    s = lower(s);
    if (s.size() == 12 && s[0] == '1' && s.find_first_not_of("01") == std::string::npos) { unsigned mask = 0; for (size_t i = 0; i < 12; ++i) if (s[i] == '1') mask |= 1u << i; return Scale { root, mask }; }
    static constexpr const char* also[][2] { { "", "major" }, { "maj", "major" }, { "ionian", "major" }, { "m", "minor" }, { "min", "minor" }, { "aeolian", "minor" }, { "naturalminor", "minor" },
        { "pentatonic", "majorpentatonic" }, { "majpentatonic", "majorpentatonic" }, { "mpentatonic", "minorpentatonic" }, { "minpentatonic", "minorpentatonic" }, { "wholetones", "wholetone" }, { "dim", "diminished" } };
    for (const auto& a : also) if (s == a[0]) { s = a[1]; break; }
    for (const auto& scale : notes::scales) { auto name = lower(scale.name); replaceAll(name, " ", ""); if (s == name) return Scale { root, scale.mask }; }
    return {};
}
inline std::string nameOf(const Scale& s) {
    std::string name = chords::spell(s.root, s);
    if (const int n = notes::scaleNumber(s.mask); n >= 0) return name + " " + lower(notes::scales[n].name);
    name += " "; for (int i = 0; i < 12; ++i) name += s.mask >> i & 1 ? '1' : '0';
    return name;
}

// "Am7", "Ebmaj7", "C/G", "F#m7b5", and the other ways people write them
inline std::optional<Chord> readChord(const char* text) {
    auto s = plain(text);
    Chord c;
    if ((c.root = takeNote(s)) < 0) return {};
    for (const char* gone : { " ", "(", ")", "," }) replaceAll(s, gone, "");
    if (const auto slash = s.rfind('/'); slash != std::string::npos) {
        auto low = s.substr(slash + 1);
        if (!low.empty() && low[0] >= 'a' && low[0] <= 'g') low[0] = char(low[0] - 32);
        if (const int n = takeNote(low); n >= 0 && low.empty()) { c.bass = n == c.root ? -1 : n; s.erase(slash); }
    }
    replaceAll(s, "\u0394", "maj7"); replaceAll(s, "maj77", "maj7"); replaceAll(s, "\u00b0", "dim"); replaceAll(s, "\u00f8", "m7b5"); replaceAll(s, "m7b57", "m7b5");
    // Major and minor in all their spellings, before case is forgotten
    const auto front = [&s](const char* was, const char* now) { if (!starts(s, was)) return false; s.replace(0, std::strlen(was), now); return true; };
    const auto isMajor = [&] { return front("Major", "maj") || front("major", "maj") || front("Maj", "maj") || front("MAJ", "maj") || front("maj", "maj") || front("MA", "maj") || front("Ma", "maj") || front("M", "maj"); };
    if (!isMajor()) if (front("Minor", "m") || front("minor", "m") || front("Min", "m") || front("min", "m") || front("mi", "m") || front("-", "m") || front("m", "m")) { auto rest = s.substr(1); std::swap(s, rest); isMajor(); s = "m" + s; }
    s = lower(s);
    static constexpr const char* also[][2] { { "maj", "" }, { "maj6", "6" }, { "majadd9", "add9" }, { "dom7", "7" }, { "+", "aug" }, { "+7", "7#5" }, { "7+", "7#5" }, { "aug7", "7#5" }, { "o", "dim" }, { "o7", "dim7" }, { "sus", "sus4" }, { "7sus", "7sus4" }, { "9sus", "9sus4" },
        { "69", "6/9" }, { "6add9", "6/9" }, { "add2", "add9" }, { "madd2", "madd9" }, { "m7-5", "m7b5" }, { "7-9", "7b9" }, { "7+9", "7#9" }, { "maj7+11", "maj7#11" }, { "mmaj", "mmaj7" }, { "maj11", "maj9" },
        { "sus9", "9sus4" }, { "sus13", "13sus4" }, { "13sus", "13sus4" }, { "7b9sus", "7b9sus4" }, { "7susb9", "7b9sus4" }, { "7sus4b9", "7b9sus4" }, { "susb9", "7b9sus4" }, { "alt", "7alt" }, { "7altered", "7alt" }, { "7+11", "7#11" }, { "9+11", "9#11" }, { "13+11", "13#11" }, { "maj9+11", "maj9#11" }, { "7-13", "7b13" }, { "13-9", "13b9" }, { "7-5", "7b5" }, { "7+5", "7#5" }, { "9+5", "9#5" }, { "aug9", "9#5" }, { "+9", "9#5" }, { "9+", "9#5" }, { "7b9b5", "7b5b9" }, { "7b9#5", "7#5b9" }, { "7+b9", "7#5b9" }, { "7b9b13", "7#5b9" }, { "7b13b9", "7#5b9" }, { "7#9#5", "7#5#9" }, { "7+#9", "7#5#9" }, { "7#9b13", "7#5#9" }, { "maj7+5", "maj7#5" }, { "+maj7", "maj7#5" }, { "+m7", "maj7#5" }, { "augmaj7", "maj7#5" }, { "maj7+", "maj7#5" }, { "m69", "m6/9" }, { "m6add9", "m6/9" }, { "maj69", "6/9" }, { "m9-5", "m9b5" }, { "m7b5add9", "m9b5" } };
    for (const auto& a : also) if (s == a[0]) { s = a[1]; break; }
    for (int t = 0; t < chords::typeCount; ++t) if (s == lower(chords::types[size_t(t)].suffix)) { c.type = t; return c; }
    return {};
}
inline std::string nameOf(const Chord& c, const std::optional<Scale>& key = {}) { return chords::nameOf(c.root, c.type, c.bass, key); }
inline unsigned maskOf(const Chord& c) { // the notes from the root up, as in a scale
    return chords::maskOf(chords::types[size_t(c.type)]);
}
// For hands around middle C
inline chords::Notes handsOf(const Chord& c) { auto p = chords::built(c.root, c.type); p.bass = c.bass; return chords::play(p, {}); }
// For one note at a time: the root of the chord lowest, from E1 to Eb2. A bass that isn't the root is played alone.
inline chords::Notes lineOf(const Chord& c) {
    chords::Notes n; const auto low = [](int pc) { return 28 + (pc + 8) % 12; };
    if (c.bass >= 0) { n.add(low(c.bass)); return n; }
    const auto& t = chords::types[size_t(c.type)];
    for (int i = 0; i < t.count; ++i) n.add(low(c.root) + t.steps[size_t(i)]);
    return n;
}

template <class What> struct Part { double from = 0, to = 0; What what; bool operator==(const Part& o) const { return what == o.what && std::abs(from - o.from) < 1e-7 && std::abs(to - o.to) < 1e-7; } }; // in quarter notes from the start of the project
template <class What> using Lane = std::vector<Part<What>>;

template <class What> const Part<What>* partAt(const Lane<What>& lane, double beat) {
    const auto after = std::upper_bound(lane.begin(), lane.end(), beat, [](double b, const Part<What>& p) { return b < p.from; });
    return after != lane.begin() && beat < std::prev(after)->to ? &*std::prev(after) : nullptr;
}
template <class What> double edgeAfter(const Lane<What>& lane, double beat) {
    const auto after = std::upper_bound(lane.begin(), lane.end(), beat, [](double b, const Part<What>& p) { return b < p.from; });
    const double next = after != lane.end() ? after->from : 1e300;
    return after != lane.begin() && std::prev(after)->to > beat ? std::min(next, std::prev(after)->to) : next;
}
// In order, and where two overlap the later one wins
template <class What> void tidy(Lane<What>& lane) {
    std::stable_sort(lane.begin(), lane.end(), [](const auto& a, const auto& b) { return a.from < b.from; });
    for (size_t i = 0; i + 1 < lane.size(); ++i) lane[i].to = std::min(lane[i].to, lane[i + 1].from);
    std::erase_if(lane, [](const auto& p) { return p.to - p.from < 1e-6; });
}

inline constexpr size_t maxParts = 2048;
struct Song {
    Lane<Scale> scales;
    Lane<Chord> chords;
    bool operator==(const Song&) const = default;
    void reserve() { scales.reserve(maxParts); chords.reserve(maxParts); }
    void tidy() { song::tidy(scales); song::tidy(chords); if (scales.size() > maxParts) scales.resize(maxParts); if (chords.size() > maxParts) chords.resize(maxParts); }
};

// How a plugin keeps a lane with its own settings, for a render that starts before it has looked at the project
inline std::string write(const Lane<Scale>& lane) { std::string s; char b[96]; for (const auto& p : lane) { std::snprintf(b, sizeof b, "%.6f %.6f %d %u;", p.from, p.to, p.what.root, p.what.mask); s += b; } return s; }
inline std::string write(const Lane<Chord>& lane) { std::string s; char b[96]; for (const auto& p : lane) { std::snprintf(b, sizeof b, "%.6f %.6f %d %d %d;", p.from, p.to, p.what.root, p.what.type, p.what.bass); s += b; } return s; }
inline Song read(const std::string& scales, const std::string& chords) {
    Song s;
    const auto each = [](const std::string& text, auto&& take) { for (size_t at = 0, end; (end = text.find(';', at)) != std::string::npos; at = end + 1) take(text.substr(at, end - at).c_str()); };
    each(scales, [&](const char* t) { Part<Scale> p; if (std::sscanf(t, "%lf %lf %d %u", &p.from, &p.to, &p.what.root, &p.what.mask) == 4 && p.what.valid()) s.scales.push_back(p); });
    each(chords, [&](const char* t) { Part<Chord> p; if (std::sscanf(t, "%lf %lf %d %d %d", &p.from, &p.to, &p.what.root, &p.what.type, &p.what.bass) == 5 && p.what.root >= 0 && p.what.root < 12 && p.what.type >= 0 && p.what.type < chords::typeCount && p.what.bass >= -1 && p.what.bass < 12) s.chords.push_back(p); });
    s.tidy();
    return s;
}

// A note played a little ahead of a change belongs to what comes next. In quarter notes, and shorter than any step.
inline constexpr double early = .05;
// Calls run(first sample, samples, beat, place) for each stretch of a block that has one scale and one chord. place is where to look them up.
template <class Run> void split(const Song& s, bool playing, double beat, double perSample, int samples, Run&& run) {
    if (!playing || samples <= 0) { run(0, samples, beat, beat); return; }
    for (int at = 0; at < samples;) {
        const double place = beat + at * perSample + early, edge = std::min(edgeAfter(s.scales, place), edgeAfter(s.chords, place));
        const double left = std::ceil((edge - place) / perSample - 1e-4);
        const int count = left >= samples - at ? samples - at : std::max(1, int(left));
        run(at, count, beat + at * perSample, place + 1e-6);
        at += count;
    }
}
}
