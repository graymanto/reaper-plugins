#pragma once
#include "Processor.h"
#include "../../Shared/Controls.h"

// The groove as it sounds: each bar leans early or late from its line, and is as tall as it is loud.
class GrooveView final : public juce::Component, public juce::TooltipClient {
public:
    explicit GrooveView(GrooveProcessor& p) : processor(p) { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void tick();
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override { return "Drag a step sideways to play it earlier or later, or up and down to change how loud it is.\nHold Shift for fine control, double-click to reset, right-click for more."; }
private:
    static constexpr float top = 26, foot = 20;
    float stepWidth() const { return float(getWidth()) / float(shown()); }
    int shown() const { // a short groove is repeated to fill four beats
        const int bar = juce::roundToInt(4 / seen.beats());
        return seen.length * juce::jmax(1, (bar + seen.length - 1) / seen.length);
    }
    float lineAt(int step) const { return (float(step) + .5f) * stepWidth(); } // room for a first step that comes early
    float yOf(double percent) const { return float(getHeight()) - foot - float(percent) / 200 * (float(getHeight()) - foot - top); }
    int stepAt(float x) const { return juce::jlimit(0, shown() - 1, int(x / stepWidth())) % seen.length; }
    void menu(int step);
    void change(const std::function<void(int, groove::Step&)>&, const juce::String& what);
    GrooveProcessor& processor;
    groove::Groove seen;
    float timing = 1, velocity = 1;
    bool on = true;
    double playing = -1;
    int hover = -1, held = -1, column = 0; // steps, and where the mouse is among the repeats
    enum class Drag { none, undecided, timing, velocity } drag = Drag::none;
    groove::Step from;
};
