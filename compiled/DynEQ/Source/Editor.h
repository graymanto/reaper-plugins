#pragma once
#include "BandPanel.h"

class DynEqEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit DynEqEditor(DynEqProcessor&);
    ~DynEqEditor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    void update();
    void makeRoom(int input, const juce::String& name); // starts listening to both
private:
    void timerCallback() override { update(); }
    void chooseRoom();
    void finishRoom();
    void stopRoom();
    void chooseLookAhead();
    DynEqProcessor& processor_;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    theme::Switch power { "On" };
    juce::TextButton room { "Make room" }, ahead;
    theme::ValueBar output;
    Graph graph;
    BandPanel panel;
    juce::ButtonParameterAttachment powerLink;
    eq::Room listening;
    int roomInput = -1, ticks = 0;
    juce::String roomName;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DynEqEditor)
};
