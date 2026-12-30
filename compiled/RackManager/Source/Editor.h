#pragma once
#include "Processor.h"
#include <map>
#include <set>
#include "MacroView.h"
#include "ChainView.h"
#include "../../Shared/Picker.h"
#include "../../Shared/SavePrompt.h"
#include "PatternBar.h"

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
    bool busy() const noexcept { return gesture != Gesture::none; }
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

    ReaperHost::Song song; // read while the timeline is open
    int songAge = 0;
    bool showingSong = false;
    void readSong();
    int barAt(rack::Tick) const;
    std::pair<rack::Tick, rack::Tick> cellAt(rack::Tick) const;
    rack::Tick snapped(rack::Tick) const;
    void drawSongRuler(juce::Graphics&);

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
    void mapParameters(int macro);
    void buildRack();
    void saveRack();
    void say(const juce::String& text, bool problem = false); // in the status line, for a few seconds
    void pickForChain();
    void select(int macro); // -1 shows the lanes
    void showMenu();
    RackProcessor& plugin;
    theme::Look look;
    LaneView lanes;
    MacroStrip strip;
    ChainStrip chains;
    PatternBar patterns;
    MacroPanel panel;
    Picker picker;
    SavePrompt save { { "Save rack", "With its effects, blocks, patterns, macros and chains.", "REAPER lists it under FX chains / Racks, for any project.", "A saved rack has this name. Saving replaces it.", ".RfxChain" } };
    Navigator navigator { lanes };
    juce::ComboBox length, grid;
    juce::TextButton enabled, showMacros { "Macros" }, showChains { "Chains" }, build { "Build rack" }, menu { "..." }, add { "+ Add FX" }, undo { "Undo" }, redo { "Redo" }, zoomOut { "-" }, zoomIn { "+" }, fit { "Fit" };
    juce::TooltipWindow tooltips { this, 600 };
    juce::String track, position, status, notice;
    bool noticeIsProblem = false;
    juce::uint32 noticeEnds = 0;
    unsigned shown = ~0u;
    ReaperHost::Transport transport;
};
