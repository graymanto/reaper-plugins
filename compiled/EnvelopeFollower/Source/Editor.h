#pragma once
#include "LevelView.h"
#include "TargetList.h"
#include "../../Shared/Controls.h"
#include "../../Shared/Picker.h"

class EnvelopeEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit EnvelopeEditor(EnvelopeProcessor&);
    ~EnvelopeEditor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { refresh(); }
    void refresh();
    void chooseSource();
    void listenTo(const juce::String& guid);
    void openPicker();
    EnvelopeProcessor& processor_;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    theme::Switch power { "On" };
    juce::TextButton source, mode;
    LevelView levels;
    theme::ValueBar lowCut, highCut, attack, hold, release;
    TargetList targets;
    Picker picker;
    juce::ButtonParameterAttachment powerLink;
    juce::String message, shown;
    juce::uint32 messageUntil = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EnvelopeEditor)
};
