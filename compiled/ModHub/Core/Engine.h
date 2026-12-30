#pragma once
#include "Hub.h"
#include <atomic>
#include <memory>

// Works out every target once per audio block. Nothing here allocates, locks or waits.
//
// A target's value is where it rests, plus how far each modulator moves it from there. So one modulator alone sweeps
// exactly the range it's given, several add up, and one that is off or gated leaves the parameter at rest. Those that
// scale multiply the total movement instead, and a route's own amount can be moved in the same way.
namespace hub {
struct Event { int offset = 0; int status = 0, a = 0, b = 0; };

struct Input {
    double beats = 0, bpm = 120;
    bool playing = false;
    int samples = 0;
    const float *left = nullptr, *right = nullptr, *sideLeft = nullptr, *sideRight = nullptr;
    const Event* events = nullptr;
    int eventCount = 0;
    std::array<float, maxModulators> knobs {}, seconds {};
};

class Engine {
public:
    struct Slot { // one modulator's state in one scene
        double value = 0, second = 0;   // from 0 to 1, after smoothing
        double phase = 0;               // where it is in its cycle, 0 to 1
        double weight = 0;              // how much of it gets through: depth and gate
        bool moving = false;
        double level = env::silence;    // a follower's, in dB
    };
    Engine() = default;
    ~Engine() { delete current; delete waiting.load(); delete retired.load(); }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Message thread. The audio thread picks it up at the next block, and gives back the old one to delete.
    void publish(const Hub& next) {
        delete retired.exchange(nullptr);
        delete waiting.exchange(new Hub(next));
    }
    void prepare(double sampleRate) noexcept {
        rate = sampleRate > 0 ? sampleRate : 44100;
        for (auto& scene : states) for (auto& s : scene) { s = {}; s.follower.prepare(rate); } // so a render always starts the same
        settled = false;
    }

    // position is the scene to play, 1 to 16, or somewhere between two.
    const std::array<float, maxTargets>& process(const Input& in, double position) noexcept {
        if (!retired.load(std::memory_order_acquire)) if (auto* next = waiting.exchange(nullptr, std::memory_order_acq_rel)) { retired.store(current, std::memory_order_release); current = next;
            riding = false; for (const auto& s : current->scenes) for (const auto& r : s.routes) riding = riding || r.rides(); }
        if (!current || in.samples <= 0) return values;
        const auto& hub = *current;
        const double seconds = in.samples / rate, quarters = seconds * in.bpm / 60;
        const double moved = in.beats - lastBeats;
        const bool jumped = !settled || std::abs(moved - (wasPlaying ? lastQuarters : 0)) > std::max(.05, lastQuarters * 3);
        blendTo(hub, position, quarters);
        for (int i = 0; i < in.eventCount; ++i) hear(in.events[i]);
        const Step step { in, seconds, jumped ? 0 : moved };
        for (const auto& scene : hub.scenes) if (mix[std::size_t(scene.number)] > 0) run(scene, step);
        for (const auto& t : hub.targets) {
            double total = 0;
            for (const auto& scene : hub.scenes) if (const auto share = mix[std::size_t(scene.number)]; share > 0) total += double(share) * targetIn(scene, t);
            values[std::size_t(t.output)] = float(std::clamp(total, 0.0, 1.0));
        }
        for (auto& c : channels) c.starts = 0;
        lastBeats = in.beats; lastQuarters = quarters; wasPlaying = in.playing; settled = true;
        return values;
    }
    const Slot& slot(int scene, int n) const noexcept { return states[std::size_t(scene)][std::size_t(n)].shown; }
    const Hub::Mix& playing() const noexcept { return mix; }
    int lastController() const noexcept { return lastCc; }

private:
    struct State {
        Slot shown;
        Type type = Type::shape;
        double clock = 0, shift = 0;    // cycles since the last start, and how far rate changes moved a synced one
        double raw = 0, gate = 1;
        double fade = 0;                // the envelope's level
        int stage = 0;                  // of the envelope: 0 idle, 1 attack, 2 decay and sustain, 3 release
        double peak = 1, releasedFrom = 0;
        bool loud = false, fresh = true;
        env::Follower follower;
    };
    struct Channel { int note = -1, held = 0, starts = 0, startedAt = 0; double velocity = 0, pressure = 0, bend = .5; std::array<bool, 128> down {}; std::array<float, 128> controllers {}; };
    struct Step { const Input& in; double seconds, moved; };

    void blendTo(const Hub& hub, double position, double quarters) noexcept {
        const auto goal = hub.mixAt(std::isfinite(position) ? position : 1);
        Hub::Mix next {};
        double furthest = 0;
        for (std::size_t n = 0; n < mix.size(); ++n) furthest = std::max(furthest, std::abs(double(goal[n] - mix[n])));
        // A glide takes the same time however far it goes, and every share covers the same part of its way.
        if (goal != target) { target = goal; from = mix; travelled = 0; }
        if (!settled || hub.morph <= 0 || furthest < 1e-6) { next = goal; travelled = 1; }
        else {
            travelled = std::min(1.0, travelled + quarters / hub.morph);
            for (std::size_t n = 0; n < mix.size(); ++n) next[n] = float(double(from[n]) + double(goal[n] - from[n]) * travelled);
        }
        // Scenes that were deleted can't take part.
        double sum = 0;
        for (std::size_t n = 0; n < next.size(); ++n) { if (!hub.scene(int(n))) next[n] = 0; sum += double(next[n]); }
        if (sum < 1e-6) next = goal; else for (auto& v : next) v = float(double(v) / sum);
        // A scene that comes in carries on from what is playing, so clocks and envelopes don't start over.
        const auto loudest = std::size_t(std::max_element(mix.begin(), mix.end()) - mix.begin());
        if (settled) for (std::size_t n = 0; n < next.size(); ++n) if (next[n] > 0 && mix[n] <= 0 && mix[loudest] > 0) for (std::size_t s = 0; s < maxModulators; ++s) states[n][s] = states[loudest][s];
        mix = next;
    }

    void hear(const Event& e) noexcept {
        const int kind = e.status & 0xf0;
        const auto a = std::size_t(e.a & 127);
        const double b = double(e.b & 127) / 127;
        if (kind < 0x80 || kind >= 0xf0) return;
        for (auto* c : { &channels[0], &channels[std::size_t((e.status & 15) + 1)] }) {
            if (kind == 0x90 && e.b > 0) {
                if (!c->down[a]) { c->down[a] = true; ++c->held; }
                c->note = int(a); c->velocity = b; c->pressure = 0; ++c->starts; c->startedAt = e.offset;
            } else if (kind == 0x80 || kind == 0x90) { if (c->down[a]) { c->down[a] = false; --c->held; } }
            else if (kind == 0xa0) { if (int(a) == c->note) c->pressure = b; }
            else if (kind == 0xb0) {
                c->controllers[a] = float(b);
                if (e.a >= 120) { c->held = 0; c->down.fill(false); } // all notes off and the like
            } else if (kind == 0xd0) c->pressure = double(a) / 127;
            else if (kind == 0xe0) { const int bend = (e.b & 127) << 7 | (e.a & 127); c->bend = bend >= 8192 ? .5 + (bend - 8192) / 16382.0 : bend / 16384.0; }
        }
        if (kind == 0xb0 && e.a < 120) lastCc = e.a;
    }

    // Where something ends up, once every route that matches has moved it from where it rests.
    template <class Match> double moved(const Scene& scene, double rest, Match&& match) const noexcept {
        double sum = 0, factor = 1;
        for (const auto& r : scene.routes) if (match(r)) {
            const auto& s = states[std::size_t(scene.number)][std::size_t(r.slot)].shown;
            const double value = range::valueAt(r.from, r.to, r.curve, r.second ? s.second : s.value), weight = s.weight * amount(scene, r);
            if (r.scales) factor *= 1 + weight * (value - 1); else sum += weight * (value - rest);
        }
        return std::clamp(rest + sum * factor, 0.0, 1.0);
    }
    double amount(const Scene& scene, const Route& r) const noexcept { return !riding || r.rides() ? 1 : moved(scene, 1, [&r](const auto& o) { return o.isOn(r); }); }
    double inner(const Scene& scene, int slot, Field field) const noexcept { return moved(scene, scene.restOf(slot, field), [=](const auto& r) { return !r.rides() && r.output < 0 && r.into == slot && r.field == field; }); }
    double targetIn(const Scene& scene, const Target& t) const noexcept { return moved(scene, t.rest, [&t](const auto& r) { return !r.rides() && r.output == t.output; }); }

    void run(const Scene& scene, const Step& step) noexcept {
        auto& all = states[std::size_t(scene.number)];
        std::array<Slot, maxModulators> next {}; // modulators that move each other all see the block before, so order doesn't matter
        for (const auto& m : scene.modulators) {
            auto& s = all[std::size_t(m.slot)];
            if (s.type != m.type) { auto f = s.follower; s = {}; s.follower = f; s.type = m.type; }
            next[std::size_t(m.slot)] = advance(scene, m, s, step);
        }
        for (std::size_t n = 0; n < next.size(); ++n) all[n].shown = next[n];
    }

    Slot advance(const Scene& scene, const Modulator& m, State& s, const Step& step) noexcept {
        const auto& in = step.in;
        const auto& notes = channels[std::size_t(std::clamp(m.channel, 0, 16))];
        const double factor = rateFactor(inner(scene, m.slot, Field::rate)), offset = inner(scene, m.slot, Field::phase);
        double second = 0;
        Slot out;
        switch (m.type) {
            case Type::shape: case Type::random: {
                const double cycles = turn(m, s, notes, step, factor);
                const bool ended = m.fromNotes && m.once && cycles >= 1;
                const double at = m.type == Type::random ? cycles : ended ? 1 : cycles + offset;
                out.phase = ended ? 1 : at - std::floor(at);
                out.moving = m.fromNotes ? s.clock > 0 && !ended : !m.sync || in.playing;
                s.raw = m.type == Type::random ? randomAt(m, cycles) : m.steps ? stepAt(m, out.phase) : evaluate(m.points, out.phase);
                break;
            }
            case Type::envelope: s.raw = envelope(m, s, notes, step); out.moving = s.stage != 0; out.phase = s.stage; break;
            case Type::follower: listen(m, s, in); s.raw = s.follower.value(); out.level = env::toDb(s.follower.envelope()); out.moving = true; break;
            case Type::note: if (notes.note >= 0) s.raw = std::clamp(double(notes.note - m.low) / std::max(1, m.high - m.low), 0.0, 1.0); break;
            case Type::velocity: s.raw = notes.velocity; break;
            case Type::pressure: s.raw = notes.held > 0 ? notes.pressure : 0; break;
            case Type::controller: s.raw = double(notes.controllers[std::size_t(std::clamp(m.number, 0, 127))]); break;
            case Type::bend: s.raw = notes.bend; break;
            case Type::knob: s.raw = double(in.knobs[std::size_t(m.slot)]); break;
            case Type::pad: s.raw = double(in.knobs[std::size_t(m.slot)]); second = double(in.seconds[std::size_t(m.slot)]); break;
        }
        const double share = m.smooth <= 0 || s.fresh ? 1 : 1 - std::exp(-step.seconds / (m.smooth * .001));
        out.value = s.shown.value + (std::clamp(s.raw, 0.0, 1.0) - s.shown.value) * share;
        out.second = s.shown.second + (std::clamp(second, 0.0, 1.0) - s.shown.second) * share;
        // Stopped, everything gets through, as Rack Manager's lanes do.
        const bool open = !m.gated || !in.playing || m.gate.contains(floorMod(toTick(in.beats), std::max<Tick>(1, scene.length)));
        const double fade = scene.gateFade <= 0 || s.fresh ? 1 : step.seconds / (scene.gateFade * .001);
        s.gate = open ? std::min(1.0, s.gate + fade) : std::max(0.0, s.gate - fade);
        out.weight = m.on ? s.gate * inner(scene, m.slot, Field::depth) : 0;
        s.fresh = false;
        return out;
    }

    // Cycles since the start: of the song, of the last note, or of time itself.
    static double turn(const Modulator& m, State& s, const Channel& notes, const Step& step, double factor) noexcept {
        const auto& in = step.in;
        const double period = std::max(1. / 64, m.beats), hz = std::max(.001, m.hz);
        if (!m.fromNotes && m.sync) {
            // Rate changes shift the position rather than scale it, or every change would jump.
            if (s.fresh || step.moved == 0) { if (in.playing) s.shift = 0; }
            else s.shift += step.moved / period * (factor - 1);
            return in.beats / period + s.shift;
        }
        const double perSecond = (m.sync ? in.bpm / 60 / period : hz) * factor;
        if (m.fromNotes && notes.starts > 0) { s.clock = perSecond * (in.samples - notes.startedAt) / in.samples * step.seconds; return s.clock; }
        const double before = s.clock;
        if (!m.fromNotes || s.clock > 0) s.clock += perSecond * step.seconds; // waits for the first note
        if (!m.once && s.clock > 1e6) s.clock -= 1e6;
        return m.fromNotes ? s.clock : before;
    }
    static double stepAt(const Modulator& m, double phase) noexcept {
        const int count = int(m.levels.size());
        if (count == 0) return 0;
        const double at = std::min(phase * count, count - 1e-9);
        const int n = int(at);
        const double part = at - n, glide = std::clamp(m.glide, 0.0, 1.0);
        const double t = glide < 1e-6 ? 0 : std::clamp((part - (1 - glide)) / glide, 0.0, 1.0);
        return m.levels[std::size_t(n)] + (m.levels[std::size_t((n + 1) % count)] - m.levels[std::size_t(n)]) * t;
    }
    // The same place in the song always gives the same value, so renders match and loops repeat.
    static double randomAt(const Modulator& m, double cycles) noexcept {
        const double whole = std::floor(cycles), part = cycles - whole;
        const auto pick = [&](double n) {
            auto x = std::uint64_t(std::int64_t(n)) * 0x9e3779b97f4a7c15ull + std::uint64_t(m.seed) * 0xd1b54a32d192ed03ull;
            x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull; x ^= x >> 27; x *= 0x94d049bb133111ebull; x ^= x >> 31;
            return double(x >> 11) / double(1ull << 53);
        };
        const double glide = std::clamp(m.glide, 0.0, 1.0), t = glide < 1e-6 ? 0 : std::clamp((part - (1 - glide)) / glide, 0.0, 1.0);
        const double a = pick(whole), b = pick(whole + 1);
        return a + (b - a) * (t * t * (3 - 2 * t));
    }
    void listen(const Modulator& m, State& s, const Input& in) noexcept {
        s.follower.set(m.follow);
        const float *l = m.sidechain ? in.sideLeft : in.left, *r = m.sidechain ? in.sideRight : in.right;
        for (int i = 0; i < in.samples; ++i) s.follower.tick(l ? double(l[i]) : 0, r ? double(r[i]) : l ? double(l[i]) : 0);
    }
    double envelope(const Modulator& m, State& s, const Channel& notes, const Step& step) noexcept {
        const auto start = [&](double velocity) { s.stage = 1; s.peak = 1 - std::clamp(m.byVelocity, 0.0, 1.0) * (1 - velocity); };
        const auto stop = [&] { if (s.stage == 1 || s.stage == 2) { s.stage = 3; s.releasedFrom = s.fade; } };
        double time = step.seconds;
        if (m.fromSound) {
            listen(m, s, step.in);
            const double level = env::toDb(s.follower.envelope());
            if (!s.loud && level >= m.threshold) { s.loud = true; start(1); }
            else if (s.loud && level < m.threshold - 6) { s.loud = false; stop(); }
        } else if (notes.starts > 0) {
            // What came before the note, then the note.
            const double before = time * notes.startedAt / std::max(1, step.in.samples);
            progress(m, s, before);
            time -= before;
            start(notes.velocity);
        } else if (notes.held == 0) stop();
        progress(m, s, time);
        if (!m.fromSound && notes.starts > 0 && notes.held == 0) stop(); // on and off within one block
        return s.fade;
    }
    static void progress(const Modulator& m, State& s, double time) noexcept {
        for (int turns = 0; time > 0 && turns < 4; ++turns) {
            if (s.stage == 1) { // rises in a straight line, from wherever it was
                const double whole = std::max(.0001, m.attack * .001), left = std::max(0.0, s.peak - s.fade) / std::max(1e-9, s.peak) * whole;
                if (time < left) { s.fade += time / whole * s.peak; return; }
                s.fade = s.peak; s.stage = 2; time -= left;
            } else if (s.stage == 2) { // then falls away towards the sustain, there to within 1%
                const double goal = std::clamp(m.sustain, 0.0, 1.0) * s.peak;
                s.fade = goal + (s.fade - goal) * std::exp(-4.6 * time / std::max(.0001, m.decay * .001));
                return;
            } else if (s.stage == 3) {
                s.fade *= std::exp(-4.6 * time / std::max(.0001, m.release * .001));
                if (s.fade < .002) { s.fade = 0; s.stage = 0; }
                return;
            } else { s.fade = 0; return; }
        }
    }

    std::atomic<const Hub*> waiting { nullptr }, retired { nullptr };
    const Hub* current = nullptr;
    double rate = 44100, lastBeats = 0, lastQuarters = 0, travelled = 1;
    bool wasPlaying = false, settled = false;
    bool riding = false;                // some route moves another's amount
    int lastCc = -1;
    Hub::Mix mix {}, target {}, from {};
    std::array<Channel, 17> channels {}; // 0 hears every channel
    std::array<std::array<State, maxModulators>, maxScenes> states {};
    std::array<float, maxTargets> values {};
};
}
