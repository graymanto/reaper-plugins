#pragma once
#include "Processor.h"
#include "../../Shared/Theme.h"

// The arpeggio's steps: one value lane at a time, and a row that switches steps on and off.
class StepGrid final : public juce::Component, public juce::TooltipClient {
public:
    enum Lane { velocity, gate, shift, repeats, chance, turn, laneCount };
    explicit StepGrid(NoteProcessor& p) : processor(p) {}
    void show(Lane l) { lane = l; repaint(); }
    Lane shown() const { return lane; }
    void tick();
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    static const char* laneName(Lane);
private:
    struct Range { int low, high, normal; };
    static Range rangeOf(Lane);
    static int& value(notes::Step&, Lane);
    static juce::String text(const notes::Step&, Lane);
    juce::Rectangle<int> cell(int step) const;
    juce::Rectangle<int> bars() const { return getLocalBounds().withTrimmedBottom(34); }
    int stepAt(int x) const;
    void paintAt(juce::Point<int>);
    void laneMenu(int step);
    void turnMenu(int step);
    void finish();
    NoteProcessor& processor;
    notes::Pattern seen;
    Lane lane = velocity;
    int hover = -1, playing = -1, last = -1;
    enum class Drag { none, values, switches } drag = Drag::none;
    bool switchTo = true;
};
