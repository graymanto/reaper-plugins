#pragma once
#include "Theme.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace theme {
inline void drawBar(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& name, const juce::String& words, float now, bool over, float rest = 0) { // filled from rest to now
    const auto r = bounds.toFloat().reduced(.5f);
    g.setColour(canvas); g.fillRoundedRectangle(r, 5);
    if (std::abs(now - rest) > 1e-4f || rest > 0) { g.saveState(); juce::Path clip; clip.addRoundedRectangle(r, 5); g.reduceClipRegion(clip); g.setColour(accentDark); g.fillRect(juce::Rectangle<float>::leftTopRightBottom(r.getX() + r.getWidth() * juce::jmin(now, rest), r.getY(), juce::jmax(r.getX() + r.getWidth() * juce::jmax(now, rest), r.getX() + r.getWidth() * rest + (rest > 0 ? 1.5f : 0.f)), r.getBottom())); g.restoreState(); }
    g.setColour(over ? dim : border); g.drawRoundedRectangle(r, 5, 1);
    const auto inner = bounds.reduced(9, 0);
    g.setColour(muted); g.setFont(font(13)); g.drawText(name, inner, juce::Justification::centredLeft);
    g.setColour(theme::text); g.setFont(font(13, true)); g.drawText(words, inner, juce::Justification::centredRight);
}

// A named value to drag, joined to a parameter.
class ValueBar final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer {
public:
    ValueBar(juce::RangedAudioParameter&, juce::String name, const juce::String& tip);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { attachment.endGesture(); }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
private:
    // An undo, or anything else that loads a state, changes the value without telling anyone.
    void timerCallback() override { if (const float v = parameter.getValue(); std::abs(v - now) > 1e-6f) { now = v; repaint(); } }
    juce::RangedAudioParameter& parameter;
    const juce::String name;
    float now = 0, from = 0, rest = 0; // a value that goes both ways fills from zero
    juce::ParameterAttachment attachment;
};

// The same, for a value that isn't a parameter. Values run from 0 to 1.
class NumberBar final : public juce::Component, public juce::SettableTooltipClient {
public:
    struct Value { std::function<double()> get; std::function<void(double, bool done)> set; std::function<juce::String()> say; double start = 0; };
    NumberBar(juce::String n, const juce::String& tip, Value v) : name(std::move(n)), value(std::move(v)) { setTooltip(tip + "\nDrag, hold Shift for fine control, double-click to reset."); setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); }
    void paint(juce::Graphics& g) override { drawBar(g, getLocalBounds(), name, value.say(), float(value.get()), isMouseOverOrDragging()); }
    void mouseDown(const juce::MouseEvent&) override { from = last = value.get(); }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (!e.mouseWasDraggedSinceMouseDown()) return;
        last = juce::jlimit(0.0, 1.0, from + double(e.getDistanceFromDragStartX()) / getWidth() * (e.mods.isShiftDown() ? .2 : 1));
        value.set(last, false); repaint();
    }
    void mouseUp(const juce::MouseEvent& e) override { if (e.mouseWasDraggedSinceMouseDown()) { value.set(last, true); repaint(); } }
    void mouseDoubleClick(const juce::MouseEvent&) override { value.set(value.start, true); repaint(); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
private:
    const juce::String name;
    const Value value;
    double from = 0, last = 0;
};

// A few choices side by side, one of them lit.
class Segments final : public juce::Component, public juce::SettableTooltipClient {
public:
    Segments(juce::StringArray c, const juce::String& tip, std::function<void(int)> f) : choices(std::move(c)), onChoose(std::move(f)) { setTooltip(tip); }
    void choose(int n) { if (chosen != n) { chosen = n; repaint(); } }
    int width() const { int w = 0; for (const auto& c : choices) w += widthOf(c); return w; }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat().reduced(.5f);
        g.setColour(canvas); g.fillRoundedRectangle(r, 5);
        for (int i = 0; i < choices.size(); ++i) {
            const auto cell = cellOf(i);
            if (i == chosen) { g.setColour(accentDark); g.fillRoundedRectangle(cell.toFloat().reduced(1.5f), 4); }
            g.setColour(i == chosen ? accent : isEnabled() ? muted : dim); g.setFont(font(13, i == chosen)); g.drawText(choices[i], cell, juce::Justification::centred);
        }
        g.setColour(border); g.drawRoundedRectangle(r, 5, 1);
    }
    void mouseDown(const juce::MouseEvent& e) override { for (int i = 0; i < choices.size(); ++i) if (cellOf(i).contains(e.getPosition()) && i != chosen) { choose(i); onChoose(i); break; } }
private:
    static int widthOf(const juce::String& s) { return juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(13, true), s)) + 24; }
    juce::Rectangle<int> cellOf(int n) const {
        const int all = juce::jmax(1, width());
        int x = 0; for (int i = 0; i < n; ++i) x += widthOf(choices[i]);
        const int left = x * getWidth() / all;
        return { left, 0, (x + widthOf(choices[n])) * getWidth() / all - left, getHeight() };
    }
    const juce::StringArray choices;
    std::function<void(int)> onChoose;
    int chosen = 0;
};

class Switch final : public juce::ToggleButton {
public:
    using juce::ToggleButton::ToggleButton;
    void paintButton(juce::Graphics&, bool over, bool down) override;
};

inline ValueBar::ValueBar(juce::RangedAudioParameter& p, juce::String n, const juce::String& tip) : parameter(p), name(std::move(n)), attachment(p, [this](float v) { now = parameter.convertTo0to1(v); repaint(); }) {
    setTooltip(tip + "\nDrag, hold Shift for fine control, double-click to reset.");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    if (const auto& r = p.getNormalisableRange(); r.start < 0 && r.end > 0) rest = p.convertTo0to1(0);
    attachment.sendInitialUpdate();
    startTimerHz(15);
}
inline void ValueBar::paint(juce::Graphics& g) { drawBar(g, getLocalBounds(), name, parameter.getCurrentValueAsText() + parameter.getLabel(), now, isMouseOverOrDragging(), rest); }
inline void ValueBar::mouseDown(const juce::MouseEvent&) { from = now; attachment.beginGesture(); }
inline void ValueBar::mouseDrag(const juce::MouseEvent& e) {
    if (!e.mouseWasDraggedSinceMouseDown()) return;
    attachment.setValueAsPartOfGesture(parameter.convertFrom0to1(juce::jlimit(0.f, 1.f, from + float(e.getDistanceFromDragStartX()) / float(getWidth()) * (e.mods.isShiftDown() ? .2f : 1.f))));
}
inline void ValueBar::mouseDoubleClick(const juce::MouseEvent&) { attachment.setValueAsCompleteGesture(parameter.convertFrom0to1(parameter.getDefaultValue())); }

inline void Switch::paintButton(juce::Graphics& g, bool over, bool) {
    const bool on = getToggleState();
    const auto track = juce::Rectangle<float>(0, float(getHeight()) / 2 - 9, 32, 18).reduced(.5f);
    g.setColour(on ? accentDark : canvas); g.fillRoundedRectangle(track, 9);
    g.setColour(on ? accent.withAlpha(over ? 1.f : .7f) : over ? dim : border); g.drawRoundedRectangle(track, 9, 1);
    g.setColour(on ? accent : dim); g.fillEllipse(juce::Rectangle<float>(11, 11).withCentre({ on ? track.getRight() - 9 : track.getX() + 9, track.getCentreY() }));
    g.setColour(on ? theme::text : muted); g.setFont(font(15, true)); g.drawText(getButtonText(), getLocalBounds().withTrimmedLeft(42), juce::Justification::centredLeft);
}
}
