#pragma once
#include "ChordPanel.h"
#include "../../Shared/SavePrompt.h"

// Eight sets of chords, such as one for the verse and one for the chorus.
class SetTabs final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit SetTabs(PadProcessor& p) : pads(p) { setTooltip(" "); }
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover(at(e.x)); }
    void mouseExit(const juce::MouseEvent&) override { hover(-1); }
    juce::String getTooltip() override;
    std::function<void(int)> onRename;
private:
    juce::Rectangle<int> area(int) const;
    int at(int x) const { for (int i = 0; i < chords::setCount; ++i) if (area(i).contains(x, 5)) return i; return -1; }
    void hover(int n) { if (n != hovered) { hovered = n; repaint(); } }
    PadProcessor& pads;
    int hovered = -1, seen = -1, seenSet = -1;
};

class PadEditor final : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer {
public:
    explicit PadEditor(PadProcessor&);
    ~PadEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh();
private:
    void timerCallback() override { refresh(); }
    void chooseKey();
    void showSets();
    void put(const chords::Progression&);
    void saveSet();
    void shift(int octaves) { pads.first = juce::jlimit(0, 96, pads.first + octaves * 12); refresh(); }
    void say(const juce::String& words, bool good) { message = words; messageGood = good; messageUntil = juce::Time::getMillisecondCounter() + 7000; repaint(); }
    juce::Rectangle<int> keysPanel() const { return getLocalBounds().withTrimmedTop(68).withTrimmedBottom(12 + 104 + 10 + 250 + 10).reduced(14, 0); }
    juce::Rectangle<int> middle() const { return getLocalBounds().withTrimmedBottom(12 + 104 + 10).removeFromBottom(250).reduced(14, 0); }
    juce::Rectangle<int> chordArea() const { return middle().withTrimmedRight(332); }
    juce::Rectangle<int> nextArea() const { return middle().removeFromRight(322); }
    juce::Rectangle<int> bottom() const { return getLocalBounds().withTrimmedBottom(12).removeFromBottom(104).reduced(14, 0); }
    PadProcessor& pads;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    SetTabs tabs;
    PadKeys keys;
    ChordPanel chord;
    NextList next;
    NoteKeys small;
    theme::Switch on { "Chords" }, still { "Keep hands still" };
    juce::TextButton sets { "Chord sets" }, write { "Write" }, down { "<" }, up { ">" };
    juce::ComboBox source, root, scaleName, lasts, others;
    theme::ValueBar centre, transpose;
    juce::ButtonParameterAttachment onLink, stillLink;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> choices;
    SavePrompt prompt;
    juce::String message;
    bool messageGood = true;
    juce::uint32 messageUntil = 0;
    int shownFirst = -1;
    bool onTrack = false;
};
