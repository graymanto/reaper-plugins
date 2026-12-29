#pragma once
#include "Processor.h"
#include "../../Shared/Theme.h"

// The parameters it moves, with a range and curve for each.
class TargetList final : public juce::Component, public juce::TooltipClient {
public:
    explicit TargetList(EnvelopeProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = { -1, -1 }; }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;
    void tick();
    void scrollToEnd() { scrollY = 1 << 20; clampScroll(); repaint(); }
    std::function<void()> onMap;
private:
    enum class Gesture { none, from, to, curve };
    static constexpr int headerHeight = 48, rowHeight = 58;
    EnvelopeProcessor& processor;
    int scrollY = 0, active = -1;
    Gesture gesture = Gesture::none;
    env::Targets before;
    float grab = 0;
    juce::Point<int> hover { -1, -1 };
    ReaperLink::Touched touched;
    bool pending = false, elsewhere = false;
    unsigned revision = 0;
    int quiet = 0; // ticks to ignore, because a linked control settles a little after an undo
    juce::TextButton learn { "Learn" }, add { "+ Map parameters" };
    juce::Rectangle<int> row(int n) const { return { 0, headerHeight + n * rowHeight - scrollY, getWidth(), rowHeight }; }
    juce::Rectangle<float> rangeArea(int n) const;
    juce::Rectangle<int> curveArea(int n) const { return { getWidth() - 112, row(n).getY() + 8, 62, rowHeight - 16 }; }
    juce::Rectangle<int> menuArea(int n) const { return { getWidth() - 38, row(n).getCentreY() - 12, 24, 24 }; }
    int rowAt(int y) const;
    Gesture gestureAt(juce::Point<int>, int n) const;
    void clampScroll();
    void change(int output, const juce::String& name, const std::function<void(env::Target&)>&);
    void showMenu(int n);
};
