#pragma once
#include "LibraryPanel.h"
#include "../../Shared/SavePrompt.h"

// Eight patterns, each drawn small.
class PatternTabs final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit PatternTabs(RhythmProcessor& p) : processor(p) { setTooltip(" "); }
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover(at(e.x)); }
    void mouseExit(const juce::MouseEvent&) override { hover(-1); }
    juce::String getTooltip() override;
    juce::Rectangle<int> area(int) const;
    std::function<void(int)> onRename;
private:
    int at(int x) const { for (int i = 0; i < rhythm::patternCount; ++i) if (area(i).contains(x, 5)) return i; return -1; }
    void hover(int n) { if (n != hovered) { hovered = n; repaint(); } }
    RhythmProcessor& processor;
    int hovered = -1, seen = -1, seenNumber = -1, seenPlaying = -1;
};

class RhythmEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit RhythmEditor(RhythmProcessor&);
    ~RhythmEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh();
private:
    void timerCallback() override { refresh(); }
    void more();
    void suit(bool line);                       // the words and settings for one note, or for chords
    void save();
    void say(const juce::String& words, bool good) { message = words; messageGood = good; messageUntil = juce::Time::getMillisecondCounter() + 7000; repaint(); }
    juce::Rectangle<int> body() const { return getLocalBounds().withTrimmedTop(66).withTrimmedBottom(12 + 92 + 10).reduced(14, 0); }
    juce::Rectangle<int> main() const { return body().withTrimmedRight(258); }
    juce::Rectangle<int> side() const { return body().removeFromRight(248); }
    juce::Rectangle<int> bottom() const { return getLocalBounds().withTrimmedBottom(12).removeFromBottom(92).reduced(14, 0); }
    RhythmProcessor& rhythms;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    PatternTabs tabs;
    PatternGrid grid;
    LibraryPanel library;
    theme::Switch on { "Patterns" };
    juce::TextButton hear { "Try it" }, write { "Write" }, dots { "..." };
    juce::ComboBox length, rate, sound, lasts, start, fillEvery, fill, keys, channel, steps, from;
    theme::ValueBar strum, swing, human, bass, octave, noteLength;
    theme::Segments mode;
    juce::ButtonParameterAttachment onLink;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> choices;
    SavePrompt prompt;
    juce::String message, chordName, shownHint;
    juce::String hint() const {
        if (!rhythms.followsTrack()) return rhythms.isLine() ? "Play a note, or press Try it" : "Play a chord, or press Try it";
        return rhythms.hasChords() ? "Play the song, or press Try it" : "The Chords track is empty";
    }
    bool messageGood = true, seenFollows = false;
    juce::uint32 messageUntil = 0;
    int seen = -1, seenNumber = -1, seenLine = -1;
};
