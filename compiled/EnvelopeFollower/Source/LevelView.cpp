#include "LevelView.h"
using namespace juce;

LevelView::LevelView(EnvelopeProcessor& p) : processor(p) {
    setOpaque(false);
    addAndMakeVisible(fit);
    fit.setTooltip("Sets the floor and ceiling to suit what you just heard");
    fit.onClick = [this] { processor.fitRange(); repaint(); };
}
void LevelView::resized() { fit.setBounds(getWidth() - 53, getHeight() - 34, 44, 24); }

void LevelView::paint(Graphics& g) {
    const auto all = getLocalBounds().toFloat();
    g.setColour(theme::canvas); g.fillRoundedRectangle(all, 6);
    const auto r = plot();
    const float floor = processor.floor->get(), ceiling = jmax(floor + float(env::leastRange), processor.ceiling->get());
    const float low = yOf(floor), high = yOf(ceiling);
    g.setColour(theme::accent.withAlpha(.05f)); g.fillRect(Rectangle<float>::leftTopRightBottom(r.getX(), high, r.getRight(), low));
    g.setFont(theme::font(11));
    for (int db = 0; db >= int(lowest); db -= 12) {
        g.setColour(theme::hairline); g.fillRect(r.getX(), yOf(float(db)), r.getWidth(), 1.f);
        g.setColour(theme::dim); g.drawText(String(db), 0, roundToInt(yOf(float(db))) - 7, 32, 14, Justification::centredRight);
    }

    // Newest on the right. Each point is the loudest of the columns it stands for.
    constexpr int span = 6 * EnvelopeProcessor::columnsPerSecond;
    const int end = processor.written(), points = jmax(2, jmin(span, int(r.getWidth())));
    Path body, line;
    bool lit = false;
    for (int i = 0; i < points; ++i) {
        const int from = end - span + int(int64(i) * span / points), to = jmax(from + 1, end - span + int(int64(i + 1) * span / points));
        float peak = float(env::silence), level = float(env::silence);
        for (int n = jmax(0, from); n < to; ++n) { const auto c = processor.column(n); peak = jmax(peak, c.peak); level = jmax(level, c.level); }
        const float x = r.getX() + r.getWidth() * float(i) / float(points - 1), y = yOf(level);
        if (i == 0) { body.startNewSubPath(x, r.getBottom()); line.startNewSubPath(x, y); }
        body.lineTo(x, yOf(peak)); line.lineTo(x, y);
        lit = lit || level > lowest;
    }
    body.lineTo(r.getRight(), r.getBottom()); body.closeSubPath();
    g.setColour(theme::raised); g.fillPath(body);
    if (lit) {
        g.saveState(); g.reduceClipRegion(r.expanded(0, 2).toNearestInt());
        g.setColour(theme::accent.withAlpha(processor.on->get() ? 1.f : .35f)); g.strokePath(line, PathStrokeType(2, PathStrokeType::curved));
        g.restoreState();
    } else {
        g.setColour(theme::dim); g.setFont(theme::font(13));
        g.drawText(processor.input->getIndex() == 1 ? "Nothing is coming in on the sidechain" : "Play the track to see its level", r, Justification::centred);
    }

    const auto handle = [&](AudioParameterFloat* p, float db, const String& name, bool above) {
        const bool over = hover == p || dragging == p;
        const float y = yOf(db);
        g.setColour(theme::solo.withAlpha(over ? 1.f : .75f)); g.fillRect(r.getX(), y - (over ? 1.f : .5f), r.getWidth(), over ? 2.f : 1.f);
        const auto text = name + "  " + String(db, 1) + " dB";
        g.setFont(theme::font(11.5f, true));
        auto tag = Rectangle<float>(GlyphArrangement::getStringWidth(g.getCurrentFont(), text) + 12, 17).withX(r.getX() + 8).withY(above ? y - 19 : y + 3);
        if (tag.getY() < 2) tag.setY(y + 3);
        if (tag.getBottom() > all.getBottom() - 2) tag.setY(y - 19);
        g.setColour(theme::canvas.withAlpha(.85f)); g.fillRoundedRectangle(tag, 4);
        g.setColour(theme::solo); g.drawText(text, tag.withTrimmedLeft(5), Justification::centredLeft);
    };
    handle(processor.ceiling, ceiling, "100% at", true); handle(processor.floor, floor, "0% at", false);

    // What comes out
    const float value = processor.now();
    const auto meter = Rectangle<float>(r.getRight() + 24, r.getY() + 20, 14, r.getHeight() - 52);
    g.setColour(theme::control); g.fillRoundedRectangle(meter, 4);
    if (value > .002f) { g.setColour(theme::accent); g.fillRoundedRectangle(meter.withTop(meter.getBottom() - jmax(4.f, meter.getHeight() * value)), 4); }
    g.setColour(theme::text); g.setFont(theme::font(12.5f, true)); g.drawText(String(roundToInt(value * 100)) + "%", Rectangle<float>(r.getRight() + 4, r.getY() - 2, 54, 18), Justification::centred);
    g.setColour(theme::border); g.drawRoundedRectangle(all.reduced(.5f), 6, 1);
}

AudioParameterFloat* LevelView::lineAt(Point<float> p) const {
    if (!plot().expanded(0, 10).contains(p)) return nullptr;
    const float a = std::abs(p.y - yOf(processor.ceiling->get())), b = std::abs(p.y - yOf(processor.floor->get()));
    return jmin(a, b) > 7 ? nullptr : a <= b ? processor.ceiling : processor.floor;
}
void LevelView::mouseMove(const MouseEvent& e) {
    hover = lineAt(e.position);
    setMouseCursor(hover ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
}
void LevelView::mouseDown(const MouseEvent& e) {
    endDrag();
    dragging = lineAt(e.position);
    if (!dragging) return;
    grab = e.position.y - yOf(dragging->get());
    dragging->beginChangeGesture();
}
void LevelView::set(float db) {
    constexpr float gap = float(env::leastRange);
    if (dragging == processor.floor) db = jmin(db, processor.ceiling->get() - gap); else db = jmax(db, processor.floor->get() + gap);
    *dragging = jlimit(dragging->range.start, dragging->range.end, std::round(db * 10) / 10);
}
void LevelView::mouseDrag(const MouseEvent& e) {
    if (!dragging || !e.mouseWasDraggedSinceMouseDown()) return;
    const auto r = plot();
    set((e.position.y - grab - r.getY()) / r.getHeight() * lowest);
    repaint();
}
void LevelView::endDrag() { if (dragging) dragging->endChangeGesture(); dragging = nullptr; }
void LevelView::mouseDoubleClick(const MouseEvent& e) {
    endDrag();
    auto* p = lineAt(e.position);
    if (!p) return;
    p->beginChangeGesture(); dragging = p; set(p->convertFrom0to1(static_cast<AudioProcessorParameter*>(p)->getDefaultValue())); endDrag();
}
String LevelView::getTooltip() {
    return hover == processor.ceiling ? "At this level and above, the parameters are at their 100% end. Drag it." : hover == processor.floor ? "At this level and below, the parameters are at their 0% end. Drag it." : "";
}
