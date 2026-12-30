#include "../Core/Engine.h"
#include <cstdio>
#include <numbers>
#include <thread>
using namespace hub;
static int checks = 0, failed = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; std::printf("line %d: %s\n", __LINE__, #x); } } while (0)
static bool near(double a, double b, double by = 1e-4) { return std::abs(a - b) <= by; }

// Plays a hub block by block at 48 kHz and 120 beats a minute, unless told otherwise.
struct Player {
    Engine engine;
    Input in;
    double scene = 1;
    std::vector<Event> events;
    std::vector<float> sound;
    explicit Player(const Hub& h, int block = 480) { in.samples = block; in.playing = true; engine.prepare(48000); engine.publish(h); }
    const std::array<float, maxTargets>& next() {
        in.events = events.data(); in.eventCount = int(events.size());
        in.left = in.right = sound.empty() ? nullptr : sound.data();
        const auto& r = engine.process(in, scene);
        events.clear();
        if (in.playing) in.beats += in.samples / 48000.0 * in.bpm / 60;
        return r;
    }
    void run(double seconds) { for (int i = 0, n = int(std::round(seconds * 48000 / in.samples)); i < n; ++i) next(); }
    double value(int slot = 0) const { return engine.slot(int(scene) - 1, slot).value; }
};
// One modulator moving target 0 from 0.2 to 0.8.
static Hub one(Type type) {
    Hub h;
    h.targets.push_back({ 0, "{A}", "Fx", "Cutoff", 3, .2 });
    h.scenes[0].add(type);
    h.scenes[0].routes.push_back({ 0, false, 0, 0, Field::rate, .2, .8, 0 });
    return h;
}

static void shapes() {
    double worst = 0;
    for (int i = 0; i <= 1000; ++i) worst = std::max(worst, std::abs(evaluate(sineWave(), i / 1000.0) - (.5 + .5 * std::sin(2 * std::numbers::pi * i / 1000))));
    CHECK(worst < .001);
    for (int n = 0; n < int(waves().size()); ++n) { const auto& p = waves()[std::size_t(n)].points; CHECK(isValid(p)); CHECK(waveOf(p) == n); for (int i = 0; i <= 200; ++i) { const double v = evaluate(p, i / 200.0); CHECK(v >= -1e-9 && v <= 1 + 1e-9); } }
    Points drawn = sineWave(); drawn[1].y = .9; CHECK(waveOf(drawn) == -1 && isValid(drawn));
    drawn[1].x = -1; CHECK(!isValid(drawn)); CHECK(!isValid({}));
    CHECK(near(evaluate(waves()[4].points, .49), 1) && near(evaluate(waves()[4].points, .5), 0)); // Square
}
static void timing() {
    auto h = one(Type::shape); h.scenes[0].modulators[0].points = waves()[2].points; h.scenes[0].modulators[0].beats = 2; // a saw every 2 beats
    { Player p(h); for (int i = 0; i < 400; ++i) { const double beats = p.in.beats; const double v = double(p.next()[0]); CHECK(near(v, .2 + .6 * std::fmod(beats / 2, 1), 1e-3)); } }
    { Player p(h); p.in.beats = 1001.5; CHECK(near(double(p.next()[0]), .2 + .6 * .75, 1e-3)); p.in.beats = 3; CHECK(near(double(p.next()[0]), .5, 1e-3)); } // jumps land in the right place
    { auto q = h; q.scenes[0].modulators[0].phase = .25; Player p(q); CHECK(near(double(p.next()[0]), .35, 1e-3)); }
    { auto q = h; q.scenes[0].modulators[0].sync = false; q.scenes[0].modulators[0].hz = 2; Player p(q); p.in.playing = false; p.run(.25); p.next(); CHECK(near(p.value(), .5, .001)); } // runs while stopped
    { auto q = h; q.scenes[0].modulators[0].on = false; Player p(q); p.run(.3); CHECK(near(double(p.next()[0]), .2)); }
    { auto q = h; q.scenes[0].modulators[0].depth = .5; Player p(q); p.in.beats = 1; CHECK(near(double(p.next()[0]), .2 + .5 * .3, 1e-3)); }
    { auto q = h; q.scenes[0].routes[0].from = .8; q.scenes[0].routes[0].to = .1; Player p(q); CHECK(near(double(p.next()[0]), .8)); p.in.beats = 1.999; CHECK(near(double(p.next()[0]), .1, .01)); }
    // From notes: waits, starts at the note, stops at the end
    auto n = h; n.scenes[0].modulators[0].fromNotes = n.scenes[0].modulators[0].once = true;
    { Player p(n); p.run(.5); CHECK(near(p.value(), 0)); p.events = { { 240, 0x90, 60, 100 } }; p.next(); CHECK(near(p.value(), .005, 1e-6)); p.run(.5); CHECK(near(p.value(), .505, 1e-6)); p.run(1); CHECK(near(p.value(), 1)); CHECK(!p.engine.slot(0, 0).moving);
      p.events = { { 0, 0x93, 60, 100 } }; p.next(); CHECK(near(p.value(), .01, 1e-6)); }
    // Smoothing
    { auto q = one(Type::knob); q.scenes[0].modulators[0].smooth = 100; Player p(q, 48); p.next(); p.in.knobs[0] = 1; p.run(.1); CHECK(near(p.value(), 1 - std::exp(-1), .01)); }
}
static void stepsAndRandom() {
    auto h = one(Type::shape); auto& m = h.scenes[0].modulators[0]; m.steps = true; m.levels = { 1, 0, .5, .25 }; m.beats = 4;
    { Player p(h); for (double b : { 0.0, 1.0, 2.0, 3.0, 3.99 }) { p.in.beats = b; p.next(); CHECK(near(p.value(), m.levels[std::size_t(b)])); } }
    m.glide = .5; { Player p(h); p.in.beats = .25; p.next(); CHECK(near(p.value(), 1)); p.in.beats = .75; p.next(); CHECK(near(p.value(), .5, 1e-3)); p.in.beats = 3.75; p.next(); CHECK(near(p.value(), .625, 1e-3)); }
    auto r = one(Type::random); r.scenes[0].modulators[0].beats = 1;
    std::vector<double> first; double low = 1, high = 0;
    { Player p(r); for (int i = 0; i < 64; ++i) { p.in.beats = i + .5; p.next(); first.push_back(p.value()); low = std::min(low, p.value()); high = std::max(high, p.value()); } }
    CHECK(low < .1 && high > .9);
    { Player p(r, 128); for (int i = 63; i >= 0; --i) { p.in.beats = i + .1; p.next(); CHECK(near(p.value(), first[std::size_t(i)], 1e-9)); } } // the same every time
    r.scenes[0].modulators[0].seed = 9; { Player p(r); int same = 0; for (int i = 0; i < 64; ++i) { p.in.beats = i + .5; p.next(); same += near(p.value(), first[std::size_t(i)]); } CHECK(same < 4); }
    r.scenes[0].modulators[0].glide = 1; { Player p(r, 64); double last = -1, jump = 0; for (int i = 0; i < 3000; ++i) { p.next(); if (last >= 0) jump = std::max(jump, std::abs(p.value() - last)); last = p.value(); } CHECK(jump < .02); }
}
static void fromMidi() {
    const auto play = [](Hub h, std::vector<Event> e) { Player p(h); p.events = std::move(e); p.next(); return p.value(); };
    CHECK(near(play(one(Type::velocity), { { 0, 0x90, 60, 127 } }), 1) && near(play(one(Type::velocity), {}), 0));
    CHECK(near(play(one(Type::note), { { 0, 0x90, 66, 1 } }), .5) && near(play(one(Type::note), { { 0, 0x90, 10, 1 } }), 0) && near(play(one(Type::note), { { 0, 0x90, 120, 1 } }), 1));
    CHECK(near(play(one(Type::bend), {}), .5) && near(play(one(Type::bend), { { 0, 0xe0, 127, 127 } }), 1) && near(play(one(Type::bend), { { 0, 0xe0, 0, 0 } }), 0) && near(play(one(Type::bend), { { 0, 0xe0, 0, 64 } }), .5));
    CHECK(near(play(one(Type::controller), { { 0, 0xb2, 1, 127 } }), 1) && near(play(one(Type::controller), { { 0, 0xb2, 2, 127 } }), 0));
    CHECK(near(play(one(Type::pressure), { { 0, 0x90, 60, 9 }, { 1, 0xd0, 127, 0 } }), 1) && near(play(one(Type::pressure), { { 0, 0x90, 60, 9 }, { 1, 0xa0, 60, 127 } }), 1) && near(play(one(Type::pressure), { { 0, 0x90, 60, 9 }, { 1, 0xa0, 61, 127 } }), 0));
    { Player p(one(Type::pressure)); p.events = { { 0, 0x90, 60, 9 }, { 1, 0xd0, 127, 0 } }; p.next(); p.events = { { 0, 0x80, 60, 0 } }; p.next(); CHECK(near(p.value(), 0)); } // let go with the note
    auto c = one(Type::velocity); c.scenes[0].modulators[0].channel = 3;
    CHECK(near(play(c, { { 0, 0x92, 60, 127 } }), 1) && near(play(c, { { 0, 0x90, 60, 127 } }), 0));
    { Player p(one(Type::knob)); p.in.knobs[0] = .3f; p.next(); CHECK(near(double(p.next()[0]), .2 + .6 * .3)); }
    { auto h = one(Type::pad); h.targets.push_back({ 5, "{A}", "Fx", "Res", 4, 0 }); h.scenes[0].routes.push_back({ 0, true, 5, 0, Field::rate, 0, 1, 0 }); Player p(h); p.in.knobs[0] = 1; p.in.seconds[0] = .25f; const auto& v = p.next(); CHECK(near(double(v[0]), .8) && near(double(v[5]), .25)); }
}
static void envelopes() {
    auto h = one(Type::envelope); auto& m = h.scenes[0].modulators[0]; m.attack = 100; m.decay = 200; m.sustain = .5; m.release = 300;
    { Player p(h, 48); p.run(.05); CHECK(near(p.value(), 0)); p.events = { { 0, 0x90, 60, 127 } }; p.run(.05); CHECK(near(p.value(), .5, .011)); p.run(.05); CHECK(p.value() > .97); p.run(.2); CHECK(near(p.value(), .505, .01)); p.run(1); CHECK(near(p.value(), .5, 1e-3));
      p.events = { { 0, 0x80, 60, 0 } }; p.run(.3); CHECK(p.value() < .01); p.run(.2); CHECK(p.value() == 0 && !p.engine.slot(0, 0).moving); }
    { Player p(h, 4096); p.events = { { 2048, 0x90, 60, 127 } }; p.next(); CHECK(near(p.value(), 2048 / 48000.0 / .1, 1e-6)); } // starts where the note is, even in a long block
    { Player p(h, 48); p.events = { { 0, 0x90, 60, 127 }, { 0, 0x90, 64, 127 } }; p.run(.4); p.events = { { 0, 0x80, 64, 0 } }; p.run(.3); CHECK(near(p.value(), .5, .01)); } // held by the other note
    m.byVelocity = 1; { Player p(h, 48); p.events = { { 0, 0x90, 60, 64 } }; double top = 0; for (int i = 0; i < 150; ++i) { p.next(); top = std::max(top, p.value()); } CHECK(near(top, 64. / 127, .02)); }
    m.byVelocity = 0; m.fromSound = true; m.attack = 5;
    { Player p(h, 480); p.sound.assign(480, .001f); p.run(.2); CHECK(near(p.value(), 0)); p.sound.assign(480, .5f); p.run(.03); CHECK(p.value() > .7); p.run(1); CHECK(near(p.value(), .5, .01)); p.sound.assign(480, 0); p.run(1.5); CHECK(near(p.value(), 0, .01)); }
    auto f = one(Type::follower);
    { Player p(f); p.sound.assign(480, .1f); p.run(1); CHECK(near(p.value(), 20. / 34, .01)); CHECK(near(p.engine.slot(0, 0).level, -20, .1)); p.sound.assign(480, 0); p.run(3); CHECK(near(p.value(), 0)); }
}
static void together() {
    // Two modulators on one target add up from where it rests, and one on its own reaches both ends of its range.
    auto h = one(Type::knob); h.scenes[0].add(Type::knob); h.targets[0].rest = .5; auto& r = h.scenes[0].routes; r[0].from = .5; r[0].to = .7; r.push_back({ 1, false, 0, 0, Field::rate, .5, .4, 0 });
    { Player p(h); CHECK(near(double(p.next()[0]), .5)); p.in.knobs[0] = 1; CHECK(near(double(p.next()[0]), .7)); p.in.knobs[1] = 1; CHECK(near(double(p.next()[0]), .6)); }
    r[0].to = 1; r[1].to = 1; { Player p(h); p.in.knobs[0] = p.in.knobs[1] = 1; CHECK(near(double(p.next()[0]), 1)); }
    // A knob moves another modulator's rate, depth and phase.
    auto g = one(Type::shape); g.scenes[0].modulators[0].points = waves()[2].points; g.scenes[0].add(Type::knob);
    g.scenes[0].routes.push_back({ 1, false, -1, 0, Field::rate, .5, .625, 0 }); // twice as fast
    { Player p(g); p.in.knobs[1] = 1; p.next(); p.next(); double before = p.value(); double worst = 0; for (int i = 0; i < 100; ++i) { p.next(); double d = p.value() - before; if (d < -.5) d += 1; worst = std::max(worst, std::abs(d - 2 * .02 / 4)); before = p.value(); } CHECK(worst < 1e-6); } // 0.02 beats a block, 4 beats a cycle
    { Player p(g); double last = 0, jump = 0; for (int i = 0; i < 120; ++i) { p.in.knobs[1] = float(i % 40) / 40; p.next(); jump = std::max(jump, std::abs(p.value() - last)); last = p.value(); } CHECK(jump < .02); } // changing it never jumps
    g.scenes[0].routes.back().field = Field::depth; g.scenes[0].routes.back().from = 1; g.scenes[0].routes.back().to = 0;
    { Player p(g); p.in.knobs[1] = 1; p.in.beats = 3; p.next(); p.in.beats = 3; CHECK(near(double(p.next()[0]), .2)); }
    // Modulators that move each other settle rather than run away.
    auto loop = one(Type::shape); loop.scenes[0].add(Type::shape); loop.scenes[0].routes.push_back({ 0, false, -1, 1, Field::rate, 0, 1, 0 }); loop.scenes[0].routes.push_back({ 1, false, -1, 0, Field::rate, 0, 1, 0 });
    { Player p(loop); for (int i = 0; i < 5000; ++i) { const auto v = p.next()[0]; CHECK(std::isfinite(v) && v >= .2f - 1e-4f && v <= .8f + 1e-4f); } }
}
static void routing() {
    // Three in a row: a knob sets how far the second goes, and that sets the third's depth.
    auto h = one(Type::knob); auto& s = h.scenes[0]; s.add(Type::knob); s.add(Type::knob);
    CHECK(s.join(1, false, 0, Field::depth) && s.join(2, false, 1, Field::depth) && !s.join(1, false, 0, Field::depth) && !s.join(0, false, 0, Field::depth) && !s.join(1, false, 0, Field::rate));
    { Player p(h); p.in.knobs = { 1, 1, 0 }; p.run(.1); CHECK(near(double(p.next()[0]), .2)); p.in.knobs[2] = 1; p.run(.1); CHECK(near(double(p.next()[0]), .8)); p.in.knobs[2] = .5f; p.run(.1); CHECK(near(double(p.next()[0]), .5)); }
    // Moving one route's amount leaves the same modulator's other routes alone.
    auto w = one(Type::knob); auto& t = w.scenes[0]; w.targets.push_back({ 1, "{A}", "Fx", "Pan", 4, .5 }); t.add(Type::knob); { Route r; r.output = 1; r.from = .5; r.to = 1; CHECK(t.add(r)); }
    CHECK(t.ride(1, false, t.routes[0]) && !t.ride(1, false, t.routes[0]) && !t.ride(0, false, t.routes[0]) && !t.ride(1, false, t.routes.back()));
    const auto both = [](Player& p, float a, float b, double x, double y) { p.in.knobs[0] = a; p.in.knobs[1] = b; p.next(); const auto v = p.next(); return near(double(v[0]), x) && near(double(v[1]), y); };
    { Player p(w); CHECK(both(p, 1, 0, .2, 1)); CHECK(both(p, 1, .5, .5, 1)); CHECK(both(p, 1, 1, .8, 1)); CHECK(both(p, 0, 1, .2, .5)); }
    { auto off = w; off.scenes[0].modulators[1].on = false; Player p(off); CHECK(both(p, 1, 0, .8, 1)); } // switched off, everything gets through
    { auto gone = w; gone.scenes[0].routes.erase(gone.scenes[0].routes.begin()); gone.tidy(); CHECK(gone.scenes[0].routes.size() == 1 && gone.targets.size() == 1); }
    { auto gone = w; gone.scenes[0].remove(1); CHECK(gone.scenes[0].routes.size() == 2); gone.scenes[0].remove(0); CHECK(gone.scenes[0].routes.empty()); }
    for (std::size_t a = 0; a < t.routes.size(); ++a) for (std::size_t b = 0; b < t.routes.size(); ++b) CHECK((t.routes[a].slot == t.routes[b].slot && t.routes[a].id() == t.routes[b].id()) == (a == b));
    // One that scales multiplies what the others add up to, and does nothing by itself.
    auto m = one(Type::knob); auto& u = m.scenes[0]; u.add(Type::knob); u.add(Type::knob); { Route r; r.slot = 1; r.output = 0; r.from = .2; r.to = .3; CHECK(!u.hasOthers(u.routes[0])); CHECK(u.add(r)); r.slot = 2; r.from = 0; r.to = 1; r.scales = true; CHECK(u.add(r)); CHECK(u.hasOthers(u.routes[2]) && u.hasOthers(u.routes[0])); }
    { Player p(m); p.in.knobs = { 1, 1, 1 }; CHECK((p.next(), near(double(p.next()[0]), .9))); p.in.knobs[2] = .5f; CHECK((p.next(), near(double(p.next()[0]), .55))); p.in.knobs[2] = 0; CHECK((p.next(), near(double(p.next()[0]), .2))); }
    { auto alone = m; alone.scenes[0].routes.erase(alone.scenes[0].routes.begin(), alone.scenes[0].routes.begin() + 2); CHECK(!alone.scenes[0].hasOthers(alone.scenes[0].routes[0])); Player p(alone); p.in.knobs[2] = 1; p.next(); CHECK(near(double(p.next()[0]), .2)); }
}
static void gates() {
    auto h = one(Type::knob); auto& s = h.scenes[0]; s.gateFade = 0; auto& m = s.modulators[0]; m.gated = true; m.gate.clear(); m.gate.paint(0, ticksPerQuarter);
    { Player p(h); p.in.knobs[0] = 1; for (int i = 0; i < 400; ++i) { const double at = std::fmod(p.in.beats + 1e-9, 4); CHECK(near(double(p.next()[0]), at < 1 ? .8 : .2)); } }
    { Player p(h); p.in.knobs[0] = 1; p.in.playing = false; p.in.beats = 2; CHECK(near(double(p.next()[0]), .8)); } // stopped: lets everything through
    s.gateFade = 100; { Player p(h); p.in.knobs[0] = 1; p.in.beats = .98; p.next(); p.run(.05); const auto half = double(p.next()[0]); CHECK(half > .4 && half < .6); p.run(.1); CHECK(near(double(p.next()[0]), .2)); }
    Hub fresh; auto* added = fresh.scenes[0].add(Type::shape); CHECK(added->gate.all().size() == 1 && added->gate.contains(0) && added->gate.contains(fresh.scenes[0].length - 1));
}
static void scenes() {
    auto h = one(Type::knob); CHECK(h.copyScene(0) == 1 && h.copyScene(0) == 2 && h.copyScene(9) == -1);
    h.scene(1)->routes[0].to = .4; h.scene(2)->routes.clear();
    { Player p(h); p.in.knobs[0] = 1; CHECK(near(double(p.next()[0]), .8)); p.scene = 2; CHECK(near(double(p.next()[0]), .4)); p.scene = 1.5; CHECK(near(double(p.next()[0]), .6)); p.scene = 3; CHECK(near(double(p.next()[0]), .2)); p.scene = 16; CHECK(near(double(p.next()[0]), .2)); p.scene = 0; CHECK(near(double(p.next()[0]), .8)); p.scene = std::nan(""); CHECK(near(double(p.next()[0]), .8)); }
    h.morph = 2; { Player p(h); p.in.knobs[0] = 1; p.next(); p.scene = 2; double last = .8; for (int i = 0; i < 100; ++i) { const double v = double(p.next()[0]); CHECK(v <= last + 1e-6); if (i == 49) CHECK(near(v, .6, .005)); last = v; } CHECK(near(last, .4)); }
    // A clock carries on through a change of scene.
    auto c = one(Type::shape); c.scenes[0].modulators[0].sync = false; c.scenes[0].modulators[0].points = waves()[2].points; c.scenes[0].modulators[0].hz = .5; c.copyScene(0);
    { Player p(c); p.run(1); const double before = p.value(); p.scene = 2; p.next(); CHECK(near(p.value(), before + .005, 1e-6)); }
    CHECK(h.removeScene(1) && !h.scene(1) && h.copyScene(0) == 1 && h.scenes[1].number == 1);
    CHECK(h.nearest(0) == 0 && h.nearest(14) == 2);
    { Hub q; CHECK(!q.removeScene(0)); int made = 1; while (q.copyScene(0) >= 0) ++made; CHECK(made == maxScenes); }
    // Targets go when nothing moves them in any scene.
    auto t = one(Type::knob); t.copyScene(0); t.scenes[0].remove(0); t.tidy(); CHECK(t.targets.size() == 1); t.scenes[1].remove(0); t.tidy(); CHECK(t.targets.empty());
    { Scene s; for (int n = 0; n < maxModulators; ++n) CHECK(s.add(Type::shape)->slot == n); CHECK(!s.add(Type::shape)); s.remove(3); CHECK(s.add(Type::random)->slot == 3 && s.at(3)->type == Type::random && s.modulators[3].slot == 3); }
}
static void threads() { // edits while it plays
    auto h = one(Type::shape); h.copyScene(0);
    Player p(h, 64); std::atomic<bool> done { false };
    std::thread editor([&] { for (int i = 0; i < 20000; ++i) { h.scenes[0].modulators[0].levels.assign(std::size_t(i % 32 + 1), .5); h.scenes[0].modulators[0].steps = i & 1; p.engine.publish(h); } done = true; });
    bool ok = true; while (!done) { p.scene = 1 + std::fmod(p.in.beats, 1); const float v = p.next()[0]; ok = ok && v >= .19f && v <= .81f; }
    editor.join(); CHECK(ok);
}
int main() {
    shapes(); timing(); stepsAndRandom(); fromMidi(); envelopes(); together(); routing(); gates(); scenes(); threads();
    std::printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
