#pragma once
#include "../../Shared/MidiEvents.h"
#include <array>
#include <optional>
#include <tuple>

// Turns the MIDI that reaches the writer into notes at their places in the song. No JUCE or REAPER. Places are in quarter notes.
namespace writer {
struct Note { double start = 0, end = 0; int channel = 0, pitch = 0, velocity = 0; };
struct Control { double at = 0; std::uint8_t status = 0, a = 0, b = 0; }; // pitch bend, controllers, pressure and programs
struct Span { double from = 0, to = 0; double length() const { return to - from; } bool operator==(const Span& s) const { return std::abs(from - s.from) < 1e-9 && std::abs(to - s.to) < 1e-9; } };
struct Part {
    std::vector<Note> notes;
    std::vector<Control> controls;
    bool empty() const { return notes.empty() && controls.empty(); }
};
inline constexpr double touching = 1e-4; // closer than this is the same place

// One stretch that was played without a jump.
struct Pass { Span span; Part part; };

// What the audio thread sends: a stretch of the song, followed by what came in during it. A gap between two stretches is a jump.
struct Message {
    enum Kind : std::uint8_t { stretch, event, stop };
    double at = 0, to = 0;      // to is only for a stretch
    Kind kind = stretch;
    std::uint8_t status = 0, a = 0, b = 0;
};

class Heard {
public:
    explicit Heard(bool all = false) : keepAll(all) {}              // all: also passes that were played over again
    void clear() { done.clear(); now.reset(); for (auto& o : open) o = {}; }
    void add(const Message& m) {
        if (!std::isfinite(m.at) || !std::isfinite(m.to)) return;
        if (m.kind == Message::stop) { finish(); return; }
        if (m.kind == Message::stretch) {
            if (now && std::abs(m.at - now->span.to) > 2e-3) finish(); // rounding in the host moves a stretch a little
            if (!now) { now.emplace(); now->span = { m.at, m.at }; }
            now->span.to = std::max(now->span.to, m.to);
            return;
        }
        if (!now) return;
        const double at = std::clamp(m.at, now->span.from, now->span.to);
        const int kind = m.status & 0xf0, channel = m.status & 15;
        if (kind < 0x80 || kind == 0xf0) return;
        if (kind == 0x80 || kind == 0x90) {
            end(channel, m.a & 127, at); // as a synth does it: the first end counts, and a second start replaces the first
            if (kind == 0x90 && (m.b & 127)) open[slot(channel, m.a & 127)] = { true, at, m.b & 127 };
        } else if (kind == 0xb0 && (m.a == 120 || m.a >= 123)) { // all notes off. Not written, since the notes end here
            for (int p = 0; p < 128; ++p) end(channel, p, at);
        } else now->part.controls.push_back({ at, m.status, std::uint8_t(m.a & 127), std::uint8_t(m.b & 127) });
    }
    void finish() { // a jump or a stop ends what still sounds
        if (!now) return;
        for (int c = 0; c < 16; ++c) for (int p = 0; p < 128; ++p) end(c, p, now->span.to);
        if (now->span.length() > touching) { done.push_back(std::move(*now)); forget(); }
        now.reset();
    }
    // Everything up to now, with the pass that is still going on.
    std::vector<Pass> passes() const {
        auto all = done;
        if (now) {
            all.push_back(*now);
            for (int c = 0; c < 16; ++c) for (int p = 0; p < 128; ++p) if (const auto& o = open[slot(c, p)]; o.on && now->span.to > o.at) all.back().part.notes.push_back({ o.at, now->span.to, c, p, o.velocity });
        }
        return all;
    }
private:
    struct Open { bool on = false; double at = 0; int velocity = 0; };
    static size_t slot(int channel, int pitch) { return size_t(channel * 128 + pitch); }
    void end(int channel, int pitch, double at) {
        auto& o = open[slot(channel, pitch)];
        if (o.on && at > o.at) now->part.notes.push_back({ o.at, at, channel, pitch, o.velocity });
        o = {};
    }
    // A pass that later ones played over again is of no more use. Looping for an hour must not fill the memory.
    void forget() {
        if (keepAll) return;
        const auto last = done.back().span;
        for (size_t i = done.size() - 1; i-- > 0;) if (done[i].span.from >= last.from - touching && done[i].span.to <= last.to + touching) done.erase(done.begin() + long(i));
        while (done.size() > 200) done.erase(done.begin());
    }
    const bool keepAll;
    std::vector<Pass> done;
    std::optional<Pass> now;
    std::array<Open, 16 * 128> open {};
};

// In order, and with no two notes of the same pitch and channel at once, which a MIDI item can't hold.
inline void tidy(Part& p) {
    std::stable_sort(p.notes.begin(), p.notes.end(), [](const Note& a, const Note& b) { return std::tuple(a.start, a.channel, a.pitch) < std::tuple(b.start, b.channel, b.pitch); });
    std::array<int, 16 * 128> last; last.fill(-1);
    for (size_t i = 0; i < p.notes.size(); ++i) {
        auto& n = p.notes[i]; auto& before = last[size_t((n.channel & 15) * 128 + (n.pitch & 127))];
        if (before >= 0) if (auto& b = p.notes[size_t(before)]; b.end > n.start) b.end = n.start;
        before = int(i);
    }
    p.notes.erase(std::remove_if(p.notes.begin(), p.notes.end(), [](const Note& n) { return !(n.end > n.start); }), p.notes.end());
    std::stable_sort(p.controls.begin(), p.controls.end(), [](const Control& a, const Control& b) { return a.at < b.at; });
}
// What a pass holds within a span. A note that began earlier counts only from where the span starts.
inline void take(Part& out, const Pass& pass, Span span) {
    const Span s { std::max(span.from, pass.span.from), std::min(span.to, pass.span.to) };
    for (const auto& n : pass.part.notes) if (std::min(n.end, s.to) - std::max(n.start, s.from) > touching && (n.start > s.from - touching || n.end - s.from > .05)) out.notes.push_back({ std::max(n.start, s.from), std::min(n.end, s.to), n.channel, n.pitch, n.velocity });
    for (const auto& c : pass.part.controls) if (c.at > s.from - touching && c.at < s.to - touching) out.controls.push_back({ std::max(c.at, s.from), c.status, c.a, c.b });
}
struct Gathered { Part part; std::vector<Span> missing; }; // missing: what was never played
// The newest pass counts wherever several have played.
inline Gathered gather(const std::vector<Pass>& passes, Span span) {
    Gathered out; out.missing = { span };
    for (size_t i = passes.size(); i-- > 0 && !out.missing.empty();) {
        std::vector<Span> left;
        for (const auto& m : out.missing) {
            const Span s { std::max(m.from, passes[i].span.from), std::min(m.to, passes[i].span.to) };
            if (s.length() < touching) { left.push_back(m); continue; }
            take(out.part, passes[i], s);
            if (s.from - m.from > touching) left.push_back({ m.from, s.from });
            if (m.to - s.to > touching) left.push_back({ s.to, m.to });
        }
        out.missing = std::move(left);
    }
    std::sort(out.missing.begin(), out.missing.end(), [](const Span& a, const Span& b) { return a.from < b.from; });
    tidy(out.part);
    return out;
}
// REAPER works through several items one after another. Each has a pass of its own, unless the next item starts right where the last one ended.
inline std::vector<Part> sortOut(const std::vector<Pass>& passes, const std::vector<Span>& items) {
    std::vector<Part> out(items.size()); std::vector<bool> used(passes.size());
    for (size_t i = 0; i < items.size(); ++i) {
        int best = -1;
        for (size_t p = 0; p < passes.size() && best < 0; ++p) if (!used[p] && std::abs(passes[p].span.from - items[i].from) < .05) best = int(p);
        for (size_t p = 0; p < passes.size() && best < 0; ++p) if (passes[p].span.from < items[i].from + .05 && passes[p].span.to > items[i].from + .05) best = int(p);
        if (best < 0) continue;
        used[size_t(best)] = true;
        take(out[i], passes[size_t(best)], items[i]); tidy(out[i]);
    }
    return out;
}

// As REAPER's list of a take's MIDI. toTicks: from the song to the take. length: where the take ends, in ticks.
template <class ToTicks> std::string toList(const Part& part, ToTicks toTicks, double length) {
    std::vector<midi::Listed> controls;
    for (const auto& c : part.controls) {
        const int kind = c.status & 0xf0; std::string bytes { char(c.status), char(c.a) };
        if (kind != 0xc0 && kind != 0xd0) bytes += char(c.b);
        controls.push_back({ std::max(0LL, std::llround(toTicks(c.at))), 0, bytes });
    }
    controls.push_back({ std::max(controls.empty() ? 0LL : controls.back().at, std::llround(length)), 0, std::string("\xb0\x7b\x00", 3) });
    std::vector<ItemNote> notes;
    for (const auto& n : part.notes) notes.push_back({ toTicks(n.start), toTicks(n.end), n.channel, n.pitch, n.velocity });
    return midi::replaceNotes(midi::writeList(controls), notes);
}
// The same number for the same MIDI, whatever is selected in the editor. Tells whether someone changed what was written.
inline std::string stampOf(const std::string& list) {
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&h](const void* p, size_t n) { for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const unsigned char*>(p)[i]) * 1099511628211ull; };
    for (const auto& e : midi::readList(list)) { const char flags = char(e.flags & ~midi::chosen); mix(&e.at, sizeof e.at); mix(&flags, 1); mix(e.bytes.data(), e.bytes.size()); }
    char s[24]; std::snprintf(s, sizeof s, "%016llx", static_cast<unsigned long long>(h)); return s;
}
}
