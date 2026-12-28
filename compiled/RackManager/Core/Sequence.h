#pragma once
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
// The plugin's parameters in order: lane outputs, Enabled, Instance, macro knobs, macro outputs.
constexpr int firstMacroParameter = maxLanes + 2, firstTargetParameter = firstMacroParameter + maxMacros;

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

struct Sequence {
    Tick origin = 0, length = barsToTicks(4, 4, 4), grid = ticksPerQuarter / 2;
    int numerator = 4, denominator = 4; // the meter the length was chosen in, for drawing bars
    std::vector<Lane> lanes;   // in display order, which is separate from the FX chain order
    std::array<Macro, maxMacros> macros;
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
        if (effectIsOn) lane.blocks.paint(0, length);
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
    Tick lengthOf(const Lane& lane) const noexcept { return lane.length > 0 ? lane.length : length; }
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
