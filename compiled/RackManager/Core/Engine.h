#pragma once
#include "Sequence.h"
#include <atomic>
#include <thread>

// Turns a sequence into one output value per lane, once per audio block.
//
// Outputs mean "how far off is this effect": 0 leaves it as it is, 1 turns it off.
// A link to :bypass uses the value directly. A link to :wet starts from the effect's
// own wet level and scales down. So a plugin that has not run yet changes nothing.
namespace rack {
struct Snapshot {
    static constexpr int blockCapacity = 16384; // shared by all lanes and patterns
    struct LaneData {
        bool used = false, mute = false, solo = false, restingOff = false;
        Switching switching = Switching::bypass;
        double fadeMs = 0;
    };
    struct LoopData { Tick length = 0; int first = 0, count = 0; };
    struct TargetData { int macro = -1; double from = 0, to = 1, curve = 0; }; // macro is -1 when unused
    std::array<TargetData, maxTargets> targets {};
    struct ChainData { bool used = false; float level = 1; };
    std::array<ChainData, maxChains> chains {}; // by number
    ChainSource chainSource = ChainSource::selector;
    int chainMacro = 0;
    double chainFadeMs = 0;
    bool constantPower = false;
    std::array<double, maxPatterns> chainAt {}; // by pattern
    bool anySolo = false;
    Tick origin = 0;
    std::array<LaneData, maxLanes> outputs {}; // by output number, not display order
    std::array<bool, maxPatterns> patterns {};
    std::array<std::array<LoopData, maxLanes>, maxPatterns> loops {}; // by pattern, then output
    std::array<LoopData, maxLanes> song {}; // by output; an empty one leaves the lane to its pattern
    bool switchAtBar = true;
    std::array<Block, blockCapacity> blocks {};

    // False if the sequence can't be played, in which case target must not be published.
    static bool compile(const Sequence& source, Snapshot& target) {
        target = {};
        target.origin = source.origin;
        target.switchAtBar = source.switchAtBar;
        int used = 0;
        const auto add = [&](int pattern, int output, Tick length, const Blocks& drawn) {
            if (length <= 0) return false;
            if (pattern == songPattern && !source.playSong) return true;
            auto& loop = pattern == songPattern ? target.song[std::size_t(output)] : target.loops[std::size_t(pattern)][std::size_t(output)];
            loop = { length, used, 0 };
            for (const auto& block : drawn.all()) {
                if (block.start >= length) break; // kept in the sequence, but outside this loop
                if (used == blockCapacity) return false;
                target.blocks[std::size_t(used++)] = block;
                ++loop.count;
            }
            return true;
        };
        std::array<bool, maxPatterns + 1> seen {};
        if (source.pattern < 0 || source.pattern > songPattern) return false;
        seen[std::size_t(source.pattern)] = true;
        for (const auto& lane : source.lanes) {
            if (lane.output < 0 || lane.output >= maxLanes) return false;
            auto& out = target.outputs[std::size_t(lane.output)];
            if (out.used) return false;
            out = { true, lane.mute, lane.solo, lane.restingOff, lane.switching,
                    std::isfinite(lane.fadeMs) ? std::max(0.0, lane.fadeMs) : 0.0 };
            if (!add(source.pattern, lane.output, source.lengthOf(lane), lane.blocks)) return false;
            target.anySolo = target.anySolo || (lane.solo && !lane.mute);
        }
        for (const auto& other : source.others) {
            if (other.number < 0 || other.number > songPattern || seen[std::size_t(other.number)]) return false;
            seen[std::size_t(other.number)] = true;
            for (const auto& part : other.parts)
                if (part.output >= 0 && part.output < maxLanes && target.outputs[std::size_t(part.output)].used
                    && !add(other.number, part.output, part.length > 0 ? part.length : other.length, part.blocks)) return false;
        }
        std::copy_n(seen.begin(), maxPatterns, target.patterns.begin());
        for (const auto& c : source.chains) {
            if (c.number < 0 || c.number >= maxChains || target.chains[std::size_t(c.number)].used) return false;
            target.chains[std::size_t(c.number)] = { true, float(std::clamp(c.level, 0.0, 1.0)) };
        }
        target.chainSource = source.chainSource;
        target.chainMacro = std::clamp(source.chainMacro, 0, maxMacros - 1);
        target.chainFadeMs = std::isfinite(source.chainFadeMs) ? std::max(0.0, source.chainFadeMs) : 0.0;
        target.constantPower = source.constantPower;
        if (source.pattern < maxPatterns) target.chainAt[std::size_t(source.pattern)] = source.chainAt;
        for (const auto& other : source.others) if (other.number < maxPatterns) target.chainAt[std::size_t(other.number)] = other.chainAt;
        for (int m = 0; m < maxMacros; ++m) for (const auto& t : source.macros[std::size_t(m)].targets) {
            if (t.output < 0 || t.output >= maxTargets) return false;
            auto& out = target.targets[std::size_t(t.output)];
            if (out.macro >= 0) return false;
            out = { m, t.from, t.to, t.curve };
        }
        return true;
    }

    // An output nothing uses keeps its value, so a link that outlives its target for a moment stays put.
    float targetValue(int output, const std::array<float, maxMacros>& knobs, float unused) const noexcept {
        const auto& t = targets[std::size_t(output)];
        return t.macro < 0 ? unused : float(valueAt(t.from, t.to, t.curve, double(knobs[std::size_t(t.macro)])));
    }

    // Where the blend should be, or 0 to leave it alone. A macro sweeps evenly from the first chain to the last.
    double chainPosition(double selector, const std::array<float, maxMacros>& knobs, int pattern) const noexcept {
        if (chainSource == ChainSource::selector) return selector;
        if (chainSource == ChainSource::pattern) return patterns[std::size_t(pattern)] ? chainAt[std::size_t(pattern)] : 0;
        return chainAtFraction(double(knobs[std::size_t(chainMacro)]));
    }
    double chainAtFraction(double fraction) const noexcept {
        std::array<int, maxChains> stops {};
        int count = 0;
        for (int n = 0; n < maxChains; ++n) if (chains[std::size_t(n)].used) stops[std::size_t(count++)] = n + 1;
        if (count == 0) return 0;
        const double x = std::clamp(fraction, 0.0, 1.0) * (count - 1);
        const int first = std::min(int(x), count - 1), next = std::min(first + 1, count - 1);
        return stops[std::size_t(first)] + (x - first) * (stops[std::size_t(next)] - stops[std::size_t(first)]);
    }
    using ChainMix = std::array<float, maxChains>;
    // Shares that add up to 1, between the nearest chains either side. Numbers with no chain are skipped over.
    ChainMix chainMix(double position) const noexcept {
        ChainMix mix {};
        int below = -1, above = -1;
        for (int n = 0; n < maxChains; ++n) if (chains[std::size_t(n)].used) {
            if (n + 1 <= position) below = n;
            else if (above < 0) above = n;
        }
        if (below < 0 || above < 0) { if (below >= 0 || above >= 0) mix[std::size_t(std::max(below, above))] = 1; return mix; }
        const double share = (position - (below + 1)) / (above - below);
        mix[std::size_t(below)] = float(1 - share);
        mix[std::size_t(above)] = float(share);
        return mix;
    }
    float chainLevel(int number, float share) const noexcept {
        const auto& c = chains[std::size_t(number)];
        return c.used ? c.level * (constantPower ? std::sqrt(share) : share) : 0.0f;
    }
    float chainOutput(int number, float share) const noexcept {
        const float level = chainLevel(number, share);
        return chainFlipped(number) && chains[std::size_t(number)].used ? 1 - level : level;
    }

    enum class State { resting, off, on };
    // A pattern that doesn't exist leaves every effect as it was.
    State stateAt(int output, Tick position, int pattern = 0) const noexcept {
        const auto& lane = outputs[std::size_t(output)];
        if (!lane.used) return State::resting;
        if (lane.mute || (anySolo && !lane.solo)) return State::off;
        const bool fromSong = song[std::size_t(output)].count > 0;
        const auto& loop = fromSong ? song[std::size_t(output)] : loops[std::size_t(pattern)][std::size_t(output)];
        if (position < origin || (!fromSong && !patterns[std::size_t(pattern)]) || loop.length <= 0) return State::resting;
        const Tick phase = floorMod(position - origin, loop.length);
        const auto* begin = blocks.data() + loop.first;
        const auto* end = begin + loop.count;
        const auto* next = std::upper_bound(begin, end, phase, [](Tick v, const Block& b) { return v < b.start; });
        return next != begin && phase < (next - 1)->end ? State::on : State::off;
    }
};

// The editor publishes; the audio thread tries once per block and never waits.
class SnapshotExchange {
public:
    void publish(const Snapshot& snapshot) noexcept {
        while (guard.test_and_set(std::memory_order_acquire)) std::this_thread::yield();
        current = snapshot;
        ++revision;
        guard.clear(std::memory_order_release);
    }
    bool tryRead(Snapshot& target, unsigned& lastRevision) const noexcept {
        if (guard.test_and_set(std::memory_order_acquire)) return false;
        const bool changed = lastRevision != revision;
        if (changed) { target = current; lastRevision = revision; }
        guard.clear(std::memory_order_release);
        return changed;
    }
private:
    mutable std::atomic_flag guard = ATOMIC_FLAG_INIT;
    Snapshot current;
    unsigned revision = 1;
};

// Decides which pattern plays. One asked for during a bar waits for the next, unless playback
// has only just started or jumped. Positions are in quarter notes.
class PatternSwitch {
public:
    // A change just after the bar line counts as on time. Automation drawn on the line reaches us
    // up to a block late, and so do fingers; without this it would wait a whole bar.
    static constexpr double grace = 0.25;
    int next(int wanted, bool atBar, bool running, double quarters, double bar) noexcept {
        const bool crossed = !wasRunning || std::abs(bar - lastBar) > 1e-6 || quarters < lastQuarters;
        const double blocks = std::clamp(2 * (quarters - lastQuarters), 0.0, 0.5); // large blocks can be later still
        if (!running || !atBar || crossed || quarters - bar < std::max(grace, blocks)) active = wanted;
        wasRunning = running;
        lastBar = bar;
        lastQuarters = quarters;
        return active;
    }
private:
    int active = 0;
    bool wasRunning = false;
    double lastBar = 0, lastQuarters = 0;
};

// Moves the mix towards where it should be, so that jumping between chains is a crossfade.
class ChainBlend {
public:
    void prepare(double sampleRate) noexcept { rate = sampleRate > 0 ? sampleRate : 44100.0; settled = false; }
    const Snapshot::ChainMix& process(const Snapshot& s, double position, int samples) noexcept {
        if (!(position > 0)) return mix; // includes NaN
        const auto target = s.chainMix(position);
        float furthest = 0;
        for (std::size_t n = 0; n < mix.size(); ++n) furthest = std::max(furthest, std::abs(target[n] - mix[n]));
        const double step = s.chainFadeMs > 0 ? samples / (s.chainFadeMs * 0.001 * rate) : 1;
        // Every share covers the same fraction of its way, so they still add up to 1.
        if (!settled || double(furthest) <= step) mix = target;
        else for (std::size_t n = 0; n < mix.size(); ++n) mix[n] += (target[n] - mix[n]) * float(step / double(furthest));
        settled = true;
        return mix;
    }
private:
    double rate = 44100;
    bool settled = false;
    Snapshot::ChainMix mix {};
};

class Engine {
public:
    void prepare(double sampleRate) noexcept {
        rate = sampleRate > 0 ? sampleRate : 44100.0;
        settled = false;
    }
    // quarters is the project position at the start of the block. Every block is worked out
    // from it alone, so seeking and looping can't leave a lane in the wrong state.
    const std::array<float, maxLanes>& process(const Snapshot& s, double quarters, bool running, int samples, int pattern = 0) noexcept {
        const bool usable = running && std::isfinite(quarters);
        const Tick position = usable ? toTick(quarters) : 0;
        for (int n = 0; n < maxLanes; ++n) {
            const auto& lane = s.outputs[std::size_t(n)];
            const auto state = usable ? s.stateAt(n, position, pattern) : Snapshot::State::resting;
            auto& value = values[std::size_t(n)];
            const float target = valueFor(lane, state);
            const bool fade = settled && lane.used && lane.switching == Switching::wetFade
                           && lane.fadeMs > 0 && state != Snapshot::State::resting;
            if (!fade) { value = target; continue; }
            const float step = float(samples / (lane.fadeMs * 0.001 * rate));
            value = value < target ? std::min(target, value + step) : std::max(target, value - step);
        }
        settled = usable;
        return values;
    }
private:
    static float valueFor(const Snapshot::LaneData& lane, Snapshot::State state) noexcept {
        if (state == Snapshot::State::on) return 0.0f;
        if (state == Snapshot::State::off) return 1.0f;
        return lane.used && lane.restingOff ? 1.0f : 0.0f;
    }
    double rate = 44100;
    bool settled = false; // false for the first block after stopping, so playback doesn't open with a fade
    std::array<float, maxLanes> values {};
};
}
