#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

// Musical time, and blocks drawn on it. Shared by Rack Manager's lanes and ModHub's gates.
// Needs neither JUCE nor REAPER.
namespace seq {
using Tick = std::int64_t;
constexpr Tick ticksPerQuarter = 960;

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
}
