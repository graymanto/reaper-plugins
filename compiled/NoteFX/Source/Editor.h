#pragma once
#include "ModuleView.h"

// A named value to drag, joined to a parameter.
class ValueBar final : public juce::Component, public juce::SettableTooltipClient {
public:
    ValueBar(juce::RangedAudioParameter&, juce::String name, const juce::String& tip);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { attachment.endGesture(); }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
private:
    juce::RangedAudioParameter& parameter;
    const juce::String name;
    float now = 0, from = 0;
    juce::ParameterAttachment attachment;
};

class Switch final : public juce::ToggleButton {
public:
    using juce::ToggleButton::ToggleButton;
    void paintButton(juce::Graphics&, bool over, bool down) override;
};

// Chooses a module, and switches it on or off with the dot.
class Tab final : public juce::Component, public juce::SettableTooltipClient {
public:
    Tab(juce::AudioParameterBool& p, juce::String n) : parameter(p), name(std::move(n)), attachment(p, [this](float) { repaint(); }) { setTooltip("Click the dot to switch " + name.toLowerCase() + " on or off"); }
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    std::function<void()> chosen;
    bool selected = false;
private:
    juce::AudioParameterBool& parameter;
    const juce::String name;
    juce::ParameterAttachment attachment;
};

class KeyboardView final : public juce::Component {
public:
    explicit KeyboardView(NoteProcessor& p) : processor(p) {}
    void tick();
    void paint(juce::Graphics&) override;
private:
    static constexpr int low = 24, high = 108; // C1 to C8
    NoteProcessor& processor;
    std::array<bool, 128> lit {};
    std::optional<notes::Scale> key;
    bool on = false;
};

class NoteEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit NoteEditor(NoteProcessor&);
    ~NoteEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { refresh(); }
    void refresh();
    void chooseKey();
    void show(ModuleView::Module);
    void choosePreset();
    juce::Rectangle<int> mainPanel() const { return getLocalBounds().withTrimmedTop(68).withTrimmedBottom(146).reduced(14, 0); }
    NoteProcessor& notes;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    Switch arp { "Arpeggio" }, scale { "Scale" };
    juce::ComboBox order, rate, start, root, scaleName, how, source;
    juce::TextButton latch { "Latch" };
    ValueBar steps, octaves, swing, gate;
    std::array<juce::TextButton, StepGrid::laneCount> lanes;
    StepGrid grid;
    KeyboardView keyboard;
    ModuleView view;
    std::array<std::unique_ptr<Tab>, ModuleView::moduleCount> tabs;
    std::array<std::vector<juce::Component*>, ModuleView::moduleCount> pages; // the switch, the lists, then the bars
    Switch chance { "Chance" }, chord { "Chord" }, strum { "Strum" }, echo { "Echo" };
    juce::ComboBox who, preset, chordSteps, way, echoTime;
    ValueBar odds, vary, bars, invert, added, gap, fade, echoes, keep, echoShift;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> switches;
    ModuleView::Module page = ModuleView::moduleCount;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> choices;
    juce::ButtonParameterAttachment arpLink, scaleLink, latchLink;
    bool presetsInScale = true;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NoteEditor)
};
