#pragma once
#include "Processor.h"
#include "../../Shared/Controls.h"

inline juce::Colour bandColour(int n) { return theme::lanes[size_t(n)]; }

// What is sounding, coloured by band, with the splits to drag.
class BandView final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit BandView(SplitterProcessor&);
    void tick();
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { over = -1; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced(1).withTrimmedBottom(22); }
    float xOf(double hz) const;
    double freqAt(float x) const;
    int splitAt(float x) const;
    SplitterProcessor& processor;
    SoundSpectrum spectrum;
    int over = -1, held = -1;
    float from = 0;
};

// One band: its name, range, mute, solo and level.
class BandStrip final : public juce::Component, public juce::SettableTooltipClient {
public:
    BandStrip(SplitterProcessor&, int band);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent& e) override { const int n = buttonAt(e.getPosition()); if (n != over) { over = n; repaint(); } setTooltip(n == 0 ? "Mute this band" : n == 1 ? "Hear only this band, and others with solo on" : ""); }
    void mouseExit(const juce::MouseEvent&) override { over = -1; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
private:
    juce::Rectangle<int> button(int n) const { return { getWidth() - 62 + n * 27, 10, 24, 22 }; }
    int buttonAt(juce::Point<int> p) const { return button(0).contains(p) ? 0 : button(1).contains(p) ? 1 : -1; }
    SplitterProcessor& processor;
    const int band;
    int over = -1;
    theme::ValueBar level;
};
