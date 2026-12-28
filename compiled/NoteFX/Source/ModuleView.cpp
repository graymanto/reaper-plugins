#include "ModuleView.h"
#include "../../Shared/Theme.h"
using namespace juce;
using namespace theme;

namespace {
constexpr int reach = 24;
String signedText(int v) { return (v > 0 ? "+" : "") + String(v); }
// A step along the scale as a musician names it: two steps up is a third.
String interval(int steps) {
    const int n = std::abs(steps) + 1;
    return n == 8 ? "octave" : String(n) + (n % 10 == 2 && n != 12 ? "nd" : n % 10 == 3 && n != 13 ? "rd" : n % 10 == 1 && n != 11 ? "st" : "th");
}
}

void ModuleView::show(Module m) {
    module = m; hover = held = -1; shown.clear();
    setTooltip(m == chance ? "Click a bar to play or skip it" : m == chord ? "Drag to choose a note, double-click to remove it" : "");
    repaint();
}
int ModuleView::columns() const { return module == chance ? notes.bars->get() : module == chord ? notes::maxVoices : 0; }
Rectangle<float> ModuleView::column(int i) const {
    const float w = float(getWidth() + 8) / float(jmax(1, columns()));
    return { float(i) * w, 0, w - 8, float(getHeight()) };
}
int ModuleView::columnAt(int x) const { return columns() == 0 ? -1 : jlimit(0, columns() - 1, x * columns() / jmax(1, getWidth())); }
void ModuleView::setHover(int h) { if (h != hover) { hover = h; repaint(); } }

void ModuleView::tick() {
    std::vector<int> now { module == chance && notes.chance->get() ? notes.bar() : -1, int(notes.barsOn()) };
    for (auto* p : notes.all()) now.push_back(int(std::lround(p->convertFrom0to1(p->getValue()))));
    if (now != shown) { shown = std::move(now); repaint(); }
}

void ModuleView::mouseDown(const MouseEvent& e) {
    const int c = columnAt(e.x);
    if (c < 0 || e.mods.isPopupMenu()) return;
    if (module == chance) { if (notes.bars->get() > 1) { notes.setBarsOn(notes.barsOn() ^ 1u << c); notes.finishEdit(); tick(); } return; }
    held = c;
    notes.voices[size_t(c)]->beginChangeGesture();
}
void ModuleView::mouseDrag(const MouseEvent& e) { if (held >= 0 && e.mouseWasDraggedSinceMouseDown()) drag(e.y); }
void ModuleView::drag(int y) {
    const auto r = getLocalBounds().toFloat().withTrimmedTop(44).withTrimmedBottom(8);
    auto* v = notes.voices[size_t(held)];
    const int next = jlimit(-reach, reach, roundToInt((r.getCentreY() - float(y)) / r.getHeight() * 2 * reach));
    if (next != v->get()) { *v = next; tick(); }
}
void ModuleView::mouseUp(const MouseEvent&) { if (held >= 0) notes.voices[size_t(std::exchange(held, -1))]->endChangeGesture(); }
void ModuleView::mouseDoubleClick(const MouseEvent& e) {
    if (module != chord) return;
    auto* v = notes.voices[size_t(columnAt(e.x))];
    if (held >= 0) { *v = 0; tick(); return; } // inside the second click's own gesture
    v->beginChangeGesture(); *v = 0; v->endChangeGesture(); tick();
}

void ModuleView::paint(Graphics& g) { if (module == chance) paintChance(g); else if (module == chord) paintChord(g); else paintNotes(g); }

void ModuleView::paintChance(Graphics& g) const {
    const int count = notes.bars->get(), odds = notes.odds->get(), now = notes.chance->get() ? notes.bar() : -1;
    for (int i = 0; i < count; ++i) {
        const auto r = column(i);
        const bool on = count == 1 || (notes.barsOn() >> i & 1) != 0;
        g.setColour(i == now ? raised : i == hover && count > 1 ? control : canvas); g.fillRoundedRectangle(r, 5);
        const float top = r.getBottom() - 4 - (r.getHeight() - 48) * float(on ? odds : 0) * .01f;
        if (on && odds > 0) { const auto fill = r.withTop(top); g.setColour(accentDark.brighter(i == now ? .3f : .1f)); g.fillRoundedRectangle(fill, 4); g.setColour(accent); g.fillRect(fill.withHeight(2.5f)); }
        g.setColour(on ? text : dim); g.setFont(font(14, true));
        g.drawText(count == 1 ? "Every bar" : "Bar " + String(i + 1), r.withHeight(24).translated(0, 6), Justification::centred);
        g.setColour(on ? muted : dim); g.setFont(font(12.5f)); g.drawText(on ? String(odds) + "%" : "Off", r.withHeight(18).translated(0, 26), Justification::centred);
    }
}

void ModuleView::paintChord(Graphics& g) const {
    const bool steps = notes.chordSteps->getIndex() == 0;
    const auto area = getLocalBounds().toFloat().withTrimmedTop(44).withTrimmedBottom(8);
    for (int i = 0; i < notes::maxVoices; ++i) {
        const auto r = column(i);
        const int v = notes.voices[size_t(i)]->get();
        g.setColour(i == hover || i == held ? control : canvas); g.fillRoundedRectangle(r, 5);
        g.setColour(border); g.fillRect(r.getX(), area.getCentreY(), r.getWidth(), 1.f);
        g.setColour(v ? text : dim); g.setFont(font(14, true)); g.drawText(v ? signedText(v) : "No note", r.withHeight(20).translated(0, 6), Justification::centred);
        if (v == 0) continue;
        g.setColour(muted); g.setFont(font(12.5f)); g.drawText(steps ? interval(v) + (v < 0 ? " below" : "") : std::abs(v) == 1 ? "semitone" : "semitones", r.withHeight(16).translated(0, 24), Justification::centred);
        const float y = area.getCentreY() - float(v) / float(reach) * area.getHeight() / 2;
        g.setColour(accentDark.brighter(.1f)); g.fillRect(Rectangle<float>::leftTopRightBottom(r.getX(), jmin(y, area.getCentreY()), r.getRight(), jmax(y, area.getCentreY())));
        g.setColour(accent); g.fillRect(r.getX(), y - 1.25f, r.getWidth(), 2.5f);
    }
}

// Strum and echo: what a chord or a note turns into, drawn as in a piano roll.
void ModuleView::paintNotes(Graphics& g) const {
    const auto r = getLocalBounds().toFloat();
    g.setColour(canvas); g.fillRoundedRectangle(r, 5);
    const auto inner = r.reduced(18, 16);
    const auto note = [&](Rectangle<float> n, float level, bool first) {
        g.setColour((first ? accent : accentDark.brighter(.15f)).withMultipliedAlpha(jlimit(.18f, 1.f, level))); g.fillRoundedRectangle(n, 3);
        g.setColour(accent.withAlpha(jlimit(.3f, 1.f, level))); g.drawRoundedRectangle(n.reduced(.5f), 3, 1);
    };
    if (module == strum) {
        constexpr int count = 5;
        const float gap = float(notes.gap->get()), wide = inner.getWidth(), scaleX = wide / 1000; // a second across
        for (int x = 0; x <= 10; ++x) { g.setColour(border.withAlpha(x % 5 ? .35f : .8f)); g.fillRect(inner.getX() + float(x) * wide / 10, inner.getY(), 1.f, inner.getHeight()); }
        if (notes.arp->get() && notes.order->getIndex() != int(notes::Order::chord)) { // one note at a time
            g.setColour(solo); g.setFont(font(15, true)); g.drawText("The arpeggio leaves nothing to strum", r.withTrimmedBottom(26), Justification::centred);
            g.setColour(muted); g.setFont(font(13)); g.drawText("It plays one note at a time. Switch it off, or set its order to Chord.", r.withTrimmedTop(26), Justification::centred);
            return;
        }
        const bool down = notes.way->getIndex() == 1;
        const float h = inner.getHeight() / float(count);
        for (int i = 0; i < count; ++i) {
            const int place = down ? count - 1 - i : i;
            const float x = inner.getX() + float(place) * gap * scaleX;
            note({ x, inner.getBottom() - float(i + 1) * h + 3, inner.getRight() - x, h - 6 }, 1 - float(notes.fade->get()) * .01f * float(place) / (count - 1), false);
        }
        return;
    }
    const int count = notes.echoes->get(), shift = notes.echoShift->get();
    const float w = inner.getWidth() / float(count + 1), rows = float(jmax(6, std::abs(shift) * count + 1));
    const float h = jlimit(5.f, 26.f, inner.getHeight() / rows), travel = inner.getHeight() - h;
    float level = 1;
    for (int i = 0; i <= count; ++i) {
        g.setColour(border.withAlpha(.6f)); g.fillRect(inner.getX() + float(i) * w, inner.getY(), 1.f, inner.getHeight());
        const float along = shift == 0 ? .5f : float(i) / float(count) * jmin(1.f, float(std::abs(shift) * count) / 12.f);
        const float y = shift == 0 ? inner.getCentreY() - h / 2 : shift > 0 ? inner.getBottom() - h - along * travel : inner.getY() + along * travel;
        note({ inner.getX() + float(i) * w, y, w * .62f, h }, level, i == 0);
        level *= float(notes.keep->get()) * .01f;
    }
}
