#pragma once
#include "Line.h"
#include <cstring>
#include <string_view>

namespace rhythm {
inline constexpr int maxSteps = 32, patternCount = 8;
enum Stroke { together, down, up, strokeCount };

struct Cell { std::uint8_t length = 0; bool muted = false; bool operator==(const Cell&) const = default; }; // in steps, 0 for none
struct Step { std::array<Cell, rowCount> rows {}; int stroke = together; int level = 100; bool operator==(const Step&) const = default; };
struct Rate { const char* name; double beats; };
inline constexpr Rate rates[] { { "1/8", .5 }, { "1/16", .25 }, { "1/8 triplet", 1.0 / 3 }, { "1/16 triplet", 1.0 / 6 }, { "1/32", .125 }, { "1/4", 1 } };
inline constexpr int rateCount = int(std::size(rates));

struct Pattern {
    std::array<Step, maxSteps> steps {};
    int length = 16, rate = 1;
    bool line = false; // for one note, so its rows are those in Line.h
    bool operator==(const Pattern&) const = default;
    double beats() const { return length * rates[rate].beats; }
    bool empty() const { for (const auto& s : steps) for (const auto& c : s.rows) if (c.length) return false; return true; }
    // The step where the block that covers a cell starts, or -1
    int blockAt(int row, int step) const { for (int s = step; s >= 0; --s) if (const int n = steps[size_t(s)].rows[size_t(row)].length) return s + n > step ? s : -1; return -1; }
    // Puts a block down, and takes away or shortens what is in its way.
    void put(int row, int from, int count, bool muted = false) {
        if (from < 0 || from >= length) return;
        count = std::clamp(count, 1, length - from);
        if (const int before = blockAt(row, from); before >= 0 && before < from) steps[size_t(before)].rows[size_t(row)].length = std::uint8_t(from - before);
        for (int s = from; s < from + count; ++s) steps[size_t(s)].rows[size_t(row)] = {};
        steps[size_t(from)].rows[size_t(row)] = { std::uint8_t(count), muted };
    }
    void tidy() {
        length = std::clamp(length, 1, maxSteps); rate = std::clamp(rate, 0, rateCount - 1);
        for (int i = 0; i < maxSteps; ++i) { auto& s = steps[size_t(i)]; s.stroke = std::clamp(s.stroke, 0, strokeCount - 1); s.level = std::clamp(s.level, 10, 150); }
        for (int r = 0; r < rowCount; ++r) for (int i = 0, clear = 0; i < maxSteps; ++i) { // no block reaches into the next one
            auto& c = steps[size_t(i)].rows[size_t(r)]; c.length = std::uint8_t(std::min<int>(c.length, maxSteps - i));
            if (!c.length) { c.muted = false; continue; }
            for (int k = clear; k < i; ++k) if (auto& before = steps[size_t(k)].rows[size_t(r)]; before.length && k + before.length > i) before.length = std::uint8_t(i - k);
            clear = i;
        }
    }
};

// Patterns are written as they look: x starts a note, - carries it on, m is a muted one. Rows: A all, 1 to 6, O octave, F fifth, R root,
// S strokes (d and u), and L levels, 1 to 9, where 6 is as played. Those for one note have 8 for the octave, 7 to 2, 1 for the note itself,
// f for the fifth below and b for the octave below.
struct Written { const char* style; const char* name; int rate; const char* rows; };
inline constexpr char rowLetters[] = "A654321OFR", lineLetters[] = "87654321fb";
inline Pattern read(int rate, std::string_view text, bool line = false) {
    Pattern p; p.rate = rate; p.length = 1; p.line = line; const char* letters = line ? lineLetters : rowLetters;
    while (!text.empty()) {
        const auto end = text.find(' '); const auto word = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        if (word.size() < 3 || word[1] != ':') continue;
        const auto body = word.substr(2, maxSteps);
        p.length = std::max(p.length, int(body.size()));
        const char* at = std::strchr(letters, word[0]);
        int open = -1;
        for (int i = 0; i < int(body.size()); ++i) {
            const char c = body[size_t(i)]; auto& s = p.steps[size_t(i)];
            if (word[0] == 'S') s.stroke = c == 'd' ? down : c == 'u' ? up : together;
            else if (word[0] == 'L') { if (c >= '1' && c <= '9') s.level = c == '6' ? 100 : (c - '0') * 100 / 6; }
            else if (at && word[0]) {
                const size_t row = size_t(at - letters);
                if (c == 'x' || c == 'm') { s.rows[row] = { 1, c == 'm' }; open = i; }
                else if (c == '-' && open >= 0) ++p.steps[size_t(open)].rows[row].length;
                else open = -1;
            }
        }
    }
    p.tidy();
    return p;
}
// For saving: every step, even those past the end, then the step's size, the length, and exact levels.
inline std::string write(const Pattern& p) {
    std::string out = p.line ? "line " : "", strokes;
    for (int r = 0; r < rowCount; ++r) {
        std::string body(size_t(maxSteps), '.'); bool any = false;
        for (int i = 0; i < maxSteps; ++i) if (const auto& c = p.steps[size_t(i)].rows[size_t(r)]; c.length) { any = true; body[size_t(i)] = c.muted ? 'm' : 'x'; for (int k = 1; k < c.length && i + k < maxSteps; ++k) body[size_t(i + k)] = '-'; }
        if (any) out += std::string(1, (p.line ? lineLetters : rowLetters)[r]) + ":" + body + " ";
    }
    for (const auto& s : p.steps) strokes += ".du"[s.stroke];
    out += "S:" + strokes + " =" + std::to_string(p.rate) + "," + std::to_string(p.length);
    for (const auto& s : p.steps) out += "," + std::to_string(s.level);
    return out;
}
inline Pattern readSaved(const std::string& text) {
    const auto at = text.find('=');
    auto p = read(1, std::string_view(text).substr(0, at), text.starts_with("line "));
    if (at == std::string::npos) return p;
    const char* c = text.c_str() + at + 1;
    for (int n = -2; *c && n < maxSteps; ++n) {
        char* next = nullptr; const int v = int(std::clamp(std::strtol(c, &next, 10), 0L, 999L));
        if (next == c) break;
        (n == -2 ? p.rate : n == -1 ? p.length : p.steps[size_t(n)].level) = v;
        c = *next == ',' ? next + 1 : next;
    }
    p.tidy();
    return p;
}

inline constexpr Written library[] {
    { "Strumming", "Steady downs", 0, "A:x-x-x-x- S:d.d.d.d. L:7.5.6.5." },
    { "Strumming", "Campfire", 0, "A:x-xxxxxx S:d.dudu" "du L:7.645464" },
    { "Strumming", "Island", 0, "A:x-xx.xxx S:d.du.udu L:7.64.564" },
    { "Strumming", "Pop drive", 1, "A:x---x-x-x-x-x-x- S:d...d.u.d.u.d.u. L:8...5.4.7.4.6.4." },
    { "Strumming", "Ballad", 1, "A:x-------x---x-x- S:d.......d...d.u. L:7.......5...6.4." },
    { "Strumming", "Syncopated", 1, "A:x---x-xx--x-x-x- S:d...d.du..u.d.u. L:7...6.54..6.6.5." },
    { "Strumming", "Muted groove", 1, "A:x-m.x-mxm.x-x-m. S:d.d.d.dud.d.d.d. L:7.5.6.556.6.6.5." },
    { "Strumming", "Funk sixteenths", 1, "A:x.mmxmmxmmxmxmmx S:dududududududu" "du L:8.4464464464" "6446" },
    { "Strumming", "Reggae offbeats", 1, "A:....x.......x... S:....d.......d... L:....7.......7..." },
    { "Strumming", "Ska upstrokes", 0, "A:.x.x.x.x S:.u.u.u.u L:.6.7.6.7" },
    { "Strumming", "Waltz", 0, "R:x----- A:..x-x- S:..d.d. L:7.5.5." },
    { "Strumming", "Six eight", 0, "A:x-xxxx S:d.dudu L:7.4544" },
    { "Strumming", "Shuffle", 2, "A:x-xx-xx-xx-x S:d.ud.ud.ud.u L:7.46.47.46.4" },
    { "Strumming", "Country boom chick", 0, "R:x-..x-.. F:....x-.. A:..x-..x- S:..d...d. L:7.5.7.5." },
    { "Picking", "Travis", 0, "1:x...x... 3:..x...x. 4:...x...x 5:.x...x.. 6:x....... L:7.4.6.4." },
    { "Picking", "Folk roll", 0, "1:x------- 3:.x-..x-. 4:..x-x-.. 5:...x-..x L:75555555" },
    { "Picking", "Arpeggio up and down", 1, "1:x--------------- 2:.x-------------x 3:..x-----------x. 4:...x---------x.. 5:....x-------x... 6:.....x---x-x.... L:7555565555555555" },
    { "Picking", "Three four", 0, "1:x----- 3:.x---x 4:..x-x- 5:...x-- L:745454" },
    { "Picking", "Pinch and roll", 1, "1:x-------x------- 6:x-------x------- 3:..x---....x---.. 4:....x-------x--- 5:......x-......x- L:7.5.5.5.7.5.5.5." },
    { "Bass", "Root eighths", 0, "R:xxxxxxxx L:75657565" },
    { "Bass", "Root and fifth", 0, "R:x--.x--. F:..x-..x- L:7.5.6.5." },
    { "Bass", "Octaves", 0, "R:x.x.x.x. O:.x.x.x.x L:75757575" },
    { "Bass", "Tresillo", 1, "R:x--x--x-x--x--x- L:7..6..6.7..6..6." },
    { "Bass", "Off the beat", 1, "R:..x-..x-..x-..x- L:..7...6...7...6." },
    { "Bass", "Rolling sixteenths", 1, "R:.xxx.xxx.xxx.xxx L:.657.657.657.657" },
    { "Bass", "Funk", 1, "R:x..x..x...x.x... O:....m..x.....m.x F:..............x. L:8..5..6...6.7.55" },
    { "Bass", "Reggae", 1, "R:....x-x...x-..x- F:............x-.. L:....7.5...6.5.5." },
    { "Bass", "Long notes", 0, "R:x-----x- L:7.....5." },
    { "Keys", "Whole notes", 5, "A:x---" },
    { "Keys", "Quarter notes", 5, "A:xxxx L:7565" },
    { "Keys", "Ballad piano", 0, "R:x-----x- A:x-xxxxxx L:75656565" },
    { "Keys", "House stabs", 1, "A:x..x..x...x..x.. L:7..6..6...7..6.." },
    { "Keys", "Offbeat piano", 1, "A:..x-..x-..x-..x- L:..7...7...7...7." },
    { "Keys", "Charleston", 1, "A:x-....x-........ L:7.....6........." },
    { "Keys", "Swung comping", 2, "A:..x...x-...x L:..6...7....5" },
    { "Keys", "Alberti", 0, "1:x...x... 3:.x.x.x.x 2:..x...x. L:75657565" },
    { "Keys", "Broken chords", 1, "1:x...x...x...x... 2:.x...x...x...x.. 3:..x...x...x...x. 4:...x...x...x...x L:7555655565556555" },
    { "Keys", "Dembow", 1, "R:x-------x------- A:...x..x....x..x. L:7..6..6.7..6..6." },
    { "Electronic", "Pumping", 1, "R:x---x---x---x--- A:..x-..x-..x-..x- L:7.6.7.6.7.6.7.6." },
    { "Electronic", "Gated", 1, "A:x.xx.xx.x.xx.xxx L:7.56.56.7.56.565" },
    { "Electronic", "Three against four", 1, "A:x--x--x--x--x--- L:7..6..6..7..6..." },
    { "Electronic", "Synthwave", 1, "R:xxxxxxxxxxxxxxxx A:x-----x-----x--- L:7565756575657565" },
    { "Electronic", "Garage chop", 1, "A:x..x.....x..x... R:x.....x...x..... L:7..5..6..56.6..." },
    { "World", "Bossa nova", 1, "R:x-----..x-----.. F:......x-......x- A:x--x--x---x--x-- L:7..5..6...6..5.." },
    { "World", "Son montuno", 1, "O:x..x..x...x..x.. 3:..x..x..x...x... 4:x..x..x...x..x.. L:7.565.665.6.65.." },
    { "World", "Tango", 0, "R:x--xx-x- A:x..xx.x. L:8..67.6." },
};
inline constexpr int libraryCount = int(std::size(library));

inline constexpr Written lines[] {
    { "Bass", "Root eighths", 0, "1:xxxxxxxx L:75657565" },
    { "Bass", "Root and fifth", 0, "1:x-..x-.. f:..x-..x- L:7.5.6.5." },
    { "Bass", "Octaves", 0, "1:x.x.x.x. 8:.x.x.x.x L:75757575" },
    { "Bass", "Tresillo", 1, "1:x--x--x-x--x--x- L:7..6..6.7..6..6." },
    { "Bass", "Off the beat", 1, "1:..x-..x-..x-..x- L:..7...6...7...6." },
    { "Bass", "Gallop", 1, "1:x-xxx-xxx-xxx-xx L:7.557.557.557.55" },
    { "Bass", "Disco", 1, "1:x-x...x-x...x-x. 8:....x-....x-.... L:7.5.6.5.7.6.5.5." },
    { "Bass", "Funk", 1, "1:x..x..x...x.x... 8:....m..x.....m.. 7:..............x. L:8..55.67..6.75.5" },
    { "Bass", "Soul", 1, "1:x--.x.x-....x-.. 5:........x-....x. 6:..........x-.... L:7...5.6.6.5.7.5." },
    { "Bass", "Boogie", 0, "1:x....... 3:.x.....x 5:..x...x. 6:...x.x.. 7:....x... L:75657565" },
    { "Bass", "Walking up", 5, "1:x... 3:.x.. 5:..x. 6:...x L:7566" },
    { "Bass", "Walking down", 5, "8:x... 7:.x.. 6:..x. 5:...x L:7566" },
    { "Bass", "Reggae", 1, "1:....x-x...x-..x- 5:............x-.. L:....7.5...6.5.5." },
    { "Bass", "Dub", 1, "1:x-----..x-..x-.. f:......x-........ 7:..............x- L:8.....5.6...5.5." },
    { "Bass", "Waltz", 0, "1:x-.... 5:..x-.. 3:....x- L:7.5.5." },
    { "Bass", "Shuffle", 2, "1:x-xx-xx-x..x 5:.........x-. L:7.56.57.56.5" },
    { "Bass", "One long note", 0, "1:x-------" },
    { "Electronic", "Rolling", 1, "1:.xxx.xxx.xxx.xxx L:.657.657.657.657" },
    { "Electronic", "Rolling octaves", 1, "1:..xx..xx..xx..xx b:.x...x...x...x.. L:.756.756.756.756" },
    { "Electronic", "Acid", 1, "1:x.xx..x.x..x..x. 8:....x........x.. 3:..........x..... 7:.......x.......x L:8.558.556.656855" },
    { "Electronic", "Acid climb", 1, "1:xx.x..x.xx.x.... 8:..x.......x..... 4:............x... 5:.............x.. 7:..............x. L:7585..6.7585567." },
    { "Electronic", "Electro", 1, "1:x..x..x.x..x.... b:............x.x. L:8..5..6.7..56.5." },
    { "Electronic", "Synthwave", 1, "1:xxxxxxxxxxxxxxxx L:7565756575657565" },
    { "Electronic", "Synthwave octaves", 1, "1:x.x.x.x.x.x.x.x. 8:.x.x.x.x.x.x.x.x L:7565756575657565" },
    { "Electronic", "Garage", 1, "1:x..x......x..... 8:.......x........ 7:.............x.. L:8..5...6..7..5.." },
    { "Electronic", "Half time", 1, "1:x-----....x-.... b:............x--- L:8.........6.7..." },
    { "Electronic", "Wobble", 2, "1:x-xx-xx-xx-x L:7.57.57.57.5" },
    { "Plucks", "Off the beat", 1, "1:..x...x...x...x. L:..7...6...7...6." },
    { "Plucks", "Dotted", 1, "1:x..x..x..x..x..x L:7..6..6..7..6..5" },
    { "Plucks", "Dotted octaves", 1, "1:x.....x.....x... 8:...x.....x.....x L:7..5..6..5..6..5" },
    { "Plucks", "Tropical", 1, "1:x.....x....x.... 5:...x..........x. 8:........x....... L:7..6..5.7..5..6." },
    { "Plucks", "Cascade", 1, "8:x...x...x...x... 7:.x...x...x...x.. 5:..x...x...x...x. 3:...x...x...x...x L:7555655575556555" },
    { "Plucks", "Up and down", 0, "1:x....... 3:.x.....x 5:..x...x. 7:...x.x.. 8:....x... L:75657565" },
    { "Plucks", "Marimba", 1, "1:x..x..x...x..x.. 5:..x..x..x...x..x L:7.56.56.7.565.55" },
    { "Plucks", "Music box", 0, "1:x....... 5:.x.x.x.x 8:..x...x. 3:....x... L:75657565" },
    { "Plucks", "Question", 1, "1:x.x........x.... 3:...x............ 5:.....x.......... 4:........x....... 2:.........x...... L:7.55.7..655.6..." },
    { "Pulses", "Quarter notes", 5, "1:xxxx L:7565" },
    { "Pulses", "Sixteenths", 1, "1:xxxxxxxxxxxxxxxx L:8446744684467446" },
    { "Pulses", "Triplets", 2, "1:xxxxxxxxxxxx L:755655755655" },
    { "Pulses", "Gated", 1, "1:x.xx.xx.x.xx.xxx L:7.56.56.7.56.565" },
    { "Pulses", "Three against four", 1, "1:x--x--x--x--x--- L:7..6..6..7..6..." },
    { "Pulses", "Five in eight", 0, "1:x.xx.xx. L:7.56.56." },
    { "Pulses", "Seven in sixteen", 1, "1:x..x.x.x..x.x.x. L:7..6.5.6..6.5.5." },
    { "Pulses", "Getting faster", 1, "1:x---x---x-x-xxxx L:5...6...6.7.7788" },
    { "Pulses", "Ratchet", 4, "1:x---x---x-x-x---x---x---xxxxx--- L:7...5...6.5.6...7...5...64556..." },
    { "Sequences", "Berlin", 1, "1:x..x...x 5:.x...x.. 8:..x...x. 7:....x... L:75567556" },
    { "Sequences", "Berlin two bars", 0, "1:x..x..x.x..x..x. 5:.x..x....x..x... 8:..x..x....x..... 7:.......x.....x.. 3:...............x L:7556556575565565" },
    { "Sequences", "Octave hops", 1, "1:x.xx.xx.x.xx.x.. 8:.x..x..x.x..x.xx L:7556556575565565" },
    { "Sequences", "Pedal note", 1, "1:x.x.x.x.x.x.x.x. 8:.x.......x...... 7:...x.......x.... 5:.....x.......x.. 3:.......x.......x L:6756565667565656" },
    { "Sequences", "Climb", 0, "1:x....... 2:.x...... 3:..x..... 5:...x.x.. 7:....x... 8:......x. 6:.......x L:75657565" },
    { "Sequences", "Minimal", 1, "1:x.....x...x..... 3:...x............ 7:.............x.. L:7..5..6...5..6.." },
    { "Sequences", "Pentatonic run", 1, "1:x.......x....... 3:.x.....x.x...... 4:..x...x...x..... 5:...x.x.....x.x.. 7:....x.......x.x. 8:...............x L:7555655575556557" },
};
inline constexpr int lineCount = int(std::size(lines));
}
