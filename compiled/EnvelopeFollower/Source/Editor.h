#pragma once
#include "LevelView.h"
#include "Processor.h"
#include "../../Shared/Controls.h"
#include "../../Shared/Picker.h"
#include "../../Shared/RangeList.h"

class EnvelopeEditor final : public juce::AudioProcessorEditor, private juce::Timer, private RangeList::Owner {
public:
    explicit EnvelopeEditor(EnvelopeProcessor&);
    ~EnvelopeEditor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { update(); }
    void update();
    ReaperLink& rangeLink() override { return processor_.link; }
    std::vector<RangeList::Row> ranges() override;
    unsigned rangesRevision() override { return processor_.revision(); }
    void previewRange(const RangeList::Row& r) override { processor_.preview(with(r)); }
    void setRange(const RangeList::Row& r, const juce::String& name) override { processor_.apply(with(r), name); }
    void removeRange(int id) override;
    void reconnectRange(int id) override { processor_.reconnect(id); }
    bool mapRange(const std::string& guid, int parameter) override;
    void refresh() override { processor_.refreshHost(); }
    env::Targets with(const RangeList::Row&) const;
    void chooseSource();
    void listenTo(const juce::String& guid);
    void openPicker() override;
    EnvelopeProcessor& processor_;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    theme::Switch power { "On" };
    juce::TextButton source, mode;
    LevelView levels;
    theme::ValueBar lowCut, highCut, attack, hold, release;
    RangeList targets;
    Picker picker;
    juce::ButtonParameterAttachment powerLink;
    juce::String message, shown;
    juce::uint32 messageUntil = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EnvelopeEditor)
};
