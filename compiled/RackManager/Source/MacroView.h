#pragma once
#include "Processor.h"
#include "../../Shared/Theme.h"

// Eight knobs in a row. Drag a knob to move it; click it to edit what it controls.
class MacroStrip final : public juce::Component, public juce::TooltipClient {
public:
    explicit MacroStrip(RackProcessor& p) : processor(p) {}
    ~MacroStrip() override { endDrag(); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover = cellAt(e.x); }
    void mouseExit(const juce::MouseEvent&) override { hover = -1; }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override { return "Drag to turn, with Shift for fine. Click to choose what it controls. Double-click for 0."; }
    void setSelected(int macro) { selected = macro; repaint(); }
    std::function<void(int)> onSelect;
    static constexpr int height = 98;
private:
    RackProcessor& processor;
    int selected = -1, hover = -1, dragging = -1;
    float value = 0, lastY = 0;
    bool moved = false;
    juce::Rectangle<int> cell(int n) const { return juce::Rectangle<int>::leftTopRightBottom(getWidth() * n / rack::maxMacros, 0, getWidth() * (n + 1) / rack::maxMacros, height); }
    int cellAt(int x) const { return juce::jlimit(0, rack::maxMacros - 1, x * rack::maxMacros / juce::jmax(1, getWidth())); }
    void endDrag();
};

// The parameters one macro controls, with a range and curve for each.
class MacroPanel final : public juce::Component, public juce::TooltipClient {
public:
    explicit MacroPanel(RackProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::String getTooltip() override;

    void show(int macro); // -1 hides it
    int macro() const noexcept { return current; }
    void tick();
    std::function<void()> onClose;
    std::function<void(int)> onMap;

    static juce::String titleOf(const RackProcessor&, int macro);
    static juce::Colour colourOf(int macro) { return theme::lanes[size_t(macro) % std::size(theme::lanes)]; }
    // Adds a parameter to the copy being edited, keeping its present value. False if it can't.
    static bool map(RackProcessor&, rack::Sequence& next, int macro, const std::string& guid, int parameter);
private:
    enum class Gesture { none, from, to, curve };
    static constexpr int headerHeight = 58, rowHeight = 66;
    RackProcessor& processor;
    int current = -1, scrollY = 0;
    Gesture gesture = Gesture::none;
    rack::Sequence before;
    int active = -1;
    float grab = 0;
    juce::Point<int> hover { -1, -1 };
    ReaperHost::Touched touched;
    double touchedValue = 0;
    bool learnPending = false;
    unsigned learnRevision = 0;
    int learnQuiet = 0; // ticks to ignore, because a linked control settles a little after an undo
    juce::TextButton learn { "Learn" }, add { "+ Map parameters" }, done { "Done" };
    std::unique_ptr<juce::TextEditor> renaming;

    const std::vector<rack::Target>& targets() const { return processor.sequence().macros[size_t(current)].targets; }
    juce::Rectangle<int> row(int n) const { return { 0, headerHeight + n * rowHeight - scrollY, getWidth(), rowHeight }; }
    juce::Rectangle<float> rangeArea(int n) const;
    juce::Rectangle<int> curveArea(int n) const { return { getWidth() - 116, row(n).getY() + 9, 64, rowHeight - 18 }; }
    juce::Rectangle<int> menuArea(int n) const { return { getWidth() - 36, row(n).getCentreY() - 12, 24, 24 }; }
    juce::Rectangle<int> titleArea() const { return { 14, 8, juce::jmax(80, getWidth() - 400), 42 }; }
    int rowAt(int y) const;
    Gesture gestureAt(juce::Point<int>, int n) const;
    void clampScroll();
    void change(int output, const juce::String& name, const std::function<void(rack::Target&)>&);
    void showMenu(int n);
    void rename();
    void finishRename(bool keep);
};
