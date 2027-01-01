#pragma once
#include "../../Shared/Scale.h"
#include "../../Shared/Beat.h"
#include <cmath>

// Turns held notes into an arpeggio, and keeps notes in a scale. Works on any MIDI, one block at a time.
// What a step plays depends only on its place in the song, so a render from any bar is the same.
namespace notes {
inline constexpr int maxSteps = 32, maxHeld = 32, maxRepeats = 8;

struct Step {
    bool on = true;
    int velocity = 100; // percent of the played velocity, 1 to 200
    int gate = 80;      // percent of the step, 5 to 200
    int shift = 0;      // notes of the scale, or semitones without one, -12 to 12
    int repeats = 1;    // 1 to maxRepeats
    int chance = 100;   // percent
    int every = 1, turn = 1; // plays on this turn of every so many times round, up to 8
    bool operator==(const Step&) const = default;
};
struct Pattern {
    std::array<Step, maxSteps> steps {};
    int length = 8;
    bool operator==(const Pattern&) const = default;
    void tidy() {
        length = std::clamp(length, 1, maxSteps);
        for (auto& s : steps) {
            s.velocity = std::clamp(s.velocity, 1, 200); s.gate = std::clamp(s.gate, 5, 200); s.shift = std::clamp(s.shift, -12, 12);
            s.repeats = std::clamp(s.repeats, 1, maxRepeats); s.chance = std::clamp(s.chance, 0, 100);
            s.every = std::clamp(s.every, 1, 8); s.turn = std::clamp(s.turn, 1, s.every);
        }
    }
};

enum class Order { up, down, upDown, downUp, played, random, chord };

struct Settings {
    bool arp = true, latch = false, followSong = true;
    Order order = Order::up;
    int octaves = 1;
    double rate = .25;  // quarter notes in a step
    double swing = 0;   // how late every second step is, as a part of a step, 0 to 0.5
    double gate = 1;    // scales every step's length
    bool snap = false;
    Scale scale;
    Snap how = Snap::nearest;
    Pattern pattern;
};

struct Transport { bool playing = false; double beat = 0, tempo = 120; };
// A host can send nonsense for a moment, such as while a project loads. With no place in the song, it counts as stopped.
inline Transport sane(Transport t) { t.tempo = song::saneTempo(t.tempo); if (!(std::abs(t.beat) <= song::farthest)) { t.playing = false; t.beat = 0; } return t; }
struct Event { int at = 0; std::uint8_t status = 0, a = 0, b = 0; };

class Engine {
public:
    void prepare(double sampleRate) { rate = sampleRate > 0 ? sampleRate : 48000; reset(); }
    void reset() { held = {}; heldCount = 0; sounding = {}; soundCount = 0; mapped.fill(0); doubled.fill(0); pedal = false; clock = expected = origin = 0; wasPlaying = false; firedStep = noStep; arpWas = false; }

    int currentStep() const { return heldCount > 0 ? shownStep : -1; }
    int heldNotes() const { return heldCount; }

    // Calls out(sample, status, a, b) in time order. Input must be in time order too.
    template <class Out>
    void process(const Settings& s, const Transport& host, const Event* in, int count, int samples, Out&& out) {
        const auto transport = sane(host);
        const double perSample = std::max(1.0, transport.tempo) / 60.0 / rate;
        if (transport.playing != wasPlaying || (transport.playing && std::abs(transport.beat - expected) > .01)) {
            silence(0, out); // started, stopped, looped or moved
            clock = expected = transport.playing ? transport.beat : 0;
            origin = clock;
            firedStep = noStep;
            wasPlaying = transport.playing;
        }
        if (s.arp != arpWas) { silence(0, out); arpWas = s.arp; firedStep = noStep; origin = clock; }
        if (!holding(s)) dropReleased();
        // The host's position drifts by rounding, so carry on from exactly where the last block ended.
        const double start = transport.playing ? transport.beat : clock;
        double from = expected;
        const double end = start + samples * perSample;
        const auto sampleOf = [&](double beat) { return std::max(0, int(std::ceil((beat - start) / perSample - 1e-4))); };

        int next = 0, time = 0;
        for (;;) {
            Hit hit;
            const bool hasHit = s.arp && heldCount > 0 && find(s, from, end, hit);
            const int hitAt = hasHit ? std::max(time, sampleOf(hit.beat)) : samples;
            const int inAt = next < count ? std::clamp(in[next].at, time, std::max(0, samples - 1)) : samples;
            int offAt = samples, off = -1;
            for (int i = 0; i < soundCount; ++i) {
                if (sounding[size_t(i)].end >= end) continue;
                const int at = std::max(time, sampleOf(sounding[size_t(i)].end));
                if (at < offAt) { offAt = at; off = i; }
            }
            if (off >= 0 && offAt <= inAt && offAt <= hitAt) { time = offAt; stopSound(off, time, out); continue; }
            if (next < count && inAt <= hitAt) {
                time = inAt;
                const auto& e = in[next++];
                input(s, e, time, start + time * perSample, perSample, from, out);
                continue;
            }
            if (hasHit && hitAt >= samples) { expected = hit.beat; clock = end; return; } // rounds up into the next block
            if (!hasHit) break;
            time = hitAt;
            fire(s, hit, hit.beat, time, out);
            from = song::justAfter(hit.beat);
        }
        expected = end;
        clock = end;
    }

private:
    static constexpr long long noStep = -(1LL << 60);
    struct Held { std::uint8_t channel = 0, pitch = 0, velocity = 0; bool down = false; };
    struct Sound { std::uint8_t channel = 0, pitch = 0; double end = 0; };
    struct Hit { long long step = 0; int repeat = 0; double beat = 0, length = 0; };

    static long long floorDiv(long long a, long long b) { return a / b - (a % b != 0 && (a < 0) != (b < 0) ? 1 : 0); }
    static std::uint32_t scramble(long long step, std::uint32_t salt) {
        auto x = std::uint64_t(step) * 0x9e3779b97f4a7c15ull + salt * 0xbf58476d1ce4e5b9ull + 0x2545f4914f6cdd1dull;
        x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull; x ^= x >> 27; x *= 0x94d049bb133111ebull; x ^= x >> 31;
        return std::uint32_t(x >> 32);
    }
    bool holding(const Settings& s) const { return s.latch || pedal; }
    double zero(const Settings& s) const { return s.followSong && wasPlaying ? 0 : origin; }
    double startOf(const Settings& s, long long step) const { return zero(s) + double(step) * s.rate + (step & 1 ? s.swing * s.rate : 0); }
    const Step& stepAt(const Settings& s, long long step) const { return s.pattern.steps[size_t(step - floorDiv(step, s.pattern.length) * s.pattern.length)]; }

    // The first hit from one beat up to another, repeats included.
    bool find(const Settings& s, double from, double to, Hit& hit) const {
        for (long long step = (long long)std::floor((from - zero(s)) / s.rate) - 1;; ++step) {
            const double start = startOf(s, step), length = startOf(s, step + 1) - start;
            if (start >= to) return false;
            const int repeats = stepAt(s, step).repeats;
            for (int r = 0; r < repeats; ++r) {
                const double beat = start + length * r / repeats;
                if (beat >= to) return false;
                if (beat >= from) { hit = { step, r, beat, length / repeats }; return true; }
            }
        }
    }

    bool plays(const Settings& s, long long step) const {
        const auto& p = stepAt(s, step);
        if (!p.on) return false;
        const long long round = floorDiv(step, s.pattern.length);
        if (p.every > 1 && round - floorDiv(round, p.every) * p.every != p.turn - 1) return false;
        return p.chance >= 100 || int(scramble(step, 1) % 100) < p.chance;
    }
    // Counts the steps that are on, so a rest doesn't use up a note.
    long long noteNumber(const Settings& s, long long step) const {
        int whole = 0, before = 0;
        const long long round = floorDiv(step, s.pattern.length);
        for (int i = 0; i < s.pattern.length; ++i) if (s.pattern.steps[size_t(i)].on) { ++whole; if (i < step - round * s.pattern.length) ++before; }
        return round * whole + before;
    }

    template <class Out> void fire(const Settings& s, const Hit& hit, double now, int at, Out& out, const Held* only = nullptr) {
        const auto& p = stepAt(s, hit.step);
        shownStep = int(hit.step - floorDiv(hit.step, s.pattern.length) * s.pattern.length);
        firedStep = hit.step; firedHit = hit;
        if (!plays(s, hit.step)) return;
        const double end = std::max(now + 1e-6, hit.beat + hit.length * std::clamp(p.gate * .01 * s.gate, .02, 4.0));
        const auto play = [&](const Held& note, int octave) {
            int pitch = note.pitch + 12 * octave;
            if (s.snap) { pitch = s.scale.snap(pitch, s.how); if (pitch < 0) return; pitch = s.scale.shift(pitch, p.shift); }
            else pitch += p.shift;
            if (pitch < 0 || pitch > 127) return;
            for (int i = soundCount; --i >= 0;) if (sounding[size_t(i)].pitch == pitch && sounding[size_t(i)].channel == note.channel) stopSound(i, at, out);
            if (soundCount == int(sounding.size())) stopSound(0, at, out);
            out(at, std::uint8_t(0x90 | note.channel), std::uint8_t(pitch), std::uint8_t(std::clamp(int(std::lround(note.velocity * p.velocity * .01)), 1, 127)));
            sounding[size_t(soundCount++)] = { note.channel, std::uint8_t(pitch), end };
        };
        const long long number = noteNumber(s, hit.step);
        const auto wrap = [](long long n, long long size) { return n - floorDiv(n, size) * size; };
        if (s.order == Order::chord) {
            const int octave = int(wrap(number, s.octaves));
            if (only) play(*only, octave);
            else for (int i = 0; i < heldCount; ++i) play(held[size_t(i)], octave);
            return;
        }
        auto list = held;
        if (s.order != Order::played)
            std::sort(list.begin(), list.begin() + heldCount, [](const Held& a, const Held& b) { return a.pitch != b.pitch ? a.pitch < b.pitch : a.channel < b.channel; });
        const long long size = (long long)heldCount * s.octaves;
        long long n = 0;
        switch (s.order) {
            case Order::down: n = size - 1 - wrap(number, size); break;
            case Order::random: n = scramble(hit.step, 2) % size; break;
            case Order::upDown: case Order::downUp: {
                const long long turn = std::max(1LL, 2 * size - 2);
                n = wrap(number, turn);
                if (n >= size) n = turn - n;
                if (s.order == Order::downUp) n = size - 1 - n;
                break;
            }
            case Order::up: case Order::played: case Order::chord: n = wrap(number, size);
        }
        play(list[size_t(n % heldCount)], int(n / heldCount));
    }

    template <class Out> void input(const Settings& s, const Event& e, int at, double now, double sample, double& from, Out& out) {
        const int kind = e.status & 0xf0, channel = e.status & 15;
        if (kind == 0x90 && e.b > 0) {
            const bool first = heldCount == 0 || (s.latch && !pedal && !anyDown());
            if (first) heldCount = 0;
            const Held note { std::uint8_t(channel), e.a, e.b, true };
            press(note);
            if (!s.arp) { pass(s, note, at, out); return; }
            if (first && !(s.followSong && wasPlaying)) { origin = now; from = now; firedStep = noStep; return; }
            // A note played a little late still gets the step it was meant for. One within a sample of its
            // step is on time, and waits for the rest of its chord.
            const double window = s.rate * .25, onTime = now - sample;
            Hit hit;
            if (first) {
                from = firedStep == noStep ? onTime : std::max(onTime, song::justAfter(firedHit.beat));
                if (find(s, now - window, onTime, hit) && hit.repeat == 0) fire(s, hit, now, at, out);
            } else if (s.order == Order::chord && firedStep != noStep && firedHit.repeat == 0 && now - firedHit.beat <= window) fire(s, firedHit, now, at, out, &note);
            return;
        }
        if (kind == 0x80 || kind == 0x90) {
            for (int i = 0; i < heldCount; ++i) if (held[size_t(i)].pitch == e.a && held[size_t(i)].channel == channel) held[size_t(i)].down = false;
            if (!holding(s)) dropReleased();
            unpass(channel, e.a, at, out);
            return;
        }
        if (kind == 0xb0 && e.a == 64 && s.arp) { // the pedal holds the notes, not what the arpeggio plays
            pedal = e.b >= 64;
            if (!holding(s)) dropReleased();
            return;
        }
        if (kind == 0xb0 && (e.a == 120 || e.a == 123)) { heldCount = 0; pedal = false; silence(at, out); }
        out(at, e.status, e.a, e.b);
    }

    bool anyDown() const { for (int i = 0; i < heldCount; ++i) if (held[size_t(i)].down) return true; return false; }
    void press(const Held& note) {
        for (int i = 0; i < heldCount; ++i) if (held[size_t(i)].pitch == note.pitch && held[size_t(i)].channel == note.channel) { held[size_t(i)] = note; return; }
        if (heldCount < maxHeld) held[size_t(heldCount++)] = note;
    }
    void dropReleased() {
        const auto end = std::remove_if(held.begin(), held.begin() + heldCount, [](const Held& h) { return !h.down; });
        heldCount = int(end - held.begin());
    }

    // Without the arpeggio, a note plays straight away. Its release has to find the pitch it was given.
    template <class Out> void pass(const Settings& s, const Held& note, int at, Out& out) {
        unpass(note.channel, note.pitch, at, out);
        const int pitch = s.snap ? s.scale.snap(note.pitch, s.how) : note.pitch;
        if (pitch < 0) return;
        auto& others = doubled[size_t(note.channel * 128 + pitch)];
        if (others > 0) out(at, std::uint8_t(0x80 | note.channel), std::uint8_t(pitch), std::uint8_t(0));
        ++others;
        mapped[size_t(note.channel * 128 + note.pitch)] = std::uint8_t(pitch + 1);
        out(at, std::uint8_t(0x90 | note.channel), std::uint8_t(pitch), note.velocity);
    }
    template <class Out> void unpass(int channel, int played, int at, Out& out) {
        auto& entry = mapped[size_t(channel * 128 + played)];
        if (entry == 0) return;
        const int pitch = entry - 1;
        entry = 0;
        if (--doubled[size_t(channel * 128 + pitch)] == 0) out(at, std::uint8_t(0x80 | channel), std::uint8_t(pitch), std::uint8_t(0));
    }
    template <class Out> void stopSound(int i, int at, Out& out) {
        const auto s = sounding[size_t(i)];
        sounding[size_t(i)] = sounding[size_t(--soundCount)];
        out(at, std::uint8_t(0x80 | s.channel), s.pitch, std::uint8_t(0));
    }
    template <class Out> void silence(int at, Out& out) {
        while (soundCount > 0) stopSound(soundCount - 1, at, out);
        for (int n = 0; n < int(mapped.size()); ++n) if (mapped[size_t(n)] != 0) unpass(n / 128, n % 128, at, out);
    }

    double rate = 48000, clock = 0, expected = 0, origin = 0;
    bool wasPlaying = false, pedal = false, arpWas = false;
    std::array<Held, maxHeld> held {};
    int heldCount = 0, shownStep = 0;
    std::array<Sound, 128> sounding {};
    int soundCount = 0;
    std::array<std::uint8_t, 2048> mapped {}, doubled {};
    long long firedStep = noStep;
    Hit firedHit;
};
}
