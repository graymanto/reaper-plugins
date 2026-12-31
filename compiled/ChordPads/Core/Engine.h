#pragma once
#include "../../Shared/Chords.h"

namespace chords {
struct Settings {
    bool on = true;
    bool holds = false;         // a chord sounds until the next one
    bool silent = false;        // keys without a chord make no sound
    Hands hands;
};
struct Event { int at; std::uint8_t status, a, b; };

// Turns keys into chords. No allocation, and no locks: for the audio thread. One chord sounds at a time.
class Engine {
public:
    void reset() { *this = {}; }
    int key() const { return playing; }          // the key whose chord sounds, 128 for one without a key, or -1

    template <class Out> void press(const Settings& s, const Set& set, int at, int channel, int pitch, int velocity, Out&& out) {
        if (s.on && set[size_t(pitch)].on()) {
            stop(at, out);
            chord = play(set[size_t(pitch)], s.hands); chordChannel = channel; playing = pitch; held = true;
            for (int p : chord) start(at, channel, p, velocity, out);
        } else if (!s.on || !s.silent) { own[size_t(channel)][size_t(pitch)] = true; start(at, channel, pitch, velocity, out); }
    }
    template <class Out> void lift(const Settings& s, int at, int channel, int pitch, Out&& out) {
        if (auto& mine = own[size_t(channel)][size_t(pitch)]; mine) { mine = false; end(at, channel, pitch, out); }
        else if (pitch == playing && channel == chordChannel && !clicked) { held = false; if (!s.holds) stop(at, out); }
    }
    template <class Out> void stop(int at, Out&& out) { // the chord
        if (playing < 0) return;
        for (int p : chord) end(at, chordChannel, p, out);
        playing = -1; held = clicked = false;
    }
    // A click in the window. It sounds until hush, whatever the settings say.
    template <class Out> void hear(int at, const Notes& n, int k, Out&& out) { stop(at, out); chord = n; chordChannel = 0; playing = k >= 0 ? k : 128; held = clicked = true; for (int p : chord) start(at, 0, p, 96, out); }
    template <class Out> void hush(int at, Out&& out) { if (clicked) stop(at, out); }
    template <class Out> void process(const Settings& s, const Set& set, bool running, const Event* events, int count, Out&& out) {
        if (wasRunning && !running && !held) stop(0, out);     // a chord that waits for the next one ends with the song
        if (playing >= 0 && !held && (!s.holds || !s.on)) stop(0, out);
        wasRunning = running;
        for (int i = 0; i < count; ++i) {
            const auto& e = events[i];
            const int kind = e.status & 0xf0, channel = e.status & 15;
            if (kind == 0x90 && e.b > 0) press(s, set, e.at, channel, e.a & 127, e.b, out);
            else if (kind == 0x80 || kind == 0x90) lift(s, e.at, channel, e.a & 127, out);
            else {
                if (kind == 0xb0 && (e.a == 123 || e.a == 120)) { stop(e.at, out); for (int n = 0; n < 128; ++n) while (sounding[size_t(channel)][size_t(n)]) end(e.at, channel, n, out); own[size_t(channel)] = {}; }
                if (kind == 0xa0 && !own[size_t(channel)][size_t(e.a & 127)]) continue; // pressure on a key that isn't sounding itself
                out(e.at, e.status, e.a, e.b);
            }
        }
    }
private:
    // A key may play a note that is also in the chord.
    template <class Out> void start(int at, int channel, int pitch, int velocity, Out&& out) {
        auto& n = sounding[size_t(channel)][size_t(pitch)];
        if (n > 0) out(at, 0x80 | channel, pitch, 0);
        ++n; out(at, 0x90 | channel, pitch, velocity);
    }
    template <class Out> void end(int at, int channel, int pitch, Out&& out) {
        auto& n = sounding[size_t(channel)][size_t(pitch)];
        if (n > 0 && --n == 0) out(at, 0x80 | channel, pitch, 0);
    }
    std::array<std::array<std::uint8_t, 128>, 16> sounding {};
    std::array<std::array<bool, 128>, 16> own {};
    Notes chord;
    int chordChannel = 0, playing = -1;
    bool held = false, clicked = false, wasRunning = false;
};

// The same for notes in an item, so that what is written is what was heard.
struct Written { double start, end; int channel, pitch, velocity; bool operator==(const Written&) const = default; };
inline std::vector<Written> write(std::vector<Written> in, const Set& set, const Settings& s, double end) {
    std::stable_sort(in.begin(), in.end(), [](const Written& a, const Written& b) { return a.start < b.start; });
    std::vector<Written> out;
    for (size_t i = 0; i < in.size(); ++i) {
        const auto& n = in[i];
        if (!set[size_t(n.pitch)].on()) { if (!s.silent) out.push_back(n); continue; }
        double until = s.holds ? std::max(end, n.end) : n.end;
        for (size_t k = i + 1; k < in.size(); ++k) if (set[size_t(in[k].pitch)].on()) { until = std::min(until, in[k].start); break; }
        if (until <= n.start) continue;
        for (int p : play(set[size_t(n.pitch)], s.hands)) out.push_back({ n.start, until, n.channel, p, n.velocity });
    }
    return out;
}
}
