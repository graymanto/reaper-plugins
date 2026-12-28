#pragma once
#include "Chain.h"
#include "Macro.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

// Everything the user edits: the sequence and the macros. Nothing here depends on JUCE or REAPER.
namespace rack {
using Tick = std::int64_t;
constexpr Tick ticksPerQuarter = 960;
constexpr int maxLanes = 16; // one plugin output parameter each
constexpr int maxPatterns = 16; // fixed, because automation stores the Pattern parameter as a fraction of it
constexpr int songPattern = maxPatterns;    // the song timeline is kept as one more pattern that never loops
constexpr Tick songTicks = Tick(1) << 30;   // longer than any project
// The plugin's parameters in order: lane outputs, Enabled, Instance, macro knobs, macro outputs, Pattern,
// Chain, chain levels.
constexpr int firstMacroParameter = maxLanes + 2, firstTargetParameter = firstMacroParameter + maxMacros,
    patternParameter = firstTargetParameter + maxTargets, chainParameter = patternParameter + 1, firstChainParameter = chainParameter + 1;

constexpr Tick floorDiv(Tick a, Tick b) noexcept { return a / b - (a % b != 0 && (a < 0) != (b < 0)); }
constexpr Tick floorMod(Tick a, Tick b) noexcept { return a - floorDiv(a, b) * b; }
constexpr Tick snapDown(Tick t, Tick grid) noexcept { return grid > 0 ? floorDiv(t, grid) * grid : t; }
constexpr Tick snapNearest(Tick t, Tick grid) noexcept { return grid > 0 ? snapDown(t + grid / 2, grid) : t; }
constexpr Tick barsToTicks(int bars, int numerator, int denominator) noexcept {
    return Tick(bars) * numerator * ticksPerQuarter * 4 / denominator;
}
// Hosts report positions such as 0.2499999999, so nudge up by far less than a tick before flooring.
inline Tick toTick(double quarters) noexcept { return Tick(std::floor(quarters * double(ticksPerQuarter) + 1e-4)); }

// On from start up to, but not including, end.
struct Block {
    Tick start = 0, end = 0;
    bool operator==(const Block&) const = default;
};

// Blocks in time order that never touch or overlap.
class Blocks {
public:
    const std::vector<Block>& all() const noexcept { return items; }
    bool empty() const noexcept { return items.empty(); }
    int indexAt(Tick t) const noexcept {
        auto it = std::upper_bound(items.begin(), items.end(), t, [](Tick v, const Block& b) { return v < b.start; });
        if (it == items.begin()) return -1;
        --it;
        return t < it->end ? int(it - items.begin()) : -1;
    }
    bool contains(Tick t) const noexcept { return indexAt(t) >= 0; }

    // Either end may come first, so a backwards drag works.
    void paint(Tick a, Tick b) {
        if (a > b) std::swap(a, b);
        if (a == b) return;
        auto first = std::lower_bound(items.begin(), items.end(), a, [](const Block& x, Tick v) { return x.end < v; });
        auto last = first;
        for (; last != items.end() && last->start <= b; ++last) { a = std::min(a, last->start); b = std::max(b, last->end); }
        items.insert(items.erase(first, last), Block { a, b });
    }
    void erase(Tick a, Tick b) {
        if (a > b) std::swap(a, b);
        if (a == b) return;
        std::vector<Block> kept;
        kept.reserve(items.size() + 1);
        for (const auto& x : items) {
            if (x.end <= a || x.start >= b) { kept.push_back(x); continue; }
            if (x.start < a) kept.push_back({ x.start, a });
            if (x.end > b) kept.push_back({ b, x.end });
        }
        items = std::move(kept);
    }
    void clear() noexcept { items.clear(); }
    // Swaps on and off within [0, length). Anything past length is left alone.
    void invert(Tick length) {
        Blocks result;
        result.paint(0, length);
        for (const auto& x : items) result.erase(x.start, std::min(x.end, length));
        for (const auto& x : items) if (x.end > length) result.paint(std::max(x.start, length), x.end);
        items = std::move(result.items);
    }
    // Replaces one block, for resizing an edge or moving it. It merges with whatever it lands on.
    void replace(int index, Tick start, Tick end) {
        if (index < 0 || index >= int(items.size()) || start >= end) return;
        items.erase(items.begin() + index);
        paint(start, end);
    }
    // For loading saved data, which may be damaged: accepts blocks in any order and drops impossible ones.
    static Blocks fromUntrusted(const std::vector<Block>& input, Tick limit) {
        Blocks result;
        for (const auto& x : input) {
            const auto a = std::clamp<Tick>(x.start, 0, limit), b = std::clamp<Tick>(x.end, 0, limit);
            if (a < b) result.paint(a, b);
        }
        return result;
    }
    bool operator==(const Blocks&) const = default;
private:
    std::vector<Block> items;
};

enum class Switching : int { bypass, wetFade };

struct Lane {
    int output = 0;            // which plugin output drives this lane; fixed for the lane's life
    std::string fxGuid;        // identifies the effect; its name and position are never used for that
    std::string fxName, alias; // the effect's real name, and the user's own name for the lane
    std::uint32_t colour = 0xff6ac8b2;
    bool mute = false, solo = false;
    bool restingOff = false;   // the effect was bypassed before we took over
    double restingWet = 1;     // its wet level before we took over
    bool attached = false;     // we own a REAPER link to the effect
    Switching switching = Switching::bypass;
    double fadeMs = 20;
    Tick length = 0;           // 0 follows the loop length
    Blocks blocks;
    bool operator==(const Lane&) const = default;
};

// One lane's part in a pattern that isn't open for editing.
struct Part {
    int output = 0;
    Tick length = 0; // 0 follows the pattern's loop length
    Blocks blocks;
    bool operator==(const Part&) const = default;
};
// A pattern is a loop length and the lanes' blocks. Effects, mute, solo and macros are shared.
// Its number never changes, even when others are deleted, because automation refers to it.
struct Pattern {
    int number = 0;
    std::string name;
    Tick length = 0;
    int numerator = 4, denominator = 4;
    std::vector<Part> parts;
    double chainAt = 1; // where it puts the chain blend, when patterns choose that
    bool operator==(const Pattern&) const = default;
};

// The pattern open for editing lives in the lanes themselves; the rest wait in others.
struct Sequence {
    int pattern = 0;
    std::string patternName;
    std::vector<Pattern> others; // in number order
    bool switchAtBar = true;     // or as soon as the Pattern parameter changes
    bool playSong = true;        // lanes drawn on the timeline follow it instead of their pattern
    Tick origin = 0, length = barsToTicks(4, 4, 4), grid = ticksPerQuarter / 2;
    int numerator = 4, denominator = 4; // the meter the length was chosen in, for drawing bars
    std::vector<Lane> lanes;   // in display order, which is separate from the FX chain order
    std::array<Macro, maxMacros> macros;
    std::vector<Chain> chains; // in number order
    ChainSource chainSource = ChainSource::selector;
    int chainMacro = 0;
    double chainFadeMs = 20;
    bool constantPower = false; // for chains that sound unrelated; even mixing suits versions of one sound
    double chainAt = 1;         // the open pattern's
    bool operator==(const Sequence&) const = default;

    int freeOutput() const noexcept {
        for (int n = 0; n < maxLanes; ++n)
            if (std::none_of(lanes.begin(), lanes.end(), [n](const Lane& l) { return l.output == n; })) return n;
        return -1;
    }
    // Starts fully on or empty to match the effect, so adding a lane never changes the sound.
    // Returns the new lane's index, or -1 if there is no room or the effect already has a lane.
    int addLane(const std::string& guid, const std::string& name, bool effectIsOn) {
        const int output = freeOutput();
        if (output < 0 || guid.empty()
            || std::any_of(lanes.begin(), lanes.end(), [&](const Lane& l) { return l.fxGuid == guid; })) return -1;
        Lane lane;
        lane.output = output;
        lane.fxGuid = guid;
        lane.fxName = lane.alias = name;
        lane.restingOff = !effectIsOn;
        if (effectIsOn && pattern != songPattern) lane.blocks.paint(0, length); // the timeline only holds what is drawn
        for (auto& other : others) { // the output may have belonged to a deleted lane
            std::erase_if(other.parts, [output](const Part& p) { return p.output == output; });
            Part part { output, 0, {} };
            if (effectIsOn && other.number != songPattern) part.blocks.paint(0, other.length);
            other.parts.push_back(std::move(part));
        }
        lanes.push_back(std::move(lane));
        return int(lanes.size()) - 1;
    }
    // Adds a parameter to a macro without moving it. The new target, or null if there is no room
    // or a macro already drives that parameter.
    Target* addTarget(int macro, const std::string& guid, int param, double value, double macroValue) {
        if (macro < 0 || macro >= maxMacros || guid.empty() || param < 0) return nullptr;
        std::array<bool, maxTargets> taken {};
        for (const auto& m : macros) for (const auto& t : m.targets) {
            if (t.fxGuid == guid && t.param == param) return nullptr;
            taken[std::size_t(t.output)] = true;
        }
        const auto free = std::find(taken.begin(), taken.end(), false);
        if (free == taken.end()) return nullptr;
        Target target;
        target.output = int(free - taken.begin());
        target.fxGuid = guid;
        target.param = param;
        std::tie(target.from, target.to) = fitRange(value, macroValue);
        auto& list = macros[std::size_t(macro)].targets;
        list.push_back(std::move(target));
        return &list.back();
    }
    void moveLane(int from, int to) {
        const int count = int(lanes.size());
        if (from < 0 || to < 0 || from >= count || to >= count) return;
        if (from < to) std::rotate(lanes.begin() + from, lanes.begin() + from + 1, lanes.begin() + to + 1);
        else std::rotate(lanes.begin() + to, lanes.begin() + from, lanes.begin() + from + 1);
    }
    // Adds a chain in the first free number. Null if there is no room or it is already one.
    Chain* addChain(const std::string& guid, const std::string& name) {
        int number = 0;
        for (const auto& c : chains) {
            if (c.fxGuid == guid) return nullptr;
            if (c.number == number) ++number;
        }
        if (number == maxChains || guid.empty()) return nullptr;
        Chain chain;
        chain.number = number;
        chain.fxGuid = guid;
        chain.name = name;
        return &*chains.insert(chains.begin() + number, std::move(chain));
    }
    // Patterns that played the chain get the nearest one left, rather than a blend of its neighbours.
    void removeChain(int number) {
        std::erase_if(chains, [number](const Chain& c) { return c.number == number; });
        chainAt = withoutChain(number, chainAt);
        for (auto& other : others) other.chainAt = withoutChain(number, other.chainAt);
    }
    double withoutChain(int number, double at) const noexcept {
        if (chains.empty() || std::abs(at - (number + 1)) >= 0.5) return at;
        const auto away = [number](const Chain& c) { return std::abs(c.number - number); };
        return std::min_element(chains.begin(), chains.end(), [&](const Chain& a, const Chain& b) { return away(a) < away(b); })->number + 1;
    }
    double* chainAtOf(int number) noexcept {
        return number == pattern ? &chainAt : other(number) ? &const_cast<Pattern*>(other(number))->chainAt : nullptr;
    }
    // Patterns, by number from 0.
    const Pattern* other(int number) const noexcept {
        const auto it = std::find_if(others.begin(), others.end(), [number](const Pattern& p) { return p.number == number; });
        return it == others.end() ? nullptr : &*it;
    }
    bool hasPattern(int number) const noexcept { return number == pattern || other(number); }
    int patternCount() const noexcept { return int(others.size()) + (hasPattern(songPattern) ? 0 : 1); }
    std::string* nameOf(int number) noexcept {
        return number == pattern ? &patternName : other(number) ? &const_cast<Pattern*>(other(number))->name : nullptr;
    }
    const std::string* nameOf(int number) const noexcept { return const_cast<Sequence*>(this)->nameOf(number); }
    // Opens a pattern for editing. This only changes where it's kept, never what plays.
    bool openPattern(int number) {
        if (number == pattern) return true;
        const auto it = std::find_if(others.begin(), others.end(), [number](const Pattern& p) { return p.number == number; });
        if (it == others.end()) return false;
        const Pattern next = std::move(*it);
        others.erase(it);
        keep(closed());
        pattern = next.number;
        patternName = next.name;
        length = next.length;
        numerator = next.numerator;
        denominator = next.denominator;
        chainAt = next.chainAt;
        for (auto& lane : lanes) {
            const auto part = std::find_if(next.parts.begin(), next.parts.end(), [&](const Part& p) { return p.output == lane.output; });
            lane.length = part == next.parts.end() ? 0 : part->length;
            lane.blocks = part == next.parts.end() ? Blocks() : part->blocks;
        }
        if (!songHasBlocks()) std::erase_if(others, [](const Pattern& p) { return p.number == songPattern; }); // leaves no trace
        return true;
    }

    // The song timeline. A lane with nothing drawn there keeps playing its pattern.
    void openSong() {
        if (hasPattern(songPattern)) { openPattern(songPattern); return; }
        keep(closed());
        pattern = songPattern;
        patternName.clear();
        length = songTicks;
        for (auto& lane : lanes) { lane.length = 0; lane.blocks.clear(); }
    }
    bool drawnInSong(int output) const noexcept {
        if (pattern == songPattern)
            return std::any_of(lanes.begin(), lanes.end(), [output](const Lane& l) { return l.output == output && !l.blocks.empty(); });
        const auto* song = other(songPattern);
        return song && std::any_of(song->parts.begin(), song->parts.end(), [output](const Part& p) { return p.output == output && !p.blocks.empty(); });
    }
    bool songHasBlocks() const noexcept {
        return std::any_of(lanes.begin(), lanes.end(), [this](const Lane& l) { return drawnInSong(l.output); });
    }
    void clearSong() {
        playSong = true; // so the next one drawn plays
        if (pattern == songPattern) for (auto& lane : lanes) lane.blocks.clear();
        else std::erase_if(others, [](const Pattern& p) { return p.number == songPattern; });
    }
    // Adds a pattern in the first free number and opens it: a copy of the open one, or a blank one
    // that leaves every effect as it was before Rack Manager. Returns its number, or -1 if full.
    int addPattern(bool copy) {
        int number = 0;
        while (number < maxPatterns && hasPattern(number)) ++number;
        if (number == maxPatterns) return -1;
        if (pattern == songPattern) openPattern(others.front().number); // never copy the timeline
        keep(closed());
        pattern = number;
        if (copy && !patternName.empty()) patternName += " copy";
        else patternName.clear();
        if (!copy) for (auto& lane : lanes) {
            lane.length = 0;
            lane.blocks.clear();
            if (!lane.restingOff) lane.blocks.paint(0, length);
        }
        return number;
    }
    // The last pattern can't be deleted. Deleting the open one opens the nearest.
    bool removePattern(int number) {
        if (number == songPattern || patternCount() < 2 || !hasPattern(number)) return false;
        if (number == pattern) {
            const auto nearest = std::min_element(others.begin(), others.end(), [number](const Pattern& a, const Pattern& b) {
                const auto away = [number](const Pattern& p) { return p.number == songPattern ? 2 * maxPatterns : std::abs(p.number - number); };
                return away(a) < away(b); });
            openPattern(nearest->number);
        }
        std::erase_if(others, [number](const Pattern& p) { return p.number == number; });
        return true;
    }
    Tick lengthOf(const Lane& lane) const noexcept { return lane.length > 0 ? lane.length : length; }

private:
    Pattern closed() const {
        Pattern p { pattern, patternName, length, numerator, denominator, {}, chainAt };
        for (const auto& lane : lanes) p.parts.push_back({ lane.output, lane.length, lane.blocks });
        return p;
    }
    void keep(Pattern p) {
        others.insert(std::upper_bound(others.begin(), others.end(), p, [](const Pattern& a, const Pattern& b) { return a.number < b.number; }), std::move(p));
    }
};

// Undo by whole copies. Call commit() once per finished gesture.
template <typename State> class History {
public:
    explicit History(std::size_t steps = 100) : limit(steps) {}
    void commit(const State& before, const State& after) {
        if (before == after) return;
        past.push_back(before);
        if (past.size() > limit) past.erase(past.begin());
        future.clear();
    }
    bool undo(State& current) { return step(past, future, current); }
    bool redo(State& current) { return step(future, past, current); }
    bool canUndo() const noexcept { return !past.empty(); }
    bool canRedo() const noexcept { return !future.empty(); }
private:
    static bool step(std::vector<State>& from, std::vector<State>& to, State& current) {
        if (from.empty()) return false;
        to.push_back(std::move(current));
        current = std::move(from.back());
        from.pop_back();
        return true;
    }
    std::size_t limit;
    std::vector<State> past, future;
};
}
