#pragma once
#include "Graph.h"
#include "../../Shared/Controls.h"
#include "../../Shared/Picker.h"
#include "../../Shared/RangeList.h"

// A named choice that opens a menu, to go beside the value bars.
class ChoiceBar final : public juce::Component, public juce::SettableTooltipClient {
public:
    ChoiceBar(juce::String n, const juce::String& tip, std::function<juce::String()> w, std::function<void(juce::PopupMenu&)> f) : name(std::move(n)), words(std::move(w)), fill(std::move(f)) { setTooltip(tip); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
private:
    const juce::String name;
    std::function<juce::String()> words;
    std::function<void(juce::PopupMenu&)> fill;
};

// The four curves, to choose from.
class LaneTabs final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit LaneTabs(CurveProcessor& p) : processor(p) { setTooltip("Four curves, each with its own length and targets. Right-click to copy or reset one."); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover = at(e.x); repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
    std::function<void(int)> onChoose, onMenu;
private:
    juce::Rectangle<int> tab(int n) const { const int w = (getWidth() + 8) / cs::curveCount; return { n * w, 0, w - 8, getHeight() }; }
    int at(int x) const { return juce::jlimit(0, cs::curveCount - 1, x * cs::curveCount / juce::jmax(1, getWidth())); }
    CurveProcessor& processor;
    int hover = -1;
};

// The ready-made shapes, over the rest of the editor.
class ShapeChooser final : public juce::Component {
public:
    ShapeChooser() { setVisible(false); setWantsKeyboardFocus(true); }
    void open(juce::Point<int> corner, juce::Colour);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover = at(e.getPosition()); repaint(); }
    bool keyPressed(const juce::KeyPress& k) override { if (k != juce::KeyPress::escapeKey) return false; setVisible(false); return true; }
    std::function<void(const cs::Preset&)> onChoose;
private:
    static constexpr int columns = 4, wide = 124, high = 84;
    juce::Rectangle<int> tile(int n) const { return { card.getX() + 10 + n % columns * wide, card.getY() + 10 + n / columns * high, wide - 8, high - 8 }; }
    int at(juce::Point<int>) const;
    juce::Rectangle<int> card;
    juce::Colour colour;
    int hover = -1;
};

class CurveEditor final : public juce::AudioProcessorEditor, private juce::Timer, private RangeList::Owner {
public:
    explicit CurveEditor(CurveProcessor&);
    ~CurveEditor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
private:
    void timerCallback() override { update(); }
    void update();
    void show(int lane);
    void build(); // the controls that fit the shown curve and how it starts
    void chooseSource(juce::PopupMenu&);
    void laneMenu(int);
    void undo(bool redo);
    CurveProcessor::Lane& lane() { return processor_.lanes[size_t(processor_.shown.load())]; }
    int signature();

    ReaperLink& rangeLink() override { return processor_.link; }
    std::vector<RangeList::Row> ranges() override;
    unsigned rangesRevision() override { return processor_.revision(); }
    juce::String say(const RangeList::Row&, double value) override;
    void previewRange(const RangeList::Row& r) override { processor_.preview(with(r)); }
    void setRange(const RangeList::Row& r, const juce::String& name) override { processor_.apply(with(r), name); }
    void removeRange(int id) override;
    void reconnectRange(int id) override { processor_.reconnect(id); }
    bool mapRange(const std::string& guid, int parameter) override;
    bool reachesElsewhere() override { return processor_.distant.connected(); }
    bool mapElsewhere() override;
    bool present(const RangeList::Row&) override;
    void openEffect(const RangeList::Row&) override;
    void addToMenu(const RangeList::Row&, juce::PopupMenu&) override;
    void refresh() override { processor_.refreshHost(); }
    void openPicker() override;
    const cs::Target* target(int id) const;
    cs::Targets with(const RangeList::Row&) const;

    CurveProcessor& processor_;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 700 };
    juce::TextButton undoButton { "Undo" }, redoButton { "Redo" }, shapes { "Shapes" }, invert { "Invert" }, waveform { "Waveform" }, snap { "Snap" };
    LaneTabs tabs;
    Graph graph;
    theme::Segments tools;
    ChoiceBar grid;
    theme::Switch volume { "Volume" };
    std::unique_ptr<juce::ButtonParameterAttachment> volumeLink;
    std::vector<std::unique_ptr<juce::Component>> first, second; // two rows of controls
    std::vector<int> firstShares;
    theme::ValueBar* threshold = nullptr;
    theme::Segments* playback = nullptr;
    RangeList::Words words;
    bool saidVolume = false;
    RangeList targets;
    ShapeChooser chooser;
    Picker picker;
    juce::String message;
    juce::uint32 messageUntil = 0;
    int built = -1, ticks = 0;
    float level = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CurveEditor)
};
