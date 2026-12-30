#include "Graph.h"
using namespace juce;
using namespace theme;

// ---- Spectrum ----

void Spectrum::read(const Tap& tap, double rate) {
    const int now = tap.written();
    still = now == last ? still + 1 : 0; last = now;
    alive = still < 5;
    if (!alive) { for (auto& v : shown) v = jmax(-120.f, v - 3.f); return; }
    if (still > 0) return;
    tap.latest(work.data(), window);
    static const auto shape = [] { std::vector<float> w(static_cast<size_t>(window)); for (int i = 0; i < window; ++i) w[size_t(i)] = .5f - .5f * std::cos(MathConstants<float>::twoPi * float(i) / float(window)); return w; }();
    FloatVectorOperations::multiply(work.data(), shape.data(), window);
    FloatVectorOperations::clear(work.data() + window, window);
    fft.performFrequencyOnlyForwardTransform(work.data(), true);
    const float scale = 4.f / float(window); // so a full sine reads 1
    for (size_t i = 0; i < power.size(); ++i) { const float v = work[i] * scale; power[i] = v * v; }
    const double perBin = rate / window;
    for (int n = 0; n < points; ++n) {
        const double from = freqOf(n - .5) / perBin, to = freqOf(n + .5) / perBin;
        float p = 0;
        if (to - from < 1) { // between two bins
            const double at = freqOf(n) / perBin; const int b = int(at);
            if (b + 1 < int(power.size())) p = power[size_t(b)] + (power[size_t(b + 1)] - power[size_t(b)]) * float(at - b);
        } else for (int b = int(std::ceil(from)); b <= int(to) && b < int(power.size()); ++b) p = jmax(p, power[size_t(b)]);
        rough[size_t(n)] = p;
    }
    for (int n = 0; n < points; ++n) { // about a sixth of an octave wide
        float sum = 0, share = 0;
        for (int i = jmax(0, n - 3); i <= jmin(points - 1, n + 3); ++i) { const float w = float(4 - std::abs(i - n)); sum += rough[size_t(i)] * w; share += w; }
        const float db = 10 * std::log10(sum / share + 1e-12f);
        auto& s = shown[size_t(n)]; s = db > s ? s + (db - s) * .5f : jmax(db, s - .9f);
    }
}
void Spectrum::frame(eq::Room::Frame& to, double rate, double q) const {
    const double perBin = rate / window;
    for (int n = 0; n < eq::Room::points; ++n) {
        const double hz = eq::Room::freqOf(n); double sum = 0;
        for (int b = jmax(1, int(hz / 6 / perBin)); b < jmin(int(power.size()), int(hz * 6 / perBin) + 2); ++b) {
            const double x = b * perBin / hz, side = q * (x - 1 / x); sum += double(power[size_t(b)]) / (1 + side * side); // a band-pass
        }
        to[size_t(n)] = alive ? 10 * std::log10(sum / 1.5 + 1e-12) : -120;
    }
}

// ---- Graph ----

namespace {
String freqText(double hz) { return hz >= 1000 ? String(hz / 1000, 2) + " kHz" : (hz < 100 ? String(hz, 1) : String(roundToInt(hz))) + " Hz"; }
String gainText(double db) { return (db > .04 ? "+" : "") + String(std::abs(db) < .05 ? 0.0 : db, 1) + " dB"; }
Colour colourOf(int n) { return lanes[size_t(n) % std::size(lanes)]; }
constexpr float top = -6, bottom = -96, lean = 4.5f; // the spectrum's own scale: dB, and dB per octave
}
Graph::Graph(DynEqProcessor& p) : processor(p) { peaks.fill(-120); }
float Graph::xOf(double hz) const { const auto r = plot(); return r.getX() + r.getWidth() * float(std::log(hz / eq::lowest) / std::log(eq::highest / eq::lowest)); }
double Graph::freqAt(float x) const { const auto r = plot(); return eq::lowest * std::pow(eq::highest / eq::lowest, jlimit(0.0, 1.0, double((x - r.getX()) / r.getWidth()))); }
float Graph::yOf(double db) const { const auto r = plot(); return r.getCentreY() - float(db / processor.spread) * r.getHeight() * .46f; }
double Graph::gainAt(float y) const { const auto r = plot(); return (r.getCentreY() - y) / (r.getHeight() * .46f) * float(processor.spread); }

Point<float> Graph::spotOf(int n) const { const auto b = processor.band(n); const auto r = plot(); return { xOf(b.freq), jlimit(r.getY() + 10, r.getBottom() - 10, yOf(b.cuts() ? 0 : b.gain)) }; }
Point<float> Graph::rangeSpotOf(int n) const {
    const auto b = processor.band(n); const auto r = plot(); const auto main = spotOf(n);
    if (b.range == 0) return main.translated(0, main.y > r.getBottom() - 50 ? -26.f : 26.f); // a stub to pull on
    return { main.x, jlimit(r.getY() + 7, r.getBottom() - 7, yOf(b.gain + b.range)) };
}
Graph::Hit Graph::hitAt(Point<float> p) const {
    Hit best; float nearest = 15;
    for (int pass = 0; pass < 2; ++pass) for (int n = 0; n < eq::maxBands; ++n) {
        if (!processor.bands[size_t(n)].used() || (n == processor.selected) != (pass == 0)) continue; // the selected one first
        const auto b = processor.band(n);
        if (const float d = spotOf(n).getDistanceFrom(p); d < nearest) { nearest = d; best = { n, Part::main }; }
        if (!b.cuts() && b.on && (b.range != 0 || n == processor.selected)) if (const float d = rangeSpotOf(n).getDistanceFrom(p); d < jmin(nearest, 12.f)) { nearest = d; best = { n, Part::range }; }
    }
    return best;
}
float Graph::fitting(int n) const { return peaks[size_t(n)] < -75 ? processor.bands[size_t(n)].threshold->get() : jlimit(-80.f, 0.f, std::round(peaks[size_t(n)] - 8)); }
void Graph::say(const String& words, bool bad) { message = words; messageBad = bad; messageUntil = Time::getMillisecondCounter() + 6000; repaint(); }

void Graph::tick() {
    before.read(processor.before, processor.rate()); after.read(processor.after, processor.rate()); other.read(processor.other, processor.rate());
    for (int n = 0; n < eq::maxBands; ++n) peaks[size_t(n)] = jmax(processor.level(n), peaks[size_t(n)] - .05f);
    if (message.isNotEmpty() && Time::getMillisecondCounter() > messageUntil) message.clear();
    repaint();
}

void Graph::mouseMove(const MouseEvent& e) {
    const auto now = hitAt(e.position);
    if (now != over) { over = now; repaint(); }
    setMouseCursor(over.part == Part::range ? MouseCursor::UpDownResizeCursor : over.band >= 0 || spreadButton().contains(e.getPosition()) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}
void Graph::mouseDown(const MouseEvent& e) {
    held = {};
    if (spreadButton().contains(e.getPosition())) { processor.spread = processor.spread == 6 ? 12 : processor.spread == 12 ? 24 : 6; repaint(); return; }
    const auto hit = hitAt(e.position);
    if (hit.band < 0) return;
    processor.selected = hit.band; if (onSelect) onSelect();
    if (e.mods.isPopupMenu()) { showMenu(hit.band); return; }
    held = over = hit; start = processor.band(hit.band); slow = {}; lastAt = e.position;
}
void Graph::mouseDrag(const MouseEvent& e) {
    if (held.band < 0 || !e.mouseWasDraggedSinceMouseDown()) return;
    auto& p = processor.bands[size_t(held.band)];
    if (gestures.empty()) {
        if (held.part == Part::range) { gestures = { p.range }; if (start.range == 0 && !start.below) DynEqProcessor::put(p.threshold, fitting(held.band)); }
        else { gestures = { p.freq }; if (!start.cuts()) gestures.push_back(p.gain); }
        for (auto* g : gestures) g->beginChangeGesture();
    }
    slow += (e.position - lastAt) * (e.mods.isShiftDown() ? .2f : 1.f); lastAt = e.position;
    const auto set = [](AudioParameterFloat* to, double v) { to->setValueNotifyingHost(to->convertTo0to1(to->getNormalisableRange().snapToLegalValue(float(v)))); };
    if (held.part == Part::range) {
        double v = start.range + gainAt(slow.y) - gainAt(0);
        set(p.range, std::abs(v) < processor.spread * .03 ? 0 : v);
    } else {
        set(p.freq, freqAt(xOf(start.freq) + slow.x));
        if (!start.cuts()) { const double v = start.gain + gainAt(slow.y) - gainAt(0); set(p.gain, std::abs(v) < processor.spread * .012 ? 0 : v); }
    }
    repaint();
}
void Graph::mouseUp(const MouseEvent&) { for (auto* g : gestures) g->endChangeGesture(); gestures.clear(); held = {}; repaint(); }
void Graph::mouseDoubleClick(const MouseEvent& e) {
    if (spreadButton().contains(e.getPosition())) return;
    if (const auto hit = hitAt(e.position); hit.band >= 0) {
        auto* state = processor.bands[size_t(hit.band)].state;
        DynEqProcessor::put(state, state->getIndex() == 2 ? 1 : 2);
    } else if (processor.freeBand() < 0) say("All eight bands are in use", true);
    else {
        eq::Band b; b.on = true; b.freq = freqAt(e.position.x);
        b.type = b.freq < 35 ? eq::Type::lowCut : b.freq > 15000 ? eq::Type::highCut : eq::Type::bell; // at the edges, a cut is likelier
        if (!b.cuts()) b.gain = jlimit(-24.0, 24.0, std::round(gainAt(e.position.y) * 10) / 10);
        processor.edit("Add band", [&] { processor.add(b); });
        if (onSelect) onSelect();
    }
    repaint();
}
void Graph::mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) {
    auto hit = hitAt(e.position); if (hit.band < 0) hit.band = processor.selected;
    if (hit.band < 0 || !processor.bands[size_t(hit.band)].used() || w.deltaY == 0) return;
    auto& p = processor.bands[size_t(hit.band)];
    if (processor.band(hit.band).cuts()) { if (!w.isInertial && std::abs(w.deltaY) > .08f) DynEqProcessor::put(p.slope, float(jlimit(0, 2, p.slope->getIndex() + (w.deltaY > 0 ? 1 : -1)))); }
    else DynEqProcessor::put(p.q, p.q->get() * std::exp(w.deltaY * (e.mods.isShiftDown() ? .3f : 1.2f)));
    repaint();
}
void Graph::showMenu(int n) {
    PopupMenu m; const SafePointer<Graph> safe(this);
    auto& p = processor.bands[size_t(n)];
    const auto item = [&](const String& words, bool ticked, std::function<void()> act, bool enabled = true) { m.addItem(words, enabled, ticked, [safe, run = std::move(act)] { if (safe) { run(); if (safe->onSelect) safe->onSelect(); } }); };
    for (int t = 0; t < p.type->choices.size(); ++t) item(p.type->choices[t], p.type->getIndex() == t, [&p, t] { DynEqProcessor::put(p.type, float(t)); });
    m.addSeparator();
    item("On", p.isOn(), [&p] { DynEqProcessor::put(p.state, p.isOn() ? 1 : 2); });
    item("Set gain to 0", false, [&p] { DynEqProcessor::put(p.gain, 0); }, p.gain->get() != 0);
    item("Stop moving with sound", false, [&p] { DynEqProcessor::put(p.range, 0); }, p.range->get() != 0);
    item("Copy to a new band", false, [this, n] { auto b = processor.band(n); b.freq = jmin(eq::highest, b.freq * 1.5); processor.edit("Copy band", [&] { processor.add(b); }); }, processor.freeBand() >= 0);
    PopupMenu groups;
    for (int g = 0; g <= 16; ++g) groups.addItem(g == 0 ? String("None") : "Group " + String(g), true, p.group->get() == g, [safe, &p, g] { if (safe) DynEqProcessor::put(p.group, float(g)); });
    m.addSubMenu("Share frequency and Q", groups);
    m.addSeparator();
    item("Remove", false, [this, n] { processor.remove(n); });
    m.setLookAndFeel(&getLookAndFeel());
    m.showMenuAsync(PopupMenu::Options().withMousePosition());
}

Path Graph::curve(const std::function<double(double)>& f) const {
    Path p; const auto r = plot(); bool first = true;
    for (float x = r.getX(); x <= r.getRight(); x += 2) { const float y = jlimit(r.getY() - 60, r.getBottom() + 60, yOf(f(freqAt(x)))); if (std::exchange(first, false)) p.startNewSubPath(x, y); else p.lineTo(x, y); }
    return p;
}
void Graph::drawSpectrum(Graphics& g, const Spectrum& s, Colour c, float fill, float line) const {
    Path p; const auto r = plot(); bool any = false;
    for (int n = 0; n < Spectrum::points; ++n) {
        const float db = s.levels()[size_t(n)] + lean * float(std::log2(Spectrum::freqOf(n) / 1000));
        const float y = jmap(jlimit(bottom, 0.f, db), bottom, top, r.getBottom(), r.getY() + r.getHeight() * .08f), x = r.getX() + r.getWidth() * float(n) / float(Spectrum::points - 1);
        any = any || db > bottom;
        if (n == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
    }
    if (!any) return;
    if (line > 0) { g.setColour(c.withAlpha(line)); g.strokePath(p, PathStrokeType(1.1f)); }
    if (fill > 0) { p.lineTo(r.getBottomRight()); p.lineTo(r.getBottomLeft()); p.closeSubPath(); g.setGradientFill(ColourGradient(c.withAlpha(fill), 0, r.getY(), c.withAlpha(fill * .35f), 0, r.getBottom(), false)); g.fillPath(p); }
}

void Graph::paint(Graphics& g) {
    const auto whole = getLocalBounds().toFloat().reduced(.5f); const auto r = plot();
    g.setColour(canvas); g.fillRoundedRectangle(whole, 6);
    g.saveState();
    { Path clip; clip.addRoundedRectangle(whole, 6); g.reduceClipRegion(clip); }
    // The grid
    for (int decade = 10; decade <= 10000; decade *= 10) for (int m = 1; m < 10; ++m) {
        const int hz = decade * m; if (hz < 20 || hz > 20000) continue;
        const float x = xOf(hz); g.setColour(hairline.withAlpha(m == 1 ? 1.f : .55f)); g.fillRect(x, r.getY(), 1.f, r.getHeight());
        if (m == 1 || m == 2 || m == 5) { g.setColour(dim); g.setFont(font(11.5f)); g.drawText(hz >= 1000 ? String(hz / 1000) + "k" : String(hz), Rectangle<float>(x - 20, r.getBottom() + 2, 40, 16).constrainedWithin(getLocalBounds().toFloat().reduced(5, 0)), Justification::centred); }
    }
    const int every = processor.spread / 2;
    for (int db = -processor.spread; db <= processor.spread; db += every) {
        const float y = yOf(db); g.setColour(db == 0 ? border : hairline); g.fillRect(r.getX(), y, r.getWidth(), 1.f);
        if (db != 0) { g.setColour(dim); g.setFont(font(11.5f)); g.drawText((db > 0 ? "+" : "") + String(db), Rectangle<float>(6, y - 15, 30, 14), Justification::centredLeft); }
    }
    // What is sounding
    drawSpectrum(g, before, dim, .18f, 0); drawSpectrum(g, after, theme::text, 0, .32f);
    const bool on = processor.on->get();
    const int chosen = processor.selected;
    if (processor.otherInput.load() >= 0) drawSpectrum(g, other, solo, .05f, .55f);

    // The bands
    std::array<eq::Band, eq::maxBands> all; std::array<double, eq::maxBands> moved {};
    for (int n = 0; n < eq::maxBands; ++n) { all[size_t(n)] = processor.band(n); moved[size_t(n)] = processor.moved(n); }
    const double rate = processor.rate();
    const float zero = yOf(0);
    for (int n = 0; n < eq::maxBands; ++n) {
        const auto& b = all[size_t(n)];
        if (!b.on || !on) continue;
        const bool main = n == chosen;
        auto p = curve([&](double hz) { return eq::responseAt(b, hz, rate, moved[size_t(n)]); });
        p.lineTo(r.getRight(), zero); p.lineTo(r.getX(), zero); p.closeSubPath();
        g.setColour(colourOf(n).withAlpha(main ? .20f : .08f)); g.fillPath(p);
        if (main && b.moves()) { // where it can go
            g.setColour(colourOf(n).withAlpha(.6f)); Path dashed; const float dash[] { 4, 4 };
            PathStrokeType(1.2f).createDashedStroke(dashed, curve([&](double hz) { return eq::responseAt(b, hz, rate, b.range); }), dash, 2); g.fillPath(dashed);
        }
    }
    const auto total = [&](bool live) { return [&, live](double hz) { double sum = 0; for (size_t n = 0; n < all.size(); ++n) if (all[n].on) sum += eq::responseAt(all[n], hz, rate, live ? moved[n] : 0); return sum; }; };
    const bool moving = std::any_of(moved.begin(), moved.end(), [](double m) { return std::abs(m) > .05; });
    if (moving) { g.setColour(muted.withAlpha(.45f)); g.strokePath(curve(total(false)), PathStrokeType(1.2f)); }
    g.setColour(on ? accent : dim); g.strokePath(curve(total(true)), PathStrokeType(2.2f, PathStrokeType::curved));

    // The handles
    for (int pass = 0; pass < 2; ++pass) for (int n = 0; n < eq::maxBands; ++n) {
        const bool main = n == chosen;
        if (!processor.bands[size_t(n)].used() || main != (pass == 1)) continue;
        const auto& b = all[size_t(n)]; const auto at = spotOf(n); const auto c = b.on && on ? colourOf(n) : dim;
        const bool hot = over.band == n || held.band == n;
        if (!b.cuts() && b.on && (b.range != 0 || main)) {
            const auto end = rangeSpotOf(n); const float way = end.y > at.y ? 1.f : -1.f;
            const bool ring = hot && (over.part == Part::range || held.part == Part::range);
            g.setColour(c.withAlpha(b.range == 0 ? .5f : .8f));
            if (std::abs(end.y - at.y) > 12) g.drawLine(at.x, at.y + way * 10, end.x, end.y - way * 5, 1.5f);
            const float size = ring ? 12 : b.range == 0 ? 8 : 10;
            g.setColour(canvas); g.fillEllipse(Rectangle<float>(size, size).withCentre(end)); g.setColour(c.withAlpha(b.range == 0 && !ring ? .65f : 1.f)); g.drawEllipse(Rectangle<float>(size, size).withCentre(end), 1.8f);
            if (std::abs(moved[size_t(n)]) > .05) { g.setColour(theme::text); g.fillEllipse(Rectangle<float>(6, 6).withCentre({ at.x, jlimit(r.getY() + 5, r.getBottom() - 5, yOf(b.gain + moved[size_t(n)])) })); }
        }
        const float size = main ? 22 : hot ? 21 : 19; const auto dot = Rectangle<float>(size, size).withCentre(at);
        if (main) { g.setColour(c.withAlpha(.25f)); g.fillEllipse(dot.expanded(4)); }
        g.setColour(main ? c : canvas.interpolatedWith(c, .35f)); g.fillEllipse(dot); g.setColour(c); g.drawEllipse(dot.reduced(.6f), 1.4f);
        g.setColour(main ? canvas : theme::text); g.setFont(font(12.5f, true)); g.drawText(String(n + 1), dot, Justification::centred);
        if (b.on && b.source > 0) { g.setColour(solo); g.fillEllipse(dot.getRight() - 5, dot.getY() - 1, 6, 6); } // it hears another track
    }
    // The numbers of the one in hand
    if (const auto hit = held.band >= 0 ? held : over; hit.band >= 0 && processor.bands[size_t(hit.band)].used()) {
        const auto& b = all[size_t(hit.band)];
        const auto words = hit.part == Part::range ? (b.range == 0 ? String("Drag to move it with sound") : "Moves " + gainText(b.range)) : freqText(b.freq) + (b.cuts() ? String() : "   " + gainText(b.gain));
        const float w = GlyphArrangement::getStringWidth(font(12.5f, true), words) + 18; const auto at = hit.part == Part::range ? rangeSpotOf(hit.band) : spotOf(hit.band);
        auto tag = Rectangle<float>(w, 22).withCentre({ at.x, at.y - 27 }); if (tag.getY() < 4 || hit.part == Part::range) tag.setCentre(at.x + w / 2 + 16, at.y); if (tag.getRight() > float(getWidth()) - 4) tag.setCentre(at.x - w / 2 - 16, at.y);
        g.setColour(control); g.fillRoundedRectangle(tag, 4); g.setColour(border); g.drawRoundedRectangle(tag.reduced(.5f), 4, 1); g.setColour(theme::text); g.setFont(font(12.5f, true)); g.drawText(words, tag, Justification::centred);
    }
    if (std::none_of(processor.bands.begin(), processor.bands.end(), [](const auto& b) { return b.used(); }) && strip.isEmpty()) {
        g.setColour(theme::text); g.setFont(font(16, true)); g.drawText("Double-click to add a band", r.withHeight(r.getHeight() * .42f), Justification::centredBottom);
        g.setColour(muted); g.setFont(font(13.5f)); g.drawText("Drag it for frequency and gain, and pull its small ring to let sound move it.", r.withTrimmedTop(r.getHeight() * .54f), Justification::centredTop);
        g.setColour(dim); g.drawText("Scroll for its width, and right-click for more.", r.withTrimmedTop(r.getHeight() * .54f + 22), Justification::centredTop);
    }
    drawPill(g, spreadButton(), String(CharPointer_UTF8("\xc2\xb1")) + String(processor.spread) + " dB", false, accent, accentDark, false);
    // What is going on
    if (strip.isNotEmpty() || message.isNotEmpty()) {
        const auto& words = strip.isNotEmpty() ? strip : message;
        const auto box = Rectangle<float>(jmin(float(getWidth()) - 160, GlyphArrangement::getStringWidth(font(13.5f, true), words) + 36), 34).withCentre({ float(getWidth()) / 2, 30 });
        g.setColour(control); g.fillRoundedRectangle(box, 6);
        if (strip.isNotEmpty() && stripDone >= 0) { g.setColour(accent); g.fillRect(box.reduced(8, 0).withTop(box.getBottom() - 5).withHeight(2).withWidth((box.getWidth() - 16) * float(stripDone))); }
        g.setColour(strip.isEmpty() && messageBad ? warning.withAlpha(.6f) : border); g.drawRoundedRectangle(box.reduced(.5f), 6, 1);
        g.setColour(strip.isEmpty() && messageBad ? warning : theme::text); g.setFont(font(13.5f, true)); g.drawText(words, box, Justification::centred);
    }
    g.restoreState();
    g.setColour(border); g.drawRoundedRectangle(whole, 6, 1);
}
