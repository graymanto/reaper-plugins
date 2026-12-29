#pragma once
#include <algorithm>
#include <array>
#include <bitset>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// A groove moves the lines of a grid, and everything between them, and makes some louder than others.
namespace groove {
inline constexpr int maxSteps = 64;
struct Grid { const char* name; double beats; };
inline constexpr Grid grids[] { { "1/8", .5 }, { "1/8 triplet", 1.0 / 3 }, { "1/16", .25 }, { "1/16 triplet", 1.0 / 6 }, { "1/32", .125 } };
inline constexpr int gridCount = int(std::size(grids)), sixteenths = 2;

struct Step {
    int timing = 0;     // thousandths of a step, later is positive
    int velocity = 100; // percent
    bool set = true;    // false where nothing was played: its timing comes from its neighbours
    bool operator==(const Step&) const = default;
};
struct Groove {
    std::string name;
    int grid = sixteenths, length = 16;
    std::array<Step, maxSteps> steps {};
    bool operator==(const Groove&) const = default;

    double beats() const { return grids[grid].beats; }
    void tidy() {
        grid = std::clamp(grid, 0, gridCount - 1); length = std::clamp(length, 1, maxSteps);
        for (auto& s : steps) { s.timing = std::clamp(s.timing, -500, 500); s.velocity = std::clamp(s.velocity, 0, 200); }
        for (int i = 0; i < maxSteps; ++i) if (i >= length) steps[size_t(i)] = {}; else if (!steps[size_t(i)].set) steps[size_t(i)] = { 0, 100, false }; // only what is saved
        for (char& c : name) if (c == '|' || static_cast<unsigned char>(c) < 32) c = ' ';
        if (name.size() > 60) { size_t n = 60; while (n > 0 && (name[n] & 0xc0) == 0x80) --n; name.resize(n); }
    }
};

// "name|grid|length|timing,velocity ..." with "-" for a step where nothing was played
inline std::string toText(const Groove& g) {
    std::string t = g.name + "|" + std::to_string(g.grid) + "|" + std::to_string(g.length) + "|";
    for (int i = 0; i < g.length; ++i) {
        const auto& s = g.steps[size_t(i)];
        if (i) t += ' ';
        t += s.set ? std::to_string(s.timing) + "," + std::to_string(s.velocity) : "-";
    }
    return t;
}
inline bool fromText(std::string_view t, Groove& into) {
    const auto part = [&t]() { const auto n = t.find('|'); const auto p = t.substr(0, n); t = n == t.npos ? std::string_view() : t.substr(n + 1); return p; };
    const auto number = [](std::string_view s, int& v) { const auto r = std::from_chars(s.data(), s.data() + s.size(), v); return r.ec == std::errc() && r.ptr == s.data() + s.size(); };
    Groove g;
    g.name = part();
    if (!number(part(), g.grid) || !number(part(), g.length) || g.grid < 0 || g.grid >= gridCount || g.length < 1 || g.length > maxSteps) return false;
    for (int i = 0; i < g.length; ++i) {
        const auto n = t.find(' ');
        const auto word = t.substr(0, n);
        t = n == t.npos ? std::string_view() : t.substr(n + 1);
        auto& s = g.steps[size_t(i)];
        if (word == "-") { s.set = false; continue; }
        const auto comma = word.find(',');
        if (comma == word.npos || !number(word.substr(0, comma), s.timing) || !number(word.substr(comma + 1), s.velocity)) return false;
    }
    if (!t.empty()) return false;
    g.tidy();
    into = std::move(g);
    return true;
}

// The same without its name, ready for the audio thread: every gap filled in.
struct Shape {
    double beats = .25;
    int length = 1;
    std::array<float, maxSteps> timing {}, velocity {}; // in steps, and as a factor
    Shape() { velocity.fill(1); }
    explicit Shape(const Groove& g) : beats(g.beats()), length(g.length) {
        velocity.fill(1);
        int first = -1;
        for (int i = 0; i < length && first < 0; ++i) if (g.steps[size_t(i)].set) first = i;
        if (first < 0) return;
        for (int n = 0, from = first; n < length;) { // from one played step to the next, all the way round
            int to = from + 1;
            while (!g.steps[size_t(to % length)].set) ++to;
            const auto &a = g.steps[size_t(from % length)], &b = g.steps[size_t(to % length)];
            for (int i = from; i < to; ++i, ++n) timing[size_t(i % length)] = float(a.timing + (b.timing - a.timing) * double(i - from) / (to - from)) * .001f;
            velocity[size_t(from % length)] = float(a.velocity) * .01f;
            from = to;
        }
    }
    int wrap(long long step) const { return int(((step % length) + length) % length); }
};

// The same groove on another grid, for as long as before where that fits.
inline Groove regrid(const Groove& g, int grid) {
    Groove r = g;
    r.grid = grid; r.tidy();
    const Shape shape(g);
    const double ratio = r.beats() / g.beats();
    r.length = std::clamp(int(std::lround(g.length / ratio)), 1, maxSteps);
    r.steps.fill({});
    for (int i = 0; i < r.length; ++i) {
        const double pos = i * ratio, line = std::floor(pos + 1e-9), part = std::max(0.0, pos - line);
        const double a = shape.timing[size_t(shape.wrap((long long)line))], b = shape.timing[size_t(shape.wrap((long long)line + 1))];
        const double loud = shape.velocity[size_t(shape.wrap((long long)std::floor(pos + .5)))];
        r.steps[size_t(i)] = { int(std::lround((a + (b - a) * part) / ratio * 1000)), int(std::lround(loud * 100)), true };
    }
    r.tidy();
    return r;
}

// The notes a groove applies to.
struct Filter {
    std::bitset<128> notes; // none chosen means all of them
    int channel = 0;        // 1 to 16, or 0 for all
    bool operator==(const Filter&) const = default;
    bool any() const { return notes.any() || channel != 0; }
    bool has(int ch, int pitch) const { return (channel == 0 || channel == ch) && (notes.none() || notes[size_t(pitch & 127)]); } // ch from 1
};
// "channel|42 44 46"
inline std::string toText(const Filter& f) {
    std::string t = std::to_string(f.channel) + "|";
    for (size_t i = 0; i < 128; ++i) if (f.notes[i]) { if (t.back() != '|') t += ' '; t += std::to_string(i); }
    return t;
}
inline bool fromText(std::string_view t, Filter& into) {
    const auto number = [&t](int& v) { const auto r = std::from_chars(t.data(), t.data() + t.size(), v); if (r.ec != std::errc()) return false; t.remove_prefix(size_t(r.ptr - t.data())); return true; };
    Filter f;
    if (!number(f.channel) || f.channel < 0 || f.channel > 16 || t.empty() || t.front() != '|') return false;
    for (t.remove_prefix(1); !t.empty();) {
        int n = 0;
        if (!number(n) || n < 0 || n > 127 || (!t.empty() && t.front() != ' ')) return false;
        f.notes.set(size_t(n));
        if (!t.empty()) { t.remove_prefix(1); if (t.empty()) return false; }
    }
    into = f;
    return true;
}
inline std::string noteName(int pitch) { // as REAPER shows them: 60 is C4
    constexpr const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[pitch % 12] + std::to_string(pitch / 12 - 1);
}

struct Settings {
    bool on = true;
    Filter filter;
    double timing = 1, velocity = 1; // how much of the groove, 0 to 1.5
    double quantize = 0;             // how far notes go to the grid first, 0 to 1
    double random = 0;               // 0 to 1
    Shape shape;
};
inline constexpr double randomSeconds = .02;

// Where a place in the song goes, in steps. Never changes the order of things.
inline double move(const Settings& s, double pos) {
    if (s.quantize > 0) pos += s.quantize * (std::floor(pos + .5) - pos);
    const auto line = (long long)std::floor(pos);
    const double a = s.shape.timing[size_t(s.shape.wrap(line))] * s.timing, b = s.shape.timing[size_t(s.shape.wrap(line + 1))] * s.timing, part = pos - double(line);
    return pos + std::clamp(a, -.49, .49) * (1 - part) + std::clamp(b, -.49, .49) * part;
}
inline double loudness(const Settings& s, double pos) {
    return std::max(0.0, 1 + (s.shape.velocity[size_t(s.shape.wrap((long long)std::floor(pos + .5)))] - 1) * s.velocity);
}
// The furthest a note can be moved forward in time, in seconds.
inline double earliest(const Settings& s, double tempo) {
    if (!s.on) return 0;
    double low = 0;
    for (int i = 0; i < s.shape.length; ++i) low = std::min(low, std::max(-.49, s.shape.timing[size_t(i)] * s.timing));
    return (-low + s.quantize * .5) * s.shape.beats * 60 / std::max(1.0, tempo) + s.random * randomSeconds;
}

// -------------------------------------------------- taking a groove from something played

struct Hit { double beat = 0, strength = 1; }; // beat counts from the start of a bar
// length is in beats: a groove repeats after 1, 2 or 4 bars.
inline Groove extract(const std::vector<Hit>& hits, int grid, double barLength, double length) {
    Groove g;
    g.grid = grid;
    const double step = g.beats();
    double bars = 1;
    while (bars < 4 && bars * barLength < length - step) bars *= 2;
    while (bars > 1 && std::lround(bars * barLength / step) > maxSteps) bars /= 2;
    g.length = std::clamp(int(std::lround(bars * barLength / step)), 1, maxSteps);
    std::array<double, maxSteps> late {}, loud {}; std::array<int, maxSteps> count {};
    double mean = 0;
    for (const auto& h : hits) {
        const double pos = h.beat / step;
        const auto line = (long long)std::floor(pos + .5);
        const auto i = size_t(((line % g.length) + g.length) % g.length);
        late[i] += pos - double(line); loud[i] += h.strength; ++count[i]; mean += h.strength;
    }
    mean = hits.empty() ? 1 : std::max(1e-9, mean / double(hits.size()));
    for (size_t i = 0; i < size_t(g.length); ++i) {
        auto& s = g.steps[i];
        s.set = count[i] > 0;
        if (s.set) { s.timing = int(std::lround(late[i] / count[i] * 1000)); s.velocity = int(std::lround(loud[i] / count[i] / mean * 100)); }
    }
    g.tidy();
    return g;
}

struct Onset { double seconds = 0, strength = 0; };
// Finds where sounds start: a sudden rise in level, dated back to where it began.
inline std::vector<Onset> onsets(const std::vector<float>& in, double rate) {
    std::vector<Onset> found;
    const int hop = std::max(1, int(rate * .002));
    const int frames = int(in.size()) / hop;
    if (frames < 4) return found;
    // Emphasise the highs, where attacks stand out from held notes
    std::vector<float> sharp(in.size());
    for (size_t i = 1; i < in.size(); ++i) sharp[i] = in[i] - .9f * in[i - 1];
    std::vector<double> level(size_t(frames), 0);
    double top = 0;
    for (int f = 0; f < frames; ++f) { double e = 0; for (int i = f * hop; i < (f + 1) * hop; ++i) e += double(sharp[size_t(i)]) * sharp[size_t(i)]; level[size_t(f)] = std::sqrt(e / hop); top = std::max(top, level[size_t(f)]); }
    if (top < 1e-6) return found;
    const double floor = top * .01;
    const int back = 5, gap = 25; // 10 ms and 50 ms
    int last = -gap;
    for (int f = 0; f < frames; ++f) {
        double before = 0;
        for (int b = 1; b <= back; ++b) before += f - b >= 0 ? level[size_t(f - b)] : 0;
        before /= back;
        const double now = level[size_t(f)];
        if (now < top * .04 || now < before * 2.2 + floor || f - last < gap) continue;
        double peak = 0;
        for (int i = f * hop; i < std::min(int(in.size()), f * hop + int(rate * .03)); ++i) peak = std::max(peak, double(std::abs(sharp[size_t(i)])));
        double quiet = 0;
        for (int i = std::max(0, (f - back) * hop); i < std::max(0, (f - 1) * hop); ++i) quiet = std::max(quiet, double(std::abs(sharp[size_t(i)])));
        const double line = std::max(peak * .1, quiet * 1.3);
        int at = std::max(0, (f - 1) * hop);
        while (at < f * hop + int(rate * .03) && at + 1 < int(in.size()) && std::abs(sharp[size_t(at)]) < line) ++at;
        double loud = 0;
        for (int i = at; i < std::min(int(in.size()), at + int(rate * .03)); ++i) loud = std::max(loud, double(std::abs(in[size_t(i)])));
        found.push_back({ at / rate, std::sqrt(loud) });
        last = f;
    }
    return found;
}

// ------------------------------------------------------------------------ built in

inline std::vector<Groove> builtIn() {
    std::vector<Groove> all;
    const auto swing = [&](const char* name, int grid, int percent) {
        Groove g; g.name = name; g.grid = grid; g.length = 2;
        g.steps[1].timing = (percent - 50) * 20;
        all.push_back(g);
    };
    swing("Swing 1/16, 54%", sixteenths, 54); swing("Swing 1/16, 58%", sixteenths, 58); swing("Swing 1/16, 62%", sixteenths, 62); swing("Swing 1/16, 66%", sixteenths, 66);
    swing("Swing 1/8, 58%", 0, 58); swing("Swing 1/8, 66%", 0, 66);
    const auto feel = [&](const char* name, std::array<int, 16> timing, std::array<int, 16> velocity) {
        Groove g; g.name = name;
        for (size_t i = 0; i < 16; ++i) g.steps[i] = { timing[i], velocity[i], true };
        all.push_back(g);
    };
    feel("Laid back", { 0, 60, 40, 70, 110, 90, 50, 80, 20, 60, 40, 70, 120, 90, 60, 80 }, { 110, 80, 95, 80, 115, 80, 95, 80, 105, 80, 95, 80, 115, 80, 95, 85 });
    feel("Pushed", { 0, -40, -60, -50, -30, -50, -80, -60, 0, -40, -60, -50, -30, -50, -90, -70 }, { 110, 85, 100, 85, 110, 85, 105, 85, 110, 85, 100, 85, 110, 85, 105, 95 });
    feel("Shaker", { 0, 90, -20, 100, 0, 90, -20, 110, 0, 90, -20, 100, 0, 90, -20, 110 }, { 120, 70, 100, 75, 115, 70, 100, 80, 120, 70, 100, 75, 115, 70, 100, 85 });
    feel("Accents", {}, { 125, 75, 95, 75, 115, 75, 95, 75, 120, 75, 95, 75, 115, 75, 100, 85 });
    return all;
}
}
