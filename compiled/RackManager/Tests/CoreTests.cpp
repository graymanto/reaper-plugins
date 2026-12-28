#include "../Core/Engine.h"
#include "../Core/RackFile.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <random>
static int checks = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { std::cerr << "Failed line " << __LINE__ << ": " << #__VA_ARGS__ << '\n'; std::exit(1); } } while (false)
using namespace rack;
using State = Snapshot::State;
using List = std::vector<Block>;

static void time() {
    CHECK(floorMod(-1, 960) == 959); CHECK(floorMod(-960, 960) == 0); CHECK(snapDown(-1, 480) == -480);
    CHECK(snapNearest(240, 480) == 480); CHECK(snapNearest(239, 480) == 0); CHECK(snapDown(7, 0) == 7);
    CHECK(barsToTicks(4, 4, 4) == 15360); CHECK(barsToTicks(1, 7, 8) == 3360);
    CHECK(toTick(0.2499999999) == 240); CHECK(toTick(0.249) == 239); CHECK(toTick(-0.25) == -240);
}

static void editing() {
    Blocks b;
    b.paint(480, 0); CHECK(b.all() == List { { 0, 480 } });          // backwards drag
    b.paint(480, 960); CHECK(b.all() == List { { 0, 960 } });        // touching blocks join
    b.paint(1440, 1920); CHECK(b.all().size() == 2);
    b.erase(240, 480); CHECK(b.all() == List { { 0, 240 }, { 480, 960 }, { 1440, 1920 } });
    CHECK(b.contains(0)); CHECK(!b.contains(240)); CHECK(b.contains(959)); CHECK(!b.contains(960)); CHECK(!b.contains(-1));
    b.paint(100, 100); b.erase(100, 100); CHECK(b.all().size() == 3); // empty ranges do nothing
    b.replace(1, 200, 960); CHECK(b.all() == List { { 0, 960 }, { 1440, 1920 } });
    b.replace(0, 960, 0); b.replace(9, 0, 1); CHECK(b.all().size() == 2);
    b.invert(1680); CHECK(b.all() == List { { 960, 1440 }, { 1680, 1920 } }); // past the length is kept
    b.clear(); b.invert(960); CHECK(b.all() == List { { 0, 960 } });
    CHECK(Blocks::fromUntrusted({ { 900, 100 }, { 500, 700 }, { -50, 20 }, { 600, 9999 } }, 1000).all() == List { { 0, 20 }, { 500, 1000 } });

    // Random edits must match a plain on/off array.
    std::mt19937 random(1);
    std::uniform_int_distribution<int> at(0, 200), what(0, 2);
    for (int run = 0; run < 200; ++run) {
        Blocks blocks;
        std::array<bool, 200> plain {};
        for (int edit = 0; edit < 40; ++edit) {
            const int x = at(random), y = at(random), op = what(random);
            if (op == 2) { blocks.invert(200); for (auto& v : plain) v = !v; }
            else {
                op ? blocks.paint(x, y) : blocks.erase(x, y);
                for (int i = std::min(x, y); i < std::max(x, y); ++i) plain[std::size_t(i)] = op == 1;
            }
            bool same = true, tidy = true;
            for (int i = 0; i < 200; ++i) same = same && blocks.contains(i) == plain[std::size_t(i)];
            for (std::size_t i = 0; i < blocks.all().size(); ++i)
                tidy = tidy && blocks.all()[i].start < blocks.all()[i].end && (i == 0 || blocks.all()[i - 1].end < blocks.all()[i].start);
            CHECK(same); CHECK(tidy);
        }
    }
}

static void lanes() {
    Sequence s;
    CHECK(s.addLane("a", "ReaEQ", true) == 0); CHECK(s.addLane("b", "ReaDelay", false) == 1);
    CHECK(s.lanes[0].blocks.all() == List { { 0, s.length } }); CHECK(s.lanes[1].blocks.empty()); CHECK(s.lanes[1].restingOff);
    CHECK(s.addLane("a", "Again", true) == -1); CHECK(s.addLane("", "None", true) == -1);
    s.addLane("c", "ReaPitch", true);
    s.moveLane(0, 2); CHECK(s.lanes[2].fxGuid == "a"); CHECK(s.lanes[2].output == 0); CHECK(s.lanes[0].fxGuid == "b");
    s.moveLane(2, 0); CHECK(s.lanes[0].fxGuid == "a"); s.moveLane(0, 9); CHECK(s.lanes[0].fxGuid == "a");
    s.lanes.erase(s.lanes.begin() + 1); CHECK(s.freeOutput() == 1); // the gap is reused, others keep theirs
    while (s.addLane("x" + std::to_string(s.lanes.size()), "fx", true) >= 0) {}
    CHECK(int(s.lanes.size()) == maxLanes); CHECK(s.freeOutput() == -1);

    History<Sequence> history(2);
    Sequence now, before = now;
    history.commit(before, now); CHECK(!history.canUndo()); // nothing changed
    for (int i = 1; i <= 3; ++i) { before = now; now.origin = i; history.commit(before, now); }
    CHECK(history.undo(now)); CHECK(now.origin == 2); CHECK(history.undo(now)); CHECK(now.origin == 1); CHECK(!history.undo(now));
    CHECK(history.redo(now)); CHECK(now.origin == 2);
    before = now; now.origin = 9; history.commit(before, now); CHECK(!history.canRedo());
}

static void playback() {
    auto held = std::make_unique<Snapshot>();
    auto& snap = *held;
    Sequence s;
    s.length = 3840; s.addLane("a", "A", true); s.addLane("b", "B", false);
    s.lanes[0].blocks.clear(); s.lanes[0].blocks.paint(960, 1920); s.lanes[0].blocks.paint(3360, 3840);
    s.lanes[1].blocks.paint(0, 480); s.lanes[1].length = 1440; // loops against lane A
    CHECK(Snapshot::compile(s, snap));
    CHECK(snap.stateAt(0, 959) == State::off); CHECK(snap.stateAt(0, 960) == State::on);
    CHECK(snap.stateAt(0, 1919) == State::on); CHECK(snap.stateAt(0, 1920) == State::off);
    CHECK(snap.stateAt(0, 3839) == State::on); CHECK(snap.stateAt(0, 3840) == State::off);
    CHECK(snap.stateAt(0, 3840 * 1000 + 960) == State::on); CHECK(snap.stateAt(0, -1) == State::resting);
    CHECK(snap.stateAt(1, 1440) == State::on); CHECK(snap.stateAt(1, 3840) == State::off); CHECK(snap.stateAt(1, 4320) == State::on);
    CHECK(snap.stateAt(5, 0) == State::resting);

    s.origin = 3840; CHECK(Snapshot::compile(s, snap));
    CHECK(snap.stateAt(0, 960) == State::resting); CHECK(snap.stateAt(0, 4800) == State::on);
    s.origin = 0;

    s.lanes[1].solo = true; Snapshot::compile(s, snap); CHECK(snap.stateAt(0, 960) == State::off); CHECK(snap.stateAt(1, 0) == State::on);
    s.lanes[1].mute = true; Snapshot::compile(s, snap); CHECK(snap.stateAt(1, 0) == State::off); CHECK(snap.stateAt(0, 960) == State::on);
    s.lanes[1].mute = s.lanes[1].solo = false;

    // Shortening the loop hides later blocks without deleting them.
    s.length = 1920; Snapshot::compile(s, snap); CHECK(snap.loops[0][0].count == 1); CHECK(s.lanes[0].blocks.all().size() == 2);
    s.length = 3840;

    auto bad = s; bad.lanes[1].output = 0; CHECK(!Snapshot::compile(bad, snap));
    bad = s; bad.lanes[0].output = maxLanes; CHECK(!Snapshot::compile(bad, snap));
    bad = s; bad.length = 0; CHECK(!Snapshot::compile(bad, snap));
    bad = s; bad.length = Tick(80000); for (Tick t = 0; t < 40000; t += 2) bad.lanes[0].blocks.paint(t, t + 1);
    CHECK(!Snapshot::compile(bad, snap)); // more blocks than a snapshot holds

    Snapshot::compile(s, snap);
    Engine e; e.prepare(48000);
    CHECK(e.process(snap, 1.0, true, 512)[0] == 0); CHECK(e.process(snap, 0.0, true, 512)[0] == 1);
    CHECK(e.process(snap, 1.0, true, 512)[1] == 1); CHECK(e.process(snap, 0.0, true, 512)[1] == 0);
    CHECK(e.process(snap, 0.0, false, 512)[0] == 0); CHECK(e.process(snap, 0.0, false, 512)[1] == 1); // stopped: as before
    CHECK(e.process(snap, std::numeric_limits<double>::quiet_NaN(), true, 512)[0] == 0);
    CHECK(e.process(snap, 0.0, true, 512)[7] == 0); // unused outputs change nothing

    s.lanes[0].switching = s.lanes[1].switching = Switching::wetFade; s.lanes[0].fadeMs = 20; Snapshot::compile(s, snap);
    e.prepare(48000);
    CHECK(e.process(snap, 0.0, true, 480)[0] == 1);              // no fade as playback starts
    CHECK(std::abs(e.process(snap, 1.0, true, 480)[0] - .5f) < 1e-6f); CHECK(e.process(snap, 1.0, true, 480)[0] == 0);
    CHECK(std::abs(e.process(snap, 0.0, true, 480)[0] - .5f) < 1e-6f);
    CHECK(e.process(snap, 0.0, false, 480)[0] == 0); CHECK(e.process(snap, 0.0, false, 480)[1] == 1); // back to how each effect was
    s.lanes[0].fadeMs = std::numeric_limits<double>::infinity(); Snapshot::compile(s, snap);
    CHECK(snap.outputs[0].fadeMs == 0);

    // Whatever the block size, each block must match the state at its own start.
    s.lanes[0].switching = Switching::bypass; Snapshot::compile(s, snap); e.prepare(48000);
    for (int size : { 64, 441, 1024 }) {
        bool right = true;
        for (int i = 0; i * size < 48000 * 8; ++i) {
            const double quarters = double(i) * size / 24000.0; // 120 BPM
            const auto want = snap.stateAt(0, toTick(quarters)) == State::on ? 0.0f : 1.0f;
            right = right && e.process(snap, quarters, true, size)[0] == want;
        }
        CHECK(right);
    }
}

// The reader must never see half of one snapshot and half of another.
static void exchange() {
    auto shared = std::make_unique<SnapshotExchange>();
    auto received = std::make_unique<Snapshot>();
    unsigned revision = 0;
    CHECK(shared->tryRead(*received, revision)); CHECK(!shared->tryRead(*received, revision));
    std::atomic<bool> done { false };
    std::thread writer([&] {
        auto next = std::make_unique<Snapshot>();
        for (Tick i = 1; i <= 2000; ++i) {
            next->origin = i;
            next->blocks.front() = next->blocks.back() = { i, i + 1 };
            shared->publish(*next);
        }
        done = true;
    });
    bool whole = true;
    while (!done) {
        if (shared->tryRead(*received, revision))
            whole = whole && received->blocks.front() == received->blocks.back() && received->blocks.back().start == received->origin;
        std::this_thread::yield();
    }
    writer.join();
    shared->tryRead(*received, revision);
    CHECK(whole); CHECK(received->origin == 2000);
}

static void macros() {
    for (double curve : { -1.0, -.5, 0.0, .3, 1.0 }) {
        CHECK(shape(0, curve) == 0); CHECK(std::abs(shape(1, curve) - 1) < 1e-12);
        for (int i = 1; i <= 100; ++i) CHECK(shape(i / 100.0, curve) > shape((i - 1) / 100.0, curve));
    }
    CHECK(shape(.5, .5) < .5); CHECK(shape(.5, -.5) > .5); CHECK(shape(.25, 0) == .25);
    CHECK(valueAt(.8, .2, 0, .5) == .5); CHECK(valueAt(.8, .2, .4, 0) == .8);
    // Mapping keeps the parameter still where it can, and always leaves a usable range.
    for (int v = 0; v <= 20; ++v) for (int m = 0; m <= 20; ++m) {
        const auto [from, to] = fitRange(v / 20.0, m / 20.0);
        CHECK(from >= 0 && from <= 1 && to >= 0 && to <= 1);
        const bool full = from == 0 && to == 1;
        CHECK(full || std::abs(valueAt(from, to, 0, m / 20.0) - v / 20.0) < 1e-9);
        CHECK(m != 0 || std::abs(from - v / 20.0) < 1e-9); // a fresh macro never moves anything
        CHECK(std::abs(from - to) >= .25);
    }
    Sequence s;
    CHECK(s.addTarget(0, "a", 3, .5, 0)); CHECK(!s.addTarget(1, "a", 3, .5, 0)); CHECK(!s.addTarget(8, "a", 4, 0, 0)); CHECK(!s.addTarget(0, "", 4, 0, 0));
    for (int i = 1; i < maxTargets; ++i) CHECK(s.addTarget(i % maxMacros, "b", i, .5, 0));
    CHECK(!s.addTarget(0, "c", 0, 0, 0));
    s.macros[0].targets[0] = { 0, "a", "", "", 3, 1, .5, 0, true };
    auto snap = std::make_unique<Snapshot>();
    CHECK(Snapshot::compile(s, *snap));
    std::array<float, maxMacros> knobs {}; knobs[0] = .5f;
    CHECK(snap->targetValue(0, knobs, 0) == .75f); CHECK(snap->targetValue(1, knobs, 0) == .5f);
    s.macros[0].targets.clear();
    CHECK(Snapshot::compile(s, *snap)); CHECK(snap->targetValue(0, knobs, .3f) == .3f);
    CHECK(s.addTarget(0, "c", 0, 0, 0)->output == 0); // the freed output is used again
    s.macros[1].targets[0].output = 0; CHECK(!Snapshot::compile(s, *snap));
}

static void patterns() {
    Sequence s;
    s.length = 3840; s.addLane("a", "A", true); s.addLane("b", "B", false);
    s.lanes[0].blocks.clear(); s.lanes[0].blocks.paint(0, 960); s.patternName = "Verse";
    const auto verse = s;
    CHECK(s.addPattern(true) == 1); CHECK(s.pattern == 1); CHECK(s.patternName == "Verse copy"); CHECK(s.lanes == verse.lanes);
    s.lanes[0].blocks.clear(); s.lanes[0].blocks.paint(1920, 3840); s.lanes[1].length = 1440; s.length = 7680; s.patternName = "Chorus";
    const auto chorus = s;
    CHECK(s.openPattern(0)); CHECK(s.lanes == verse.lanes); CHECK(s.length == 3840); CHECK(s.patternName == "Verse");
    CHECK(!s.openPattern(5)); CHECK(s.pattern == 0);
    CHECK(s.openPattern(1)); CHECK(s == chorus); // opening moves things about but loses nothing
    CHECK(s.addPattern(false) == 2); CHECK(s.lanes[0].blocks.all() == List { { 0, 7680 } }); CHECK(s.lanes[1].blocks.empty()); CHECK(s.lanes[1].length == 0);

    // Whichever is open, the same patterns play.
    auto snap = std::make_unique<Snapshot>();
    for (int open : { 0, 1, 2 }) {
        s.openPattern(open); CHECK(Snapshot::compile(s, *snap));
        CHECK(snap->stateAt(0, 0, 0) == State::on); CHECK(snap->stateAt(0, 960, 0) == State::off); CHECK(snap->stateAt(0, 3840, 0) == State::on);
        CHECK(snap->stateAt(0, 0, 1) == State::off); CHECK(snap->stateAt(0, 1920, 1) == State::on); CHECK(snap->stateAt(0, 3840, 1) == State::off);
        CHECK(snap->stateAt(0, 5000, 2) == State::on); CHECK(snap->stateAt(1, 0, 2) == State::off);
        CHECK(snap->stateAt(0, 0, 3) == State::resting); // no such pattern
    }
    // A new lane leaves the sound alone in every pattern, even when it takes a deleted lane's output.
    s.openPattern(0); s.lanes.erase(s.lanes.begin()); CHECK(s.addLane("c", "C", true) == 1); CHECK(s.lanes[1].output == 0);
    CHECK(Snapshot::compile(s, *snap));
    for (Tick t = 0; t < 7680; t += 480) for (int p : { 0, 1, 2 }) CHECK(snap->stateAt(0, t, p) == State::on);

    // Numbers stay put when others go.
    CHECK(s.removePattern(1)); CHECK(s.hasPattern(0) && !s.hasPattern(1) && s.hasPattern(2)); CHECK(!s.removePattern(1));
    CHECK(s.removePattern(0)); CHECK(s.pattern == 2); CHECK(!s.removePattern(2)); CHECK(s.patternCount() == 1);
    CHECK(s.addPattern(true) == 0); CHECK(s.others.size() == 1);
    while (s.addPattern(true) >= 0) {}
    CHECK(s.patternCount() == maxPatterns); CHECK(Snapshot::compile(s, *snap));
    for (int i = 1; i < int(s.others.size()); ++i) CHECK(s.others[std::size_t(i - 1)].number < s.others[std::size_t(i)].number);
    s.others[0].number = s.pattern; CHECK(!Snapshot::compile(s, *snap));

    PatternSwitch w;
    CHECK(w.next(2, true, true, 5.5, 4) == 2);                                     // starting mid-bar
    CHECK(w.next(3, true, true, 5.6, 4) == 2); CHECK(w.next(3, true, true, 7.99, 4) == 2);
    CHECK(w.next(3, true, true, 8.01, 8) == 3);                                    // waits for the bar
    CHECK(w.next(1, true, true, 8.03, 8) == 1);                                    // a block late still counts
    CHECK(w.next(4, true, true, 8.9, 8) == 1); CHECK(w.next(1, true, true, 9, 8) == 1); CHECK(w.next(1, true, true, 12, 12) == 1); // changed back in time
    CHECK(w.next(5, true, true, 14, 12) == 1); CHECK(w.next(5, true, true, 13, 12) == 5); // looped within one bar
    CHECK(w.next(6, true, true, 14, 12) == 5); CHECK(w.next(6, true, true, 30, 28) == 6); // jumped to another bar
    CHECK(w.next(7, false, true, 30.5, 28) == 7);                                  // at once
    CHECK(w.next(8, true, true, 30.6, 28) == 7); CHECK(w.next(8, true, false, 30.6, 28) == 8); // stopped
    // Automation on a bar line lands on that bar whatever the block size.
    for (int size : { 32, 512, 2048 }) for (double bpm : { 60.0, 120.0, 200.0 }) {
        PatternSwitch p;
        bool right = true;
        double before = 0;
        for (int i = 0;; ++i) {
            const double q = double(i) * size / 48000 * bpm / 60;
            if (q > 12) break;
            // The host hands over the value from the start of the previous block at worst.
            const int got = p.next(before >= 4 ? 1 : 0, true, true, q, std::floor(q / 4) * 4);
            const double late = 2.0 * size / 48000 * bpm / 60;
            if (q < 4) right = right && got == 0;
            if (q >= 4 + late) right = right && got == 1;
            before = q;
        }
        CHECK(right);
    }
    Engine e; e.prepare(48000);
    Sequence two; two.addLane("a", "A", true); two.addPattern(true); two.lanes[0].blocks.clear();
    CHECK(Snapshot::compile(two, *snap));
    CHECK(e.process(*snap, 1, true, 512, 0)[0] == 0); CHECK(e.process(*snap, 1, true, 512, 1)[0] == 1); CHECK(e.process(*snap, 1, true, 512, 9)[0] == 0);
}

static void song() {
    Sequence s;
    s.length = 3840; s.addLane("a", "A", true); s.addLane("b", "B", false); s.addPattern(true); s.lanes[0].blocks.clear(); s.openPattern(0);
    const auto plain = s;
    s.openSong(); CHECK(s.pattern == songPattern); CHECK(s.patternCount() == 2); CHECK(!s.songHasBlocks());
    s.openPattern(0); CHECK(s == plain); // looking at an empty timeline leaves no trace
    s.openSong(); s.lanes[1].blocks.paint(96000, 97920); CHECK(s.songHasBlocks()); CHECK(s.drawnInSong(1)); CHECK(!s.drawnInSong(0));
    auto snap = std::make_unique<Snapshot>();
    for (int open : { songPattern, 0, 1 }) {
        s.openPattern(open); CHECK(Snapshot::compile(s, *snap)); CHECK(s.drawnInSong(1));
        CHECK(snap->stateAt(1, 95999, 0) == State::off); CHECK(snap->stateAt(1, 96000, 0) == State::on); CHECK(snap->stateAt(1, 97920, 0) == State::off);
        CHECK(snap->stateAt(1, 96000, 7) == State::on);                                              // whatever the pattern
        CHECK(snap->stateAt(0, 96000, 0) == State::on); CHECK(snap->stateAt(0, 96000, 1) == State::off); // untouched lanes follow theirs
        CHECK(snap->stateAt(0, 96000, 7) == State::resting);
    }
    s.playSong = false; CHECK(Snapshot::compile(s, *snap)); CHECK(snap->stateAt(1, 96000, 0) == State::off); s.playSong = true;
    s.lanes[1].mute = true; Snapshot::compile(s, *snap); CHECK(snap->stateAt(1, 96000, 0) == State::off); s.lanes[1].mute = false;
    s.openSong(); CHECK(s.addLane("c", "C", true) == 2); CHECK(s.lanes[2].blocks.empty()); // a new lane plays its patterns, fully on
    Snapshot::compile(s, *snap); CHECK(snap->stateAt(2, 50000, 0) == State::on); CHECK(snap->stateAt(2, 50000, 1) == State::on);
    CHECK(!s.removePattern(songPattern)); CHECK(s.addPattern(true) == 2); CHECK(s.length == 3840); // copies a pattern, never the timeline
    CHECK(s.removePattern(2)); CHECK(s.pattern == 1); CHECK(s.removePattern(1)); CHECK(s.pattern == 0); CHECK(!s.removePattern(0)); CHECK(s.songHasBlocks());
    s.playSong = false; s.clearSong(); CHECK(s.playSong); CHECK(!s.songHasBlocks()); CHECK(s.others.empty());
}

static void chains() {
    Sequence s;
    auto snap = std::make_unique<Snapshot>();
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-5; };
    const std::array<float, maxMacros> knobs { 0, .5f };
    Snapshot::compile(s, *snap); for (float v : snap->chainMix(1)) CHECK(v == 0); // none at all
    CHECK(s.addChain("a", "Clean")->number == 0); CHECK(s.addChain("b", "Crush")->number == 1); CHECK(s.addChain("c", "Wide")->number == 2); CHECK(!s.addChain("b", "again"));
    CHECK(Snapshot::compile(s, *snap));
    auto mix = snap->chainMix(1); CHECK(mix[0] == 1 && mix[1] == 0 && mix[2] == 0);
    mix = snap->chainMix(2.25); CHECK(near(mix[1], .75) && near(mix[2], .25) && mix[0] == 0);
    mix = snap->chainMix(8); CHECK(mix[2] == 1); mix = snap->chainMix(0.2); CHECK(mix[0] == 1);
    for (double at = 1; at <= 8; at += .037) { double sum = 0; for (float v : snap->chainMix(at)) sum += v; CHECK(near(sum, 1)); }
    CHECK(near(snap->chainOutput(0, .25f), .75)); CHECK(near(snap->chainOutput(1, .25f), .25)); CHECK(snap->chainOutput(5, 1) == 0);
    s.constantPower = true; s.chains[1].level = .5; Snapshot::compile(s, *snap); CHECK(near(snap->chainLevel(2, .25f), .5)); CHECK(near(snap->chainLevel(1, .25f), .25)); s.constantPower = false; s.chains[1].level = 1;

    // What moves the blend.
    Snapshot::compile(s, *snap); CHECK(snap->chainPosition(2.5, knobs, 0) == 2.5);
    s.chainSource = ChainSource::macro; s.chainMacro = 1; Snapshot::compile(s, *snap); CHECK(near(snap->chainPosition(3, knobs, 0), 2));
    s.chainSource = ChainSource::pattern; s.chainAt = 3; s.addPattern(true); CHECK(s.chainAt == 3); s.chainAt = 1; *s.chainAtOf(0) = 2;
    Snapshot::compile(s, *snap); CHECK(snap->chainPosition(3, knobs, 0) == 2 && snap->chainPosition(3, knobs, 1) == 1 && snap->chainPosition(3, knobs, 5) == 0);
    s.openPattern(0); CHECK(s.chainAt == 2);

    // Removing one leaves the others' numbers alone, and positions between them still make sense.
    s.removeChain(1); CHECK(s.chainAt == 1); CHECK(s.chains.size() == 2 && s.chains[1].number == 2); Snapshot::compile(s, *snap);
    mix = snap->chainMix(2); CHECK(near(mix[0], .5) && near(mix[2], .5)); CHECK(near(snap->chainAtFraction(1), 3)); CHECK(near(snap->chainAtFraction(.5), 2));
    CHECK(s.addChain("d", "New")->number == 1); CHECK(s.chains[1].fxGuid == "d");
    while (s.addChain("x" + std::to_string(s.chains.size()), "")) {} CHECK(int(s.chains.size()) == maxChains);

    // A jump is a crossfade of the set length, whatever the block size, and never dips.
    s.chainFadeMs = 100; Snapshot::compile(s, *snap);
    for (int block : { 32, 480, 2048 }) {
        ChainBlend blend; blend.prepare(48000);
        CHECK(blend.process(*snap, 1, block)[0] == 1); // no fade when it first starts
        int blocks = 0; while (blend.process(*snap, 4, block)[3] < 1) { double sum = 0; for (float v : blend.process(*snap, 0, block)) sum += v; CHECK(near(sum, 1)); ++blocks; }
        CHECK(std::abs((blocks + 1) * block - 4800) <= block);
        const auto held = blend.process(*snap, 0, block); CHECK(held[3] == 1);
        blend.process(*snap, 1.5, block); for (int i = 0; i < 400; ++i) blend.process(*snap, 1.5, block); // from one chain to two
        CHECK(near(blend.process(*snap, 1.5, block)[0], .5));
    }
    s.chains[1].number = 0; CHECK(!Snapshot::compile(s, *snap));
}

// A track's saved text, cut down to the parts that matter.
static void rackFile() {
    const std::string wanted = "<CONTAINER Container Mine\nCONTAINER_CFG 2 2 2 0\nSHOW 0\nBYPASS 0 0 0\n<VST \"Rack\"\nAAAA\n>\nFLOATPOS 1 2 3 4\nFXID {A}\nWAK 0 0\n"
        "BYPASS 1 0 0\n<CONTAINER Container Inner\nBYPASS 0 0 0\n<JS x\n1 2\n>\nFXID {C}\nWAK 0 0\n>\nWET 0 0\nFXID {B}\n<PROGRAMENV 1:wet 0\nPLINK 1 0:-1 92 0\n>\nWAK 0 0\nPARALLEL 1\n>\n";
    std::string inside = wanted; inside.replace(inside.find("FLOATPOS"), 8, "FLOAT"); inside.replace(inside.find("WAK 0 0\n"), 0, "<PARMENV 3 0 1\nPT 0 0\n<X\n>\n>\n");
    const std::string track = "<TRACK {T}\nNAME x\nFXID {Z}\n<FXCHAIN\nSHOW 0\nBYPASS 0 0 0\n<VST \"Before\"\n>\nFXID {0}\nWAK 0 0\nBYPASS 0 0 0\n" + inside
        + "FLOAT 5 6 7 8\nFXID {R}\n<PARMENV 1 0 1\nPT 0 1\n>\nWAK 0 0\nPARALLEL 1\nBYPASS 0 0 0\n<JS after\n>\nFXID {9}\nWAK 0 0\n>\n<ITEM\n>\n>\n";
    const std::string expected = "BYPASS 0 0 0\n" + wanted + "FLOATPOS 5 6 7 8\nFXID {R}\nWAK 0 0\n";
    CHECK(rackFromTrack(track, "{R}") == expected);
    std::string indented; for (std::size_t at = 0; at < track.size();) { const auto end = track.find('\n', at); indented += "  " + track.substr(at, end - at) + "\r\n"; at = end + 1; }
    CHECK(rackFromTrack(indented, "{R}") == expected);
    CHECK(rackFromTrack(track, "{B}").substr(0, 39) == "BYPASS 1 0 0\n<CONTAINER Container Inner"); CHECK(rackFromTrack(track, "{B}").find("PARALLEL") == std::string::npos);
    for (const char* id : { "{A}", "{C}", "{Z}", "{9}", "{none}", "" }) CHECK(rackFromTrack(track, id).empty()); // not containers
    for (std::size_t cut = 0; cut < track.size(); ++cut) { const auto part = rackFromTrack(std::string_view(track).substr(0, cut), "{R}"); CHECK(part.empty() || expected.substr(0, 60) == part.substr(0, 60)); }
    CHECK(rackFromTrack(">\n>\n", "{R}").empty());
}

int main() {
    time(); editing(); lanes(); playback(); exchange(); macros(); patterns(); song(); chains(); rackFile();
    std::cout << checks << " checks passed\n";
}
