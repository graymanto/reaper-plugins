#pragma once
#include "Processor.h"
#include "Theme.h"

// Lane headers, ruler, blocks and playhead, drawn in one component that shares one time scale.
class LaneView final : public juce::Component, public juce::TooltipClient {
public:
    explicit LaneView(RackProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify(const juce::MouseEvent&, float) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::String getTooltip() override;

    void tick(const ReaperHost::Transport&);
    void zoom(double factor, double anchor = .5);
    void fit();
    bool canScroll() const noexcept { return viewSpan < double(total()) - .5; }
    double viewFraction() const noexcept { return viewSpan / double(total()); }
    double viewPosition() const noexcept { return viewStart / double(total()); }
    void showFraction(double start);
    std::function<void()> onAdd;

    static constexpr int headerWidth = 264, rulerHeight = 58, laneHeight = 62;

private:
    enum class Gesture { none, paint, erase, resizeStart, resizeEnd, move, reorder };
    enum class Part { none, grip, name, mute, solo, menu, grid, add };
    RackProcessor& processor;
    ReaperHost::Transport transport;
    std::vector<bool> live;
    double viewStart = 0, viewSpan = 0;
    int scrollY = 0;
    Gesture gesture = Gesture::none;
    rack::Sequence before;
    int activeLane = -1, activeBlock = -1;
    rack::Block original;
    rack::Tick pressed = 0, lastCell = 0;
    juce::Point<int> hover { -1, -1 };
    bool moved = false;
    std::unique_ptr<juce::TextEditor> renaming;

    rack::Tick total() const noexcept;
    rack::Tick laneLength(int lane) const;
    juce::Rectangle<int> gridArea() const { return getLocalBounds().withTrimmedLeft(headerWidth).withTrimmedTop(rulerHeight); }
    float xOf(double tick) const;
    double tickAt(float x) const;
    juce::Rectangle<int> laneBounds(int lane) const;
    juce::Rectangle<int> partBounds(int lane, Part) const;
    juce::Rectangle<int> emptyButton() const;
    int laneAt(int y) const;
    Part partAt(juce::Point<int>, int lane) const;
    int edgeAt(juce::Point<int>, int lane, int& block) const; // -1 start, 1 end, 0 neither
    void clampView();
    void paintCells(rack::Tick from, rack::Tick to);
    void cancelGesture();
    void drawHeader(juce::Graphics&, int lane);
    void drawBlocks(juce::Graphics&, int lane);
    void drawRuler(juce::Graphics&);
    void change(int lane, const juce::String& name, const std::function<void(rack::Lane&, rack::Sequence&)>&);
    void showMenu(int lane);
    void rename(int lane);
    void finishRename(bool keep);
};

// Chooses effects from this chain.
class FxPicker final : public juce::Component {
public:
    explicit FxPicker(RackProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void open();
    std::function<void()> onClose;
private:
    struct Row { ReaperHost::Fx fx; juce::String reason; bool chosen = false; };
    class List final : public juce::Component {
    public:
        explicit List(FxPicker& p) : owner(p) {}
        void paint(juce::Graphics&) override;
        void mouseUp(const juce::MouseEvent&) override;
        FxPicker& owner;
    };
    static constexpr int rowHeight = 44;
    RackProcessor& processor;
    std::vector<Row> rows;
    std::vector<int> visible;
    juce::Rectangle<int> card;
    juce::TextEditor search;
    juce::Viewport viewport;
    List list { *this };
    juce::TextButton cancel { "Cancel" }, add { "Add" };
    void filter();
    void close();
    void commit();
    int chosen() const;
};

class RackEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit RackEditor(RackProcessor&);
    ~RackEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
private:
    class Navigator final : public juce::Component {
    public:
        explicit Navigator(LaneView& v) : view(v) {}
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent& e) override { mouseDrag(e); }
        void mouseDrag(const juce::MouseEvent&) override;
        LaneView& view;
    };
    void timerCallback() override;
    void updateControls();
    void openPicker();
    void showMenu();
    RackProcessor& plugin;
    theme::Look look;
    LaneView lanes;
    FxPicker picker;
    Navigator navigator { lanes };
    juce::ComboBox length, grid;
    juce::TextButton enabled { "Enabled" }, menu { "..." }, add { "+ Add FX" }, undo { "Undo" }, redo { "Redo" }, zoomOut { "-" }, zoomIn { "+" }, fit { "Fit" };
    juce::TooltipWindow tooltips { this, 600 };
    juce::String track, position, status;
    unsigned shown = ~0u;
    ReaperHost::Transport transport;
};
