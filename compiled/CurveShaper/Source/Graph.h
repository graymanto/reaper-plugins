#pragma once
#include "Processor.h"
#include "../../Shared/Theme.h"

namespace pictures {
juce::Colour colourOf(int lane);
juce::String lengthWords(int choice, int feel);        // "1/8 triplet", or "6 beats"
juce::String lengthWords(const CurveProcessor::Lane&); // the same, or "2.00 Hz"
juce::Path path(const cs::Curve&, juce::Rectangle<float>, double from = 0, double to = 1);
void small(juce::Graphics&, const cs::Curve&, juce::Rectangle<float>, juce::Colour);
}

// The shown curve, to draw on. The others are faint behind it.
class Graph final : public juce::Component, public juce::TooltipClient {
public:
    enum class Tool { edit, draw, line };
    explicit Graph(CurveProcessor&);
    void show(int lane);
    void tick();
    void use(Tool t) { tool = t; }
    bool busy() const { return gesture != Gesture::none; }
    void replace(const cs::Curve&, const juce::String& name);
    const cs::Curve& now() const { return curve; }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = { -100, -100 }; }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify(const juce::MouseEvent& e, float by) override { zoom(e.position.x, 1 / double(by)); }
    bool keyPressed(const juce::KeyPress&) override;
    juce::String getTooltip() override;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().withTrimmedLeft(40).withTrimmedRight(14).withTrimmedTop(14).withTrimmedBottom(26); }
    juce::Point<float> pixel(double x, double y) const;
private:
    enum class Gesture { none, points, bend, handle, draw, line, box };
    juce::Point<double> value(juce::Point<float>, bool snap) const;
    juce::Point<float> handle(int segment, int which) const;
    int pointAt(juce::Point<float>) const;
    int segmentAt(juce::Point<float>) const;
    int handleAt(juce::Point<float>) const; // 1 or 2 on the lit segment, or 0
    juce::String place(double x) const;     // in beats, or in time
    void change(const cs::Curve& c) { curve = c; processor.preview(lane, c); repaint(); }
    void forget() { marks.fill(false); lit = -1; }
    void removeMarked();
    void showMenu(int point, int segment);
    void zoom(float at, double by);
    CurveProcessor& processor;
    int lane = 0;
    unsigned revision = 0;
    cs::Curve curve, before;
    cs::Marks marks {}, marksBefore {};
    Tool tool = Tool::edit;
    Gesture gesture = Gesture::none;
    int active = -1, which = 0, lit = -1; // lit: the segment whose handles show
    double viewStart = 0, viewSpan = 1;
    juce::Point<float> hover { -100, -100 }, last;
    juce::Rectangle<float> box;
};
