#pragma once
#include "GrooveView.h"
#include "NotePicker.h"

class GrooveEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit GrooveEditor(GrooveProcessor&);
    ~GrooveEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { refresh(); }
    void refresh();
    void chooseGroove();
    void rename();
    void say(const juce::String&);
    juce::Rectangle<int> mainPanel() const { return getLocalBounds().withTrimmedTop(68).withTrimmedBottom(14).reduced(14, 0); }
    GrooveProcessor& processor_;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    theme::Switch power { "Groove" };
    juce::TextButton previous, name, next, take { "Take from item" }, share { "Shared" }, applies;
    NotePicker picker;
    juce::ComboBox grid, length;
    juce::Label title;                 // while renaming
    GrooveView view;
    theme::ValueBar timing, velocity, quantize, random;
    juce::ButtonParameterAttachment powerLink;
    juce::String status, message;
    juce::uint32 messageUntil = 0;
    juce::Rectangle<int> statusArea;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrooveEditor)
};
