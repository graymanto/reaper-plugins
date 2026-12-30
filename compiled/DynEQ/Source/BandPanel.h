#pragma once
#include "Graph.h"

// Everything about the selected band.
class BandPanel final : public juce::Component {
public:
    BandPanel(DynEqProcessor&, Graph&);
    ~BandPanel() override;
    void tick();
    void show(); // the selected band
    void paint(juce::Graphics&) override;
    void resized() override;
    std::function<void()> onSelect;
private:
    // The kinds of band, each drawn as its curve
    class Types final : public juce::Component, public juce::SettableTooltipClient {
    public:
        explicit Types(BandPanel& p) : owner(p) {}
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent&) override;
        void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
        BandPanel& owner; int hover = -1;
    };
    // What it hears, with the threshold to drag
    class Meter final : public juce::Component, public juce::SettableTooltipClient {
    public:
        explicit Meter(BandPanel& p) : owner(p) { setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); setTooltip("How loud what this band hears is. Drag the line to where it should start to move.\nDouble-click to fit it to what is playing."); }
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseDoubleClick(const juce::MouseEvent&) override { owner.fit(); }
        float xOf(float db) const { return 8 + (float(getWidth()) - 16) * (db + 80) / 80; }
        BandPanel& owner; float from = 0; bool held = false;
    };
    BandParameters* now() const;
    void fit();
    void chooseSource();
    void chooseGroup();
    DynEqProcessor& processor;
    Graph& graph;
    int band = -1, type = -1;
    theme::Switch power { "" };
    Types types { *this };
    Meter meter { *this };
    juce::TextButton group, remove { "Remove" }, source, listen { "Listen" }, fitButton { "Fit" };
    std::unique_ptr<theme::ValueBar> freq, gain, q, range, ratio, attack, release;
    std::unique_ptr<theme::Segments> slope, ears, when;
    juce::Rectangle<int> left, right;
};
