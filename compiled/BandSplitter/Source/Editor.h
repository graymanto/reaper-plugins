#pragma once
#include "BandView.h"

class SplitterEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit SplitterEditor(SplitterProcessor&);
    ~SplitterEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void update();
    SplitterProcessor& processor_;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    theme::Segments count, phase;
    BandView view;
    std::array<std::unique_ptr<BandStrip>, bands::maxBands> strips;
    int shownCount = 0;
    bool wasConnected = true;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SplitterEditor)
};
