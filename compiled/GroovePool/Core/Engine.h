#pragma once
#include "Groove.h"
#include <utility>

namespace groove {
struct Event { int at = 0; std::uint8_t status = 0, a = 0, b = 0; };
struct Transport { bool playing = false; double beat = 0, tempo = 120, barStart = 0, barLength = 4; };

// Counted from the start of a bar, so grooves of whole bars line up in any time signature.
inline double place(const Transport& t, double beat) { return beat - t.barStart + double(std::llround(t.barStart / t.barLength)) * t.barLength; }

// Holds every message for the same time, the look-ahead, and notes a little more or less than that.
class Engine {
public:
    void prepare(double sampleRate) { rate = sampleRate > 0 ? sampleRate : 48000; pool.reserve(maxNotes); due.reserve(maxNotes * 2); reset(); }
    void reset() { pool.clear(); due.clear(); current.fill(0); owner.fill(0); lastId = 0; now = 0; wasPlaying = false; }

    // ahead: the look-ahead in samples, which the host makes up for. Calls out(sample, status, a, b) in time order.
    template <class Send>
    void process(const Settings& s, const Transport& t, int ahead, const Event* in, int count, int samples, Send&& send) {
        const double perSample = std::max(1.0, t.tempo) / 60 / rate;
        if (wasPlaying && !t.playing) endAll(now);
        wasPlaying = t.playing;
        for (int i = 0; i < count; ++i) {
            const auto& e = in[i];
            const int kind = e.status & 0xf0, slot = (e.status & 15) * 128 + (e.a & 127);
            const long long at = now + e.at;
            if (kind == 0x90 && e.b > 0) {
                finish(slot, at);
                long long shift = 0;
                int velocity = e.b;
                if (s.on && t.playing && s.filter.has((e.status & 15) + 1, e.a)) { // the rest only wait, to stay in step
                    const double beat = place(t, t.beat + e.at * perSample), pos = beat / s.shape.beats;
                    double beats = (move(s, pos) - pos) * s.shape.beats;
                    if (s.random > 0) beats += s.random * randomSeconds * perSample * rate * (chance(beat, slot) * 2 - 1);
                    shift = std::llround(beats / perSample);
                    const double loud = loudness(s, pos) * (1 + s.random * .3 * (chance(beat + 1000003, slot) * 2 - 1));
                    velocity = std::clamp(int(std::lround(e.b * loud)), 1, 127);
                }
                if (pool.size() < maxNotes) {
                    const long long delay = std::max(0LL, ahead + shift);
                    pool.push_back({ at + delay, never, delay, ++lastId, std::uint8_t(e.status & 15), e.a, std::uint8_t(velocity), false });
                    current[size_t(slot)] = lastId;
                }
            } else if (kind == 0x80 || kind == 0x90) finish(slot, at);
            else {
                if (kind == 0xb0 && (e.a == 120 || e.a == 123)) endAll(at);
                if (due.size() < due.capacity()) due.push_back({ at + ahead, 1, 0, e.status, e.a, e.b });
            }
        }
        deliver(samples, send);
        now += samples;
    }

private:
    static constexpr long long never = 1LL << 62;
    static constexpr size_t maxNotes = 2048;
    struct Note { long long start = 0, end = never, delay = 0; unsigned id = 0; std::uint8_t channel = 0, pitch = 0, velocity = 0; bool started = false; };
    struct Due { long long at = 0; int rank = 0; unsigned id = 0; std::uint8_t status = 0, a = 0, b = 0; };

    static double chance(double beat, int slot) { // by place in the song, so every pass is the same
        auto x = std::uint64_t(std::llround(beat * 96) + (1LL << 40)) * 2053 + std::uint64_t(slot);
        x += 0x9e3779b97f4a7c15ull; x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull; x ^= x >> 27; x *= 0x94d049bb133111ebull; x ^= x >> 31;
        return double(x >> 32) / 4294967296.0;
    }
    // A note keeps its length: its end moves as far as its start did.
    void finish(int slot, long long at) {
        const unsigned id = std::exchange(current[size_t(slot)], 0u);
        if (id) for (auto& n : pool) if (n.id == id) n.end = std::max(n.start + 1, at + n.delay);
    }
    void endAll(long long at) {
        std::erase_if(pool, [at](const Note& n) { return !n.started && n.start >= at; });
        for (auto& n : pool) n.end = std::min(n.end, std::max(n.start + 1, at));
        current.fill(0);
    }
    template <class Send> void deliver(int samples, Send& send) {
        const long long until = now + samples;
        const size_t waiting = due.size(); // other messages, still in the order they came
        for (auto& n : pool) {
            if (!n.started && n.start < until && due.size() < due.capacity()) { n.started = true; due.push_back({ n.start, 2, n.id, std::uint8_t(0x90 | n.channel), n.pitch, n.velocity }); }
            if (n.started && n.end < until && due.size() < due.capacity()) { due.push_back({ n.end, 0, n.id, std::uint8_t(0x80 | n.channel), n.pitch, 0 }); n.id = 0; }
        }
        std::erase_if(pool, [](const Note& n) { return n.id == 0; });
        for (size_t i = 0; i < waiting; ++i) due[i].id = unsigned(i); // keeps controllers in order
        std::sort(due.begin(), due.end(), [](const Due& a, const Due& b) { return a.at != b.at ? a.at < b.at : a.rank != b.rank ? a.rank < b.rank : a.id < b.id; });
        size_t sent = 0;
        for (; sent < due.size() && due[sent].at < until; ++sent) {
            const auto& d = due[sent];
            const int at = int(std::clamp(d.at - now, 0LL, (long long)samples - 1));
            if (d.rank == 1) { send(at, d.status, d.a, d.b); continue; }
            auto& holder = owner[size_t((d.status & 15) * 128 + d.a)]; // moved notes can overlap: only the newest one's end counts
            if (d.rank == 0) { if (holder == d.id) { holder = 0; send(at, d.status, d.a, d.b); } continue; }
            if (holder != 0) send(at, std::uint8_t(0x80 | (d.status & 15)), d.a, std::uint8_t(0));
            holder = d.id;
            send(at, d.status, d.a, d.b);
        }
        due.erase(due.begin(), due.begin() + long(sent));
    }

    double rate = 48000;
    std::vector<Note> pool;
    std::vector<Due> due;
    std::array<unsigned, 2048> current {}, owner {};
    unsigned lastId = 0;
    long long now = 0;
    bool wasPlaying = false;
};
}
