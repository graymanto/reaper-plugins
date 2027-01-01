#include "BandView.h"
using namespace juce;
using namespace theme;

namespace { constexpr float top = -6, bottom = -96, lean = 4.5f; } // dB, and dB for each octave, as in DynEQ

BandView::BandView(SplitterProcessor& p) : processor(p) { setTooltip("Drag a line to move where the sound is split.\nHold Shift for fine control, double-click to reset."); }
float BandView::xOf(double hz) const { const auto r = plot(); return r.getX() + r.getWidth() * float(std::log(hz / 20) / std::log(1000.0)); }
double BandView::freqAt(float x) const { const auto r = plot(); return 20 * std::pow(1000.0, jlimit(0.0, 1.0, double((x - r.getX()) / r.getWidth()))); }
int BandView::splitAt(float x) const {
    const auto s = processor.splitsNow(); int best = -1; float nearest = 11;
    for (int i = 0; i < processor.bandCount() - 1; ++i) if (const float d = std::abs(xOf(s[size_t(i)]) - x); d < nearest) { nearest = d; best = i; }
    return best;
}
void BandView::tick() { spectrum.read(processor.heard, processor.rate()); repaint(); }
void BandView::mouseMove(const MouseEvent& e) { const int n = splitAt(e.position.x); if (n != over) { over = n; repaint(); } setMouseCursor(n >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor); }
void BandView::mouseDown(const MouseEvent& e) { held = splitAt(e.position.x); if (held >= 0) { from = xOf(processor.splitsNow()[size_t(held)]); processor.splits[size_t(held)]->beginChangeGesture(); } }
void BandView::mouseDrag(const MouseEvent& e) {
    if (held < 0 || !e.mouseWasDraggedSinceMouseDown()) return;
    const auto s = processor.splitsNow(); const int last = processor.bandCount() - 2;
    const double low = held ? s[size_t(held - 1)] * bands::closest : bands::lowest, high = held < last ? s[size_t(held + 1)] / bands::closest : bands::highest;
    auto* p = processor.splits[size_t(held)];
    p->setValueNotifyingHost(p->convertTo0to1(float(jlimit(low, high, freqAt(from + float(e.getDistanceFromDragStartX()) * (e.mods.isShiftDown() ? .2f : 1.f))))));
    repaint();
}
void BandView::mouseUp(const MouseEvent&) { if (held >= 0) processor.splits[size_t(held)]->endChangeGesture(); held = -1; repaint(); }
void BandView::mouseDoubleClick(const MouseEvent& e) { if (const int n = splitAt(e.position.x); n >= 0) { RangedAudioParameter* p = processor.splits[size_t(n)]; p->beginChangeGesture(); p->setValueNotifyingHost(p->getDefaultValue()); p->endChangeGesture(); } }

void BandView::paint(Graphics& g) {
    const auto whole = getLocalBounds().toFloat().reduced(.5f); const auto r = plot();
    g.setColour(canvas); g.fillRoundedRectangle(whole, 7);
    g.saveState();
    { Path clip; clip.addRoundedRectangle(whole, 7); g.reduceClipRegion(clip); }
    const int n = processor.bandCount(); const auto s = processor.splitsNow(); const auto heardNow = bands::gains(processor.mix(), n);
    // Lines and their names
    for (double hz : { 50., 100., 200., 500., 1000., 2000., 5000., 10000. }) {
        const float x = xOf(hz); g.setColour(hairline); g.fillRect(x, r.getY(), 1.f, r.getHeight());
        g.setColour(dim); g.setFont(font(11)); g.drawText(hz >= 1000 ? String(int(hz / 1000)) + "k" : String(int(hz)), Rectangle<float>(x - 20, r.getBottom() + 3, 40, 16), Justification::centred);
    }
    g.setColour(border); g.fillRect(whole.getX(), r.getBottom(), whole.getWidth(), 1.f);
    const auto& levels = spectrum.levels();
    for (int b = 0; b < n; ++b) {
        const float left = b ? xOf(s[size_t(b - 1)]) : whole.getX(), right = b < n - 1 ? xOf(s[size_t(b)]) : whole.getRight();
        const bool on = heardNow[size_t(b)] > 0; const auto colour = on ? bandColour(b) : dim;
        g.setColour(colour.withAlpha(on ? .07f : .03f)); g.fillRect(Rectangle<float>::leftTopRightBottom(left, r.getY(), right, r.getBottom()));
        // How the band falls away at its edges
        Path shape; const float floor = r.getBottom(), height = r.getHeight();
        for (int i = 0; i < SoundSpectrum::points; i += 3) { const double hz = SoundSpectrum::freqOf(i), db = 20 * std::log10(jmax(1e-6, bands::share(s, n, b, hz))); const float y = r.getY() + 26 + float(-db / 48) * (height - 26); if (i) shape.lineTo(xOf(hz), jmin(y, floor + 2)); else shape.startNewSubPath(xOf(hz), jmin(y, floor + 2)); }
        g.saveState(); g.reduceClipRegion(r.toNearestInt());
        g.setColour(colour.withAlpha(on ? .55f : .25f)); g.strokePath(shape, PathStrokeType(1.3f));
        // What sounds in it
        Path sound; bool started = false;
        for (int i = 0; i < SoundSpectrum::points; ++i) {
            const double hz = SoundSpectrum::freqOf(i);
            const float db = levels[size_t(i)] + lean * float(std::log2(hz / 1000)) + 20 * std::log10(jmax(1e-6f, float(bands::share(s, n, b, hz))));
            const float y = jlimit(r.getY(), floor + 1, r.getY() + (top - db) / (top - bottom) * height);
            if (!started) { sound.startNewSubPath(xOf(hz), floor + 1); started = true; } sound.lineTo(xOf(hz), y);
        }
        sound.lineTo(r.getRight(), floor + 1); sound.closeSubPath();
        g.setColour(colour.withAlpha(on ? .32f : .1f)); g.fillPath(sound);
        g.restoreState();
        if (right - left > 34) { g.setColour(on ? colour : dim); g.setFont(font(13, true)); g.drawFittedText(SplitterProcessor::bandName(b, n), Rectangle<float>::leftTopRightBottom(left + 4, r.getY() + 6, right - 4, r.getY() + 24).toNearestInt(), Justification::centred, 1, .8f); }
    }
    const int lit = held >= 0 ? held : over;
    for (int i = 0; i < n - 1; ++i) {
        const float x = xOf(s[size_t(i)]); const bool on = i == lit;
        g.setColour(on ? accent : muted); g.fillRect(x - (on ? 1.f : .75f), r.getY(), on ? 2.f : 1.5f, r.getHeight());
        const auto knob = Rectangle<float>(9, 24).withCentre({ x, r.getCentreY() });
        g.setColour(on ? accentDark : control); g.fillRoundedRectangle(knob, 4); g.setColour(on ? accent : muted); g.drawRoundedRectangle(knob, 4, 1.2f);
    }
    for (int i = 0; i < n - 1; ++i) { // names last, over every line. Close ones take turns in height
        const float x = xOf(s[size_t(i)]); const bool on = i == lit, close = i > 0 && x - xOf(s[size_t(i - 1)]) < 74;
        const auto tag = Rectangle<float>(68, 20).withCentre({ jlimit(r.getX() + 38, r.getRight() - 38, x), r.getBottom() - 16 - (close && i % 2 ? 24.f : 0.f) });
        g.setColour(on ? accentDark : control); g.fillRoundedRectangle(tag, 5); g.setColour(on ? accent : border); g.drawRoundedRectangle(tag, 5, 1);
        g.setColour(on ? accent : theme::text); g.setFont(font(12.5f, true)); g.drawText(SplitterProcessor::hertz(s[size_t(i)]), tag, Justification::centred);
    }
    g.restoreState();
    g.setColour(border); g.drawRoundedRectangle(whole, 7, 1);
}

BandStrip::BandStrip(SplitterProcessor& p, int n) : processor(p), band(n), level(*p.band[size_t(n)].level, "Level", "How loud this band is after its effects") { addAndMakeVisible(level); }
void BandStrip::resized() { level.setBounds(12, getHeight() - 38, getWidth() - 24, 28); }
void BandStrip::mouseDown(const MouseEvent& e) {
    const int n = buttonAt(e.getPosition());
    if (n < 0) return;
    auto* p = n ? processor.band[size_t(band)].solo : processor.band[size_t(band)].mute;
    p->beginChangeGesture(); *p = !p->get(); p->endChangeGesture(); repaint();
}
void BandStrip::paint(Graphics& g) {
    const int n = processor.bandCount(); const auto s = processor.splitsNow(); const bool on = bands::gains(processor.mix(), n)[size_t(band)] > 0;
    const auto r = getLocalBounds().toFloat().reduced(.5f);
    g.setColour(panel); g.fillRoundedRectangle(r, 7); g.setColour(border); g.drawRoundedRectangle(r, 7, 1);
    g.setColour(on ? bandColour(band) : dim); g.fillRoundedRectangle(12, 11, 3.5f, 32, 1.7f);
    g.setColour(on ? theme::text : dim); g.setFont(font(15, true)); g.drawFittedText(SplitterProcessor::bandName(band, n), 23, 8, getWidth() - 90, 20, Justification::centredLeft, 1, .8f);
    const auto words = band == 0 ? "Below " + SplitterProcessor::hertz(s[0]) : band == n - 1 ? "Above " + SplitterProcessor::hertz(s[size_t(n - 2)]) : SplitterProcessor::hertz(s[size_t(band - 1)]) + " to " + SplitterProcessor::hertz(s[size_t(band)]);
    g.setColour(muted); g.setFont(font(12)); g.drawFittedText(words, 23, 28, getWidth() - 34, 18, Justification::centredLeft, 1, .8f);
    drawPill(g, button(0), "M", processor.band[size_t(band)].mute->get(), mute, muteDark, over == 0); drawPill(g, button(1), "S", processor.band[size_t(band)].solo->get(), solo, soloDark, over == 1);
}
