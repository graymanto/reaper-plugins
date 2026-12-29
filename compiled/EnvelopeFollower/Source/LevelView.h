#pragma once
#include "Processor.h"
#include "../../Shared/Theme.h"

// The last few seconds: the sound in grey, its envelope on top, and the floor and ceiling to drag.
class LevelView final : public juce::Component, public juce::TooltipClient {
public:
    explicit LevelView(EnvelopeProcessor&);
    ~LevelView() override { endDrag(); }
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = nullptr; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { endDrag(); }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override;
private:
    static constexpr float lowest = -72;
    EnvelopeProcessor& processor;
    juce::AudioParameterFloat *hover = nullptr, *dragging = nullptr;
    float grab = 0;
    juce::TextButton fit { "Fit" };
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().withTrimmedLeft(40).withTrimmedRight(62).reduced(0, 12); }
    float yOf(float db) const { const auto r = plot(); return r.getY() + r.getHeight() * juce::jlimit(0.f, 1.f, db / lowest); }
    juce::AudioParameterFloat* lineAt(juce::Point<float>) const;
    void set(float db);
    void endDrag();
};
