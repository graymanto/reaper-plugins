#pragma once
#include "Theme.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace theme {
// A named value to drag, joined to a parameter.
class ValueBar final : public juce::Component, public juce::SettableTooltipClient {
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
    juce::RangedAudioParameter& parameter;
    const juce::String name;
    float now = 0, from = 0;
    juce::ParameterAttachment attachment;
};

class Switch final : public juce::ToggleButton {
public:
    using juce::ToggleButton::ToggleButton;
    void paintButton(juce::Graphics&, bool over, bool down) override;
};

inline ValueBar::ValueBar(juce::RangedAudioParameter& p, juce::String n, const juce::String& tip) : parameter(p), name(std::move(n)), attachment(p, [this](float v) { now = parameter.convertTo0to1(v); repaint(); }) {
    setTooltip(tip + "\nDrag, hold Shift for fine control, double-click to reset.");
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    attachment.sendInitialUpdate();
}
inline void ValueBar::paint(juce::Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(.5f);
    g.setColour(canvas); g.fillRoundedRectangle(r, 5);
    if (now > 0) { g.saveState(); juce::Path clip; clip.addRoundedRectangle(r, 5); g.reduceClipRegion(clip); g.setColour(accentDark); g.fillRect(r.withWidth(r.getWidth() * now)); g.restoreState(); }
    g.setColour(isMouseOverOrDragging() ? dim : border); g.drawRoundedRectangle(r, 5, 1);
    const auto inner = getLocalBounds().reduced(9, 0);
    g.setColour(muted); g.setFont(font(13)); g.drawText(name, inner, juce::Justification::centredLeft);
    g.setColour(theme::text); g.setFont(font(13, true)); g.drawText(parameter.getCurrentValueAsText() + parameter.getLabel(), inner, juce::Justification::centredRight);
}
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
