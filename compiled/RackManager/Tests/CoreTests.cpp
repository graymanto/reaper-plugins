#include "../Core/Engine.h"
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
    s.length = 1920; Snapshot::compile(s, snap); CHECK(snap.outputs[0].count == 1); CHECK(s.lanes[0].blocks.all().size() == 2);
    s.length = 3840;

    auto bad = s; bad.lanes[1].output = 0; CHECK(!Snapshot::compile(bad, snap));
    bad = s; bad.lanes[0].output = maxLanes; CHECK(!Snapshot::compile(bad, snap));
    bad = s; bad.length = 0; CHECK(!Snapshot::compile(bad, snap));
    bad = s; bad.length = Tick(40000); for (Tick t = 0; t < 20000; t += 2) bad.lanes[0].blocks.paint(t, t + 1);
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

int main() {
    time(); editing(); lanes(); playback(); exchange(); macros();
    std::cout << checks << " checks passed\n";
}
