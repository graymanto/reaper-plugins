#pragma once
#include "Engine.h"
#include <utility>
#include <vector>

// The modules around the arpeggiator: chance and chord before it, strum and echo after it.
namespace notes {
inline constexpr int maxVoices = 5, maxBars = 8, maxEchoes = 8;

struct ChainSettings {
    Settings arp; // the arpeggio and scale
    Scale key;    // for steps along a scale, even while Scale itself is off

    bool chance = false, together = true;
    int odds = 100;               // percent of notes that play
    int bars = 1;                 // how many bars before the pattern of bars starts again
    unsigned barsOn = 0xff;       // bit n: notes play in bar n
    int vary = 0;                 // how much the velocity varies, percent

    bool chord = false, inScale = true;
    std::array<int, maxVoices> voices {}; // notes added, in scale steps or semitones; 0 for none
    int invert = 0;               // how many of the lowest notes go up an octave
    int added = 100;              // velocity of added notes, percent

    enum class Way { up, down, alternate };
    bool strum = false;
    Way way = Way::up;
    double gap = .02;             // seconds between notes
    int fade = 0;                 // how much quieter the last note is, percent

    bool echo = false;
    double echoBeats = .5;
    int echoes = 3, keep = 70, echoShift = 0; // keep: velocity of each echo against the one before, percent
};

class Chain {
public:
    void prepare(double sampleRate) {
        rate = sampleRate > 0 ? sampleRate : 48000;
        middle.reserve(8192); due.reserve(8192); first.reserve(4096); pool.reserve(maxNotes);
        reset();
    }
    void reset() {
        engine.prepare(rate);
        for (auto& k : keys) k.count = 0;
        users.fill(0); current.fill(0); owner.fill(0); pool.clear(); lastId = 0; now = 0; wasPlaying = false; presses = 0;
    }
    int currentStep() const { return engine.currentStep(); }

    // barStart and barLength are in quarter notes. Calls out(sample, status, a, b) in time order.
    template <class Send>
    void process(const ChainSettings& s, const Transport& t, double barStart, double barLength, const Event* in, int count, int samples, Send&& send) {
        const double perSample = std::max(1.0, t.tempo) / 60.0 / rate;
        due.clear();
        if (wasPlaying && !t.playing) endAll(now);
        wasPlaying = t.playing;

        first.clear();
        for (int i = 0; i < count; ++i) before(s, t, in[i], t.beat + in[i].at * perSample, barStart, barLength);

        middle.clear();
        engine.process(s.arp, t, first.data(), int(first.size()), samples, [this](int at, int status, int a, int b) {
            if (middle.size() < middle.capacity()) middle.push_back({ at, std::uint8_t(status), std::uint8_t(a), std::uint8_t(b) }); });
        for (size_t i = 0; i < middle.size();) {
            size_t end = i + 1;
            const auto isOn = [this](size_t n) { return (middle[n].status & 0xf0) == 0x90; };
            if (isOn(i)) { while (end < middle.size() && isOn(end) && middle[end].at == middle[i].at) ++end; start(s, t.beat + middle[i].at * perSample, perSample, i, end); }
            else if ((middle[i].status & 0xf0) == 0x80) finish(middle[i]);
            else other(middle[i]);
            i = end;
        }
        deliver(samples, send);
        now += samples;
    }

    // Which bar of a repeating pattern of bars a place falls in.
    static int barOf(double beat, double barStart, double barLength, int bars) {
        const long long bar = std::llround(barStart / barLength) + (long long)std::floor((beat - barStart) / barLength + 1e-6);
        return int(bar - (long long)std::floor(double(bar) / bars) * bars);
    }

    // What one key turns into, lowest first.
    static int chordOf(const ChainSettings& s, int pitch, std::array<int, maxVoices + 1>& into) {
        int n = 0;
        const int root = s.arp.snap ? s.arp.scale.snap(pitch, s.arp.how) : pitch;
        if (root < 0) return 0;
        into[size_t(n++)] = root;
        for (int v : s.voices) {
            if (v == 0) continue;
            const int p = s.inScale ? s.key.shift(root, v) : root + v;
            if (p >= 0 && p < 128 && std::find(into.begin(), into.begin() + n, p) == into.begin() + n) into[size_t(n++)] = p;
        }
        std::sort(into.begin(), into.begin() + n);
        for (int i = 0; i < std::min(s.invert, n - 1); ++i) {
            const int p = into[0] + 12;
            if (p > 127 || std::find(into.begin(), into.begin() + n, p) != into.begin() + n) break;
            into[0] = p;
            std::sort(into.begin(), into.begin() + n);
        }
        return n;
    }

private:
    static constexpr long long never = 1LL << 62;
    static constexpr size_t maxNotes = 2048;
    struct Key { std::uint8_t count = 0; std::array<std::uint8_t, maxVoices + 1> pitches {}; };
    struct Note { long long start = 0, end = never; unsigned id = 0, source = 0; int delay = 0; std::uint8_t channel = 0, pitch = 0, velocity = 0; bool started = false; };
    struct Due { long long at = 0; int rank = 0; unsigned id = 0; std::uint8_t status = 0, a = 0, b = 0; };

    static std::uint32_t scramble(std::uint64_t x) {
        x += 0x9e3779b97f4a7c15ull; x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull; x ^= x >> 27; x *= 0x94d049bb133111ebull; x ^= x >> 31;
        return std::uint32_t(x >> 32);
    }
    void forward(const Event& e) { if (first.size() < first.capacity()) first.push_back(e); }

    // Chance and chord. Every key remembers the notes it was given, so its release finds them.
    void before(const ChainSettings& s, const Transport& t, const Event& e, double beat, double barStart, double barLength) {
        const int kind = e.status & 0xf0, channel = e.status & 15;
        const bool on = kind == 0x90 && e.b > 0;
        if (!on && kind != 0x80 && kind != 0x90) {
            if (kind == 0xb0 && (e.a == 120 || e.a == 123)) { for (auto& k : keys) k.count = 0; users.fill(0); endAll(now + e.at); }
            forward(e);
            return;
        }
        auto& key = keys[size_t(channel * 128 + e.a)];
        for (int i = 0; i < key.count; ++i) // also when a key is pressed again without a release
            if (--users[size_t(channel * 128 + key.pitches[size_t(i)])] == 0) forward({ e.at, std::uint8_t(0x80 | channel), key.pitches[size_t(i)], 0 });
        key.count = 0;
        if (!on) return;

        int velocity = e.b;
        if (s.chance) {
            // By place in the song, to the nearest 1/32, so notes of a loosely played chord agree.
            const auto place = t.playing ? std::uint64_t(std::llround(beat * 8) + (1LL << 40)) : ++presses;
            const auto own = place * 131 + (s.together ? 0u : unsigned(e.a) + 1u);
            if (t.playing && s.bars > 1) {
                if ((s.barsOn >> barOf(beat, barStart, barLength, s.bars) & 1) == 0) return;
            }
            if (int(scramble(own) % 100) >= s.odds) return;
            if (s.vary > 0) velocity = std::clamp(int(std::lround(velocity * (1 + s.vary * .01 * (scramble(place * 131 + e.a + 7919) / 2147483648.0 - 1)))), 1, 127);
        }
        std::array<int, maxVoices + 1> pitches { e.a };
        const int n = s.chord ? chordOf(s, e.a, pitches) : 1;
        for (int i = 0; i < n; ++i) {
            const auto p = std::uint8_t(pitches[size_t(i)]);
            key.pitches[size_t(key.count++)] = p;
            ++users[size_t(channel * 128 + p)];
            const bool extra = s.chord && p != pitchOfKey(s, e.a);
            forward({ e.at, std::uint8_t(0x90 | channel), p, std::uint8_t(extra ? std::clamp(int(std::lround(velocity * s.added * .01)), 1, 127) : velocity) });
        }
    }
    static int pitchOfKey(const ChainSettings& s, int pitch) { return s.arp.snap ? s.arp.scale.snap(pitch, s.arp.how) : pitch; }

    // Strum and echo, for notes that start together.
    void start(const ChainSettings& s, double beat, double perSample, size_t from, size_t to) {
        const int count = int(to - from);
        std::sort(middle.begin() + long(from), middle.begin() + long(to), [](const Event& a, const Event& b) { return a.a < b.a; });
        bool down = s.way == ChainSettings::Way::down;
        if (s.way == ChainSettings::Way::alternate) down = (std::llround(beat * 2) & 1) != 0; // up on the beat, down between
        for (int i = 0; i < count; ++i) {
            const auto& e = middle[from + size_t(i)];
            const int place = down ? count - 1 - i : i;
            const int delay = s.strum ? int(std::lround(place * s.gap * rate)) : 0;
            int velocity = e.b;
            if (s.strum && count > 1) velocity = std::clamp(int(std::lround(velocity * (1 - s.fade * .01 * place / (count - 1)))), 1, 127);
            const int channel = e.status & 15;
            const unsigned source = ++lastSource;
            current[size_t(channel * 128 + e.a)] = source;
            add(now + e.at, delay, source, channel, e.a, velocity);
            if (!s.echo) continue;
            double level = velocity;
            for (int n = 1; n <= s.echoes; ++n) {
                level *= s.keep * .01;
                if (level < 1) break;
                int pitch = e.a + n * s.echoShift;
                if (s.arp.snap) pitch = s.arp.scale.shift(e.a, n * s.echoShift);
                if (pitch < 0 || pitch > 127) break;
                add(now + e.at, delay + int(std::lround(n * s.echoBeats / perSample)), source, channel, pitch, int(std::lround(level)));
            }
        }
    }
    void add(long long at, int delay, unsigned source, int channel, int pitch, int velocity) {
        if (pool.size() >= maxNotes) return; // its release then finds nothing, which is harmless
        pool.push_back({ at + delay, never, ++lastId, source, delay, std::uint8_t(channel), std::uint8_t(pitch), std::uint8_t(std::max(1, velocity)), false });
    }
    // Every copy lasts as long as the note it came from.
    void finish(const Event& e) {
        const unsigned source = std::exchange(current[size_t((e.status & 15) * 128 + e.a)], 0u);
        if (source == 0) return;
        for (auto& n : pool) if (n.source == source && n.end == never) n.end = std::max(n.start + 1, now + e.at + n.delay);
    }
    void other(const Event& e) { if (due.size() < due.capacity()) due.push_back({ now + e.at, 1, 0, e.status, e.a, e.b }); }
    void endAll(long long at) {
        std::erase_if(pool, [at](const Note& n) { return !n.started && n.start >= at; });
        for (auto& n : pool) n.end = std::min(n.end, std::max(n.start + 1, at));
        current.fill(0);
    }

    template <class Send> void deliver(int samples, Send& send) {
        const long long until = now + samples;
        for (auto& n : pool) {
            if (!n.started && n.start < until && due.size() < due.capacity()) { n.started = true; due.push_back({ n.start, 2, n.id, std::uint8_t(0x90 | n.channel), n.pitch, n.velocity }); }
            if (n.started && n.end < until && due.size() < due.capacity()) { due.push_back({ n.end, 0, n.id, std::uint8_t(0x80 | n.channel), n.pitch, 0 }); n.id = 0; }
        }
        std::erase_if(pool, [](const Note& n) { return n.id == 0; });
        std::sort(due.begin(), due.end(), [](const Due& a, const Due& b) { return a.at != b.at ? a.at < b.at : a.rank != b.rank ? a.rank < b.rank : a.id < b.id; });
        for (const auto& d : due) {
            const int at = int(std::clamp(d.at - now, 0LL, (long long)samples - 1));
            if (d.rank == 1) { send(at, d.status, d.a, d.b); continue; }
            // Echoes can land on a note that is still sounding. Only the newest one's release counts.
            auto& holder = owner[size_t((d.status & 15) * 128 + d.a)];
            if (d.rank == 0) { if (holder == d.id) { holder = 0; send(at, d.status, d.a, d.b); } continue; }
            if (holder != 0) send(at, std::uint8_t(0x80 | (d.status & 15)), d.a, std::uint8_t(0));
            holder = d.id;
            send(at, d.status, d.a, d.b);
        }
        due.clear();
    }

    double rate = 48000;
    Engine engine;
    std::vector<Event> first, middle;
    std::vector<Due> due;
    std::vector<Note> pool;
    std::array<Key, 2048> keys {};
    std::array<std::uint8_t, 2048> users {};
    std::array<unsigned, 2048> current {}, owner {};
    unsigned lastId = 0, lastSource = 0;
    long long now = 0;
    bool wasPlaying = false;
    std::uint64_t presses = 0;
};
}
