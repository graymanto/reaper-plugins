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
    static constexpr int blockCapacity = 8192; // shared by all lanes
    struct LaneData {
        bool used = false, mute = false, solo = false, restingOff = false;
        Switching switching = Switching::bypass;
        double fadeMs = 0;
        Tick length = 0;
        int first = 0, count = 0;
    };
    struct TargetData { int macro = -1; double from = 0, to = 1, curve = 0; }; // macro is -1 when unused
    std::array<TargetData, maxTargets> targets {};
    bool anySolo = false;
    Tick origin = 0;
    std::array<LaneData, maxLanes> outputs {}; // by output number, not display order
    std::array<Block, blockCapacity> blocks {};

    // False if the sequence can't be played, in which case target must not be published.
    static bool compile(const Sequence& source, Snapshot& target) {
        target = {};
        target.origin = source.origin;
        int used = 0;
        for (const auto& lane : source.lanes) {
            const Tick length = source.lengthOf(lane);
            if (lane.output < 0 || lane.output >= maxLanes || length <= 0) return false;
            auto& out = target.outputs[std::size_t(lane.output)];
            if (out.used) return false;
            out = { true, lane.mute, lane.solo, lane.restingOff, lane.switching,
                    std::isfinite(lane.fadeMs) ? std::max(0.0, lane.fadeMs) : 0.0, length, used, 0 };
            for (const auto& block : lane.blocks.all()) {
                if (block.start >= length) break; // kept in the sequence, but outside this loop
                if (used == blockCapacity) return false;
                target.blocks[std::size_t(used++)] = block;
                ++out.count;
            }
            target.anySolo = target.anySolo || (lane.solo && !lane.mute);
        }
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

    enum class State { resting, off, on };
    State stateAt(int output, Tick position) const noexcept {
        const auto& lane = outputs[std::size_t(output)];
        if (!lane.used) return State::resting;
        if (lane.mute || (anySolo && !lane.solo)) return State::off;
        if (position < origin) return State::resting;
        const Tick phase = floorMod(position - origin, lane.length);
        const auto* begin = blocks.data() + lane.first;
        const auto* end = begin + lane.count;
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

class Engine {
public:
    void prepare(double sampleRate) noexcept {
        rate = sampleRate > 0 ? sampleRate : 44100.0;
        settled = false;
    }
    // quarters is the project position at the start of the block. Every block is worked out
    // from it alone, so seeking and looping can't leave a lane in the wrong state.
    const std::array<float, maxLanes>& process(const Snapshot& s, double quarters, bool running, int samples) noexcept {
        const bool usable = running && std::isfinite(quarters);
        const Tick position = usable ? toTick(quarters) : 0;
        for (int n = 0; n < maxLanes; ++n) {
            const auto& lane = s.outputs[std::size_t(n)];
            const auto state = usable ? s.stateAt(n, position) : Snapshot::State::resting;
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
