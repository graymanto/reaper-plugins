#pragma once
#include "Pattern.h"
#include "../../Shared/Song.h"
#include "../../Shared/Beat.h"

// Plays a pattern with whatever note or chord is held. What it plays depends only on the place in the song and those notes, so a render from any bar is the same.
namespace rhythm {
struct Event { int at; std::uint8_t status, a, b; };
struct Transport { bool playing = false; double beat = 0, tempo = 120, barStart = 0, barLength = 4; };

struct Settings {
    bool on = true, guitar = false, latch = false, withChord = false; // withChord: the pattern starts again with every chord
    int pattern = 0, bassOctave = 0;
    double swing = 0;           // how late every second step is, as a part of a step, 0 to 0.5
    double strum = .03;         // seconds from the first string to the last
    double human = 0;           // 0 to 1
    int fillEvery = 0, fill = 1;// in the last of this many bars, this pattern plays instead
    int keysFrom = -1;          // eight keys from here choose the pattern, or -1
    int channel = -1;           // the one to listen to, or -1 for all
    bool line = false;          // one note at a time: the last one played, or the root if that was a chord
    Follow follow;              // where a line's thirds, sixths and so on come from
    double noteLength = 1;      // for a line. Above 1, notes run into the next step, so a mono synth slides
};
// A host can send nonsense for a moment, such as while a project loads. With no place in the song, it counts as stopped.
inline Transport sane(Transport t) {
    t.tempo = song::saneTempo(t.tempo); t.barLength = song::sane(t.barLength, .25, 1000, 4);
    if (!(std::abs(t.beat) <= song::farthest)) { t.playing = false; t.beat = 0; }
    t.barStart = song::sane(t.barStart, t.beat - 2000, t.beat + 2000, std::floor(t.beat / t.barLength) * t.barLength);
    return t;
}
using Patterns = std::array<Pattern, patternCount>;

class Engine {
public:
    void prepare(double r) { *this = {}; setRate(r); }
    void setRate(double r) { sampleRate = r >= 1 && r < 1e9 ? r : 48000; }
    int shownPattern() const { return playingPattern; }
    int shownStep() const { return held.count ? playingStep : -1; }
    const Notes& chord() const { return held; }
    const Lead& lead() const { return following; }   // what a line plays from
    int keyed() const { return keyPattern; }        // chosen by a key, or -1

    // Calls out(sample, status, a, b) in time order. Input must be in time order too.
    template <class Out> void process(const Settings& s, const Patterns& patterns, const Transport& host, const Event* in, int count, int samples, Out&& out) {
        const auto t = sane(host);
        const double per = std::max(1.0, t.tempo) / 60 / sampleRate;
        perSecond = std::max(1.0, t.tempo) / 60;
        if (t.playing != wasPlaying || (t.playing && std::abs(t.beat - expected) > .01)) { // started, stopped, looped or moved
            silence(0, out); expected = clock = origin = t.playing ? t.beat : 0; wasPlaying = t.playing;
            if (gathering) gathered = expected;
            settling = false;
            if (!anyDown()) held = {}; // a chord that carries on by itself ends with the song
        }
        if (s.on != wasOn) { silence(0, out); unpassAll(0, out); wasOn = s.on; held = {}; fingers = {}; gathering = settling = pedal = false; }
        if (s.line != seen.line) { silence(0, out); revoice(s); } // the other patterns, with the notes that are down
        if (s.pattern != seenPattern) { seenPattern = s.pattern; keyPattern = -1; } // whichever was chosen last
        const double start = t.playing ? t.beat : clock, end = start + samples * per;
        double from = expected;
        const auto sampleOf = [&](double beat) { return std::max(0, int(std::ceil((beat - start) / per - 1e-4))); };
        barStart = t.playing ? t.barStart : origin; barLength = std::max(.25, t.barLength);
        if (!s.latch && !pedal) dropReleased(s, 0, start, out);
        if (held.count && !gathering && !(seen == Shape { s.line, s.guitar, s.bassOctave, s.follow })) revoice(s);

        int next = 0, time = 0;
        for (;;) {
            // Whatever comes first: a note's end, input, the chord being complete, a step, then the next string of a strum.
            int offAt = samples, off = -1, onAt = samples, on = -1;
            for (int i = 0; i < soundCount; ++i) if (const int at = std::max(time, sampleOf(sounds[size_t(i)].end)); sounds[size_t(i)].end < end && at < offAt) { offAt = at; off = i; }
            for (int i = 0; i < waitCount; ++i) if (const int at = std::max(time, sampleOf(waits[size_t(i)].start)); waits[size_t(i)].start < end && (at < onAt || (at == onAt && on >= 0 && waits[size_t(i)].start < waits[size_t(on)].start))) { onAt = at; on = i; }
            const int inAt = next < count ? std::clamp(in[next].at, time, std::max(0, samples - 1)) : samples;
            const int readyAt = gathering ? std::max(time, sampleOf(gathered)) : settling ? std::max(time, sampleOf(settled)) : samples;
            Hit hit; const bool has = s.on && held.count > 0 && !gathering && find(s, patterns, from, end, hit);
            const int hitAt = has ? std::max(time, sampleOf(hit.beat)) : samples;
            const int first = std::min({ offAt, inAt, readyAt, hitAt, onAt });
            if (first >= samples) { expected = has ? std::min(end, hit.beat) : end; break; }
            time = first;
            if (off >= 0 && offAt == first) { stopSound(off, time, out); continue; }
            if (next < count && inAt == first) { input(s, patterns, in[next++], time, start + time * per, per, from, out); continue; }
            if ((gathering || settling) && readyAt == first) { change(s, patterns, time, start + time * per, from, out); continue; }
            if (has && hitAt == first) { fire(s, patterns, hit, time, out); from = song::justAfter(hit.beat); continue; }
            const auto w = waits[size_t(on)]; waits[size_t(on)] = waits[size_t(--waitCount)]; begin(w, time, out);
        }
        clock = end;
    }
    // Everything off, at once
    template <class Out> void silence(int at, Out&& out) { waitCount = 0; while (soundCount) stopSound(soundCount - 1, at, out); }

private:
    struct Shape { bool line = false, guitar = false; int octave = 0; Follow follow; bool operator==(const Shape&) const = default; };
    struct Hit { int pattern = 0; long long step = 0; double beat = 0; };
    struct Sound { std::uint8_t channel = 0, pitch = 0, velocity = 0; double start = 0, end = 0; };

    static long long floorDiv(long long a, long long b) { return a / b - (a % b != 0 && (a < 0) != (b < 0) ? 1 : 0); }
    static double random(long long step, std::uint32_t salt) { // 0 to 1
        auto x = std::uint64_t(step) * 0x9e3779b97f4a7c15ull + salt * 0xbf58476d1ce4e5b9ull + 0x2545f4914f6cdd1dull;
        x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull; x ^= x >> 27; x *= 0x94d049bb133111ebull; x ^= x >> 31;
        return double(x >> 40) / double(1 << 24);
    }
    int chosen(const Settings& s) const { return keyPattern >= 0 && s.keysFrom >= 0 ? keyPattern : std::clamp(s.pattern, 0, patternCount - 1); }
    int patternAt(const Settings& s, double beat) const {
        if (s.fillEvery > 1) {
            const long long bar = (long long)std::floor((beat - barStart) / barLength + 1e-6) + (wasPlaying ? std::llround(barStart / barLength) : 0);
            if (bar - floorDiv(bar, s.fillEvery) * s.fillEvery == s.fillEvery - 1) return std::clamp(s.fill, 0, patternCount - 1);
        }
        return chosen(s);
    }
    // Where step 0 of a pattern falls. One that fits the bar, or several bars, always starts with a bar, even after a change of time signature.
    double zero(const Settings& s, const Pattern& p) const {
        if (s.withChord) return chordAt;
        if (!wasPlaying) return origin;
        const double bars = p.beats() / barLength, whole = std::round(bars);
        if (whole >= 1 && std::abs(bars - whole) < 1e-6) { const long long bar = std::llround(barStart / barLength); return barStart - double(bar - floorDiv(bar, (long long)whole) * (long long)whole) * barLength; }
        if (const double parts = 1 / bars; std::abs(parts - std::round(parts)) < 1e-6) return barStart;
        return 0;
    }
    static double startOf(const Settings& s, const Pattern& p, double zeroAt, long long step) { const double r = rates[p.rate].beats; return zeroAt + double(step) * r + (step & 1 ? s.swing * r : 0); }
    bool find(const Settings& s, const Patterns& patterns, double from, double to, Hit& hit) const {
        for (int guard = 0; guard < 64 && from < to; ++guard) {
            const int number = patternAt(s, from); const auto& p = patterns[size_t(number)];
            const double z = zero(s, p), r = rates[p.rate].beats, bar = barStart + (std::floor((from - barStart) / barLength + 1e-9) + 1) * barLength;
            for (long long step = (long long)std::floor((from - z) / r) - 1;; ++step) {
                const double at = startOf(s, p, z, step);
                if (at < from) continue;
                if (s.fillEvery > 1 && at >= bar - 1e-9 && at > from) break; // another pattern may take over at the bar
                if (at >= to) return false;
                hit = { number, step, at }; return true;
            }
            from = bar;
        }
        return false;
    }

    // One row of a step. After a change of chord it starts late, and only with the notes that aren't sounding yet.
    template <class Out> void strike(const Settings& s, const Pattern& p, long long step, int index, double now, bool onlyNew, int row, int at, Out& out) {
        const auto& cells = p.steps[size_t(index)]; const auto& cell = cells.rows[size_t(row)];
        const double z = zero(s, p), until = startOf(s, p, z, step + cell.length);
        const double end = cell.muted ? now + .045 * perSecond : !s.line ? until : s.noteLength <= 1 ? now + (until - now) * s.noteLength : until + (s.noteLength - 1) * rates[p.rate].beats;
        if (end <= now) return;
        const long long place = std::llround(startOf(s, p, z, step) * 960); // the same however the step was counted
        const double late = s.human * .014 * random(place, 1) * perSecond;
        const int level = int(std::lround(velocity * cells.level * .01 * (cell.muted ? .6 : 1) * (1 + s.human * .3 * (random(place, 2) - .5))));
        Notes n;
        if (row == all && !s.line) { n = voices.every; if (voices.guitar && cells.stroke == up) { Notes top; for (int i = std::max(0, n.count - 4); i < n.count; ++i) top.add(n.pitch[size_t(i)]); n = top; } } // an upstroke catches the thin strings
        else if (voices.pitch[size_t(row)] >= 0) n.add(voices.pitch[size_t(row)]);
        const double gap = cells.stroke == together || n.count < 2 ? 0 : s.strum * perSecond / double(std::max(3, n.count - 1));
        for (int i = 0; i < n.count; ++i) {
            const int pitch = n.pitch[size_t(cells.stroke == up ? n.count - 1 - i : i)];
            if (onlyNew && isSounding(pitch)) continue;
            const double on = now + late + gap * i;
            const Sound w { std::uint8_t(channel), std::uint8_t(pitch), std::uint8_t(std::clamp(int(level * (cells.stroke == together ? 1 : 1 - .03 * i)), 1, 127)), on, std::max(on + .01 * perSecond, end) };
            if (on <= now) begin(w, at, out);
            else if (waitCount < int(waits.size()) && !isWaiting(pitch)) waits[size_t(waitCount++)] = w; // two rows may play the same note
        }
    }
    template <class Out> void fire(const Settings& s, const Patterns& patterns, const Hit& hit, int at, Out& out) {
        const auto& p = patterns[size_t(hit.pattern)]; const int index = int(hit.step - floorDiv(hit.step, p.length) * p.length);
        playingPattern = hit.pattern; playingStep = index; resume = false;
        for (int row = 0; row < rowCount; ++row) if (p.steps[size_t(index)].rows[size_t(row)].length) strike(s, p, hit.step, index, hit.beat, false, row, at, out);
    }
    // Another chord: notes that aren't in it stop, and blocks that should be sounding now go on with the new one. That also catches a chord played a little late.
    template <class Out> void change(const Settings& s, const Patterns& patterns, int at, double now, double from, Out& out) {
        if (gathering && group.count > 1) held = group; // a new chord, even if fingers are still on the last one
        const bool lifted = !gathering; const auto was = following;
        gathering = settling = false;
        revoice(s);
        if (s.line && lifted && following == was && !resume) return; // an older key went up, and the line goes on as it was
        resume = false;
        if (s.line && following.pitch != was.pitch) silence(at, out);
        for (int i = waitCount; --i >= 0;) if (!allowed(waits[size_t(i)].pitch)) waits[size_t(i)] = waits[size_t(--waitCount)];
        for (int i = soundCount; --i >= 0;) if (!allowed(sounds[size_t(i)].pitch)) stopSound(i, at, out);
        if (!s.on || !held.count) return;
        const int number = patternAt(s, now + .001); /* a chord may come a sample before its bar */ const auto& p = patterns[size_t(number)]; const double z = zero(s, p), r = rates[p.rate].beats;
        const long long current = (long long)std::floor((now - z) / r) + 1;
        for (long long step = current; step > current - p.length - 1; --step) {
            const double began = startOf(s, p, z, step);
            if (began >= from || (s.withChord && step < 0)) continue;       // still to come, in its own time
            const int index = int(step - floorDiv(step, p.length) * p.length);
            for (int row = 0; row < rowCount; ++row) if (const auto& c = p.steps[size_t(index)].rows[size_t(row)]; c.length) {
                const double until = startOf(s, p, z, step + c.length), left = until - now; // it goes on if half of it is left, or a beat, with room for rounding
                if (left > 0 && (left >= (until - began) * .45 || left >= .9)) { strike(s, p, step, index, now, true, row, at, out); playingPattern = number; playingStep = index; }
            }
        }
    }
    bool allowed(int pitch) const { if (voices.every.has(pitch)) return true; for (int p : voices.pitch) if (p == pitch) return true; return false; }
    bool isWaiting(int pitch) const { for (int i = 0; i < waitCount; ++i) if (waits[size_t(i)].pitch == pitch) return true; return false; }
    bool isSounding(int pitch) const { for (int i = 0; i < soundCount; ++i) if (sounds[size_t(i)].pitch == pitch) return true; return isWaiting(pitch); }
    void revoice(const Settings& s) { following = s.line ? newest() : Lead {}; voices = s.line ? voicesOf(following, s.follow, s.bassOctave) : voicesOf(held, s.guitar, s.bassOctave); seen = { s.line, s.guitar, s.bassOctave, s.follow }; }
    // As on a mono synth, the last key wins, and letting go of it brings back the one before.
    Lead newest() const {
        int last = 0; for (int p : held) last = std::max(last, played[size_t(p)]);
        Notes n; for (int p : held) if (played[size_t(p)] == last) n.add(p);
        return leadOf(n);
    }

    template <class Out> void begin(const Sound& w, int at, Out& out) {
        for (int i = 0; i < soundCount; ++i) if (auto& s = sounds[size_t(i)]; s.pitch == w.pitch && s.channel == w.channel && std::abs(s.start - w.start) < 1e-9) { s.end = std::max(s.end, w.end); return; } // two rows with the same note
        for (int i = soundCount; --i >= 0;) if (sounds[size_t(i)].pitch == w.pitch && sounds[size_t(i)].channel == w.channel) stopSound(i, at, out);
        if (auto& through = passed[w.channel][w.pitch]) { through = false; out(at, 0x80 | w.channel, int(w.pitch), 0); }
        if (soundCount == int(sounds.size())) stopSound(0, at, out);
        sounds[size_t(soundCount++)] = w; out(at, 0x90 | w.channel, int(w.pitch), int(w.velocity));
    }
    template <class Out> void stopSound(int i, int at, Out& out) { const auto s = sounds[size_t(i)]; sounds[size_t(i)] = sounds[size_t(--soundCount)]; out(at, 0x80 | s.channel, int(s.pitch), 0); }

    template <class Out> void input(const Settings& s, const Patterns& patterns, const Event& e, int at, double now, double per, double& from, Out& out) {
        const int kind = e.status & 0xf0, ch = e.status & 15, pitch = e.a & 127; const bool press = kind == 0x90 && e.b > 0, note = kind == 0x80 || kind == 0x90;
        auto& through = passed[size_t(ch)][size_t(pitch)];
        if (note && s.on && s.keysFrom >= 0 && pitch >= s.keysFrom && pitch < s.keysFrom + patternCount && (s.channel < 0 || ch == s.channel)) { if (press) keyPattern = pitch - s.keysFrom; if (!through) return; }
        if (note && (!s.on || through || (s.channel >= 0 && ch != s.channel))) { // plays as it is
            if (press) { if (through) out(at, 0x80 | ch, pitch, 0); for (int i = soundCount; --i >= 0;) if (sounds[size_t(i)].pitch == pitch && sounds[size_t(i)].channel == ch) stopSound(i, at, out); through = true; out(at, e.status, pitch, e.b); return; }
            if (through) { through = false; out(at, 0x80 | ch, pitch, 0); return; }
        }
        if (press) {
            const bool fresh = !anyDown();
            if (fresh) { held = {}; from = now - per; if (!wasPlaying) origin = barStart = from; }
            if (!gathering) { chordAt = fresh || s.withChord ? now - per : chordAt; if (s.withChord) from = chordAt; }
            fingers[size_t(pitch)] = true; channel = ch; velocity = fresh ? e.b : std::max<int>(gathering ? velocity : 0, e.b);
            const double sliver = std::max(per, .002); // of a beat, for rounding
            // The notes of a chord played by hand never come at quite the same time, so wait a moment for the rest. Those from an item do, and mustn't be late for a step on this very sample.
            if (!gathering) { gathering = true; settling = false; if (fresh || now < groupAt || now - groupAt > .05 * perSecond) { group = {}; groupAt = now; ++groups; } gathered = s.withChord || !wasPlaying ? now + .012 * perSecond : std::abs(now - nextStep(s, patterns, now - sliver)) <= sliver ? now : now + .012 * perSecond; }
            if (s.line && (s.latch || pedal)) { Notes left; for (int p : held) if (fingers[size_t(p)] || group.has(p)) left.add(p); held = left; } // or a long run would fill it up
            held.add(pitch); group.add(pitch); played[size_t(pitch)] = groups;
            return;
        }
        if (note) { fingers[size_t(pitch)] = false; if (!s.latch && !pedal) dropReleased(s, at, now, out); return; }
        if (kind == 0xb0 && e.a == 64 && s.on) { pedal = e.b >= 64; if (!pedal && !s.latch) dropReleased(s, at, now, out); return; }
        if (kind == 0xb0 && (e.a == 120 || e.a == 123)) { held = {}; fingers = {}; gathering = settling = pedal = false; silence(at, out); unpassAll(at, out); }
        if (kind == 0xa0 && s.on && !through) return;
        out(at, int(e.status), int(e.a), int(e.b));
    }
    double nextStep(const Settings& s, const Patterns& patterns, double from) const { Hit hit; return find(s, patterns, from, from + 8, hit) ? hit.beat : from + 1e9; }
    bool anyDown() const { for (int p : held) if (fingers[size_t(p)]) return true; return false; }
    template <class Out> void dropReleased(const Settings& s, int at, double now, Out& out) {
        Notes left; for (int p : held) if (fingers[size_t(p)]) left.add(p);
        if (left.count == held.count) return;
        held = left;
        if (!held.count) { gathering = settling = false; following = {}; silence(at, out); }
        else if (!gathering) { settling = true; settled = now + .06 * perSecond; } // fingers rarely lift together. What is left only counts as a chord if it stays
        if (held.count && s.line && !gathering && !following.chord) if (const auto was = following; !(newest() == was)) { silence(at, out); revoice(s); resume = true; } // a line's next step plays the key before at once
    }
    template <class Out> void unpassAll(int at, Out& out) { for (int c = 0; c < 16; ++c) for (int p = 0; p < 128; ++p) if (passed[size_t(c)][size_t(p)]) { passed[size_t(c)][size_t(p)] = false; out(at, 0x80 | c, p, 0); } }

    double sampleRate = 48000, expected = 0, origin = 0, barStart = 0, barLength = 4, perSecond = 2, gathered = 0, groupAt = 0, settled = 0, chordAt = 0, clock = 0;
    bool wasPlaying = false, wasOn = true, pedal = false, gathering = false, settling = false, resume = false; // resume: the key before is back, and hasn't played yet
    int groups = 0, seenPattern = 0, channel = 0, velocity = 100, keyPattern = -1, playingPattern = 0, playingStep = -1;
    Notes held, group; Voices voices; Lead following; Shape seen;
    std::array<int, 128> played {}; // the group each key was last played in
    std::array<bool, 128> fingers {};
    std::array<std::array<bool, 128>, 16> passed {};
    std::array<Sound, 128> sounds {}, waits {}; int soundCount = 0, waitCount = 0;
};

// The same for the notes of an item. Positions are in quarter notes, and at() says what the song is doing there.
struct Note { double start, end; int channel, pitch, velocity; bool operator==(const Note&) const = default; };
// With a song, a line's steps follow its scales.
template <class At> std::vector<Note> render(std::vector<Note> in, const Patterns& patterns, Settings s, double end, At&& at, const song::Song* song = nullptr) {
    const auto projectKey = s.follow.key;
    std::erase_if(in, [](const Note& n) { return !(std::abs(n.start) < song::farthest && std::abs(n.end) < song::farthest); });
    if (in.empty() || !(std::abs(end) < song::farthest)) return {};
    constexpr double tick = 1.0 / 3840; int block = 960;
    struct Timed { long long tick; Event e; };
    std::vector<Timed> events;
    for (const auto& n : in) {
        const long long a = std::llround(n.start / tick), b = std::max(a + 1, std::llround(n.end / tick));
        events.push_back({ a, { 0, std::uint8_t(0x90 | n.channel), std::uint8_t(n.pitch), std::uint8_t(n.velocity) } }); events.push_back({ b, { 0, std::uint8_t(0x80 | n.channel), std::uint8_t(n.pitch), 0 } });
    }
    std::stable_sort(events.begin(), events.end(), [](const Timed& a, const Timed& b) { return a.tick != b.tick ? a.tick < b.tick : (a.e.status & 0xf0) < (b.e.status & 0xf0); }); // ends before starts
    std::vector<Note> out; std::array<std::array<int, 128>, 16> open; for (auto& c : open) c.fill(-1);
    Engine engine; size_t next = 0;
    for (long long from = events.front().tick; double(from) * tick < end || next < events.size(); from += block) {
        block = 960;
        if (song) {
            const double place = double(from) * tick + song::early; const auto* p = song::partAt(song->scales, place);
            s.follow.key = p ? p->what : projectKey;
            block = int(std::clamp(std::ceil((song::edgeAfter(song->scales, place) - place) / tick), 1.0, 960.0));
        }
        Transport t = at(double(from) * tick); t.playing = true; t.beat = double(from) * tick; t = sane(t);
        if (from == events.front().tick) engine.prepare(1);
        engine.setRate(t.tempo / 60 / tick);
        std::vector<Event> here; for (; next < events.size() && events[next].tick < from + block; ++next) { here.push_back(events[next].e); here.back().at = int(events[next].tick - from); }
        engine.process(s, patterns, t, here.data(), int(here.size()), block, [&](int sample, int status, int a, int b) {
            const double when = double(from + sample) * tick; auto& o = open[size_t(status & 15)][size_t(a & 127)]; const int kind = status & 0xf0;
            if (kind != 0x90 && kind != 0x80) return;
            if (o >= 0) { out[size_t(o)].end = when; o = -1; }
            if (kind == 0x90) { o = int(out.size()); out.push_back({ when, when, status & 15, a, b }); }
        });
    }
    for (auto& c : open) for (int o : c) if (o >= 0) out[size_t(o)].end = end;
    for (auto& n : out) n.end = std::min(n.end, end);
    std::erase_if(out, [](const Note& n) { return n.end <= n.start; });
    return out;
}
}
