#pragma once
#include "Processor.h"
#include "../../Shared/Controls.h"

// The effects that the MIDI passes on its way here. Click one to open it.
class ChainView final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit ChainView(WriterProcessor& p) : writer(p) { setTooltip(" "); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover(at(e.getPosition())); }
    void mouseExit(const juce::MouseEvent&) override { hover(-1); }
    juce::String getTooltip() override;
private:
    struct Chip { juce::Rectangle<int> area; int effect; }; // effect: its number, or -1 for the writer, or -2 for those without room
    std::vector<Chip> chips() const;
    int at(juce::Point<int>) const;
    void hover(int n) { if (n != hovered) { hovered = n; repaint(); } }
    WriterProcessor& writer;
    int hovered = -1;
};

// What goes in and what comes out, as notes.
class NotesView final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit NotesView(WriterProcessor& p) : writer(p) { setTooltip(" "); }
    void paint(juce::Graphics&) override;
    void tick();
    juce::String getTooltip() override;
private:
    static constexpr int ruler = 18;
    float xOf(double beat) const;
    WriterProcessor& writer;
    int drawnX = -1;
};

class WriterEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit WriterEditor(WriterProcessor&);
    ~WriterEditor() override { stopTimer(); setLookAndFeel(nullptr); }
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh();
    void say(const WriterLink::Outcome&);
private:
    void timerCallback() override { if (--wait <= 0) { wait = 6; writer.look(); } refresh(); }
    juce::Rectangle<int> chainArea() const { return getLocalBounds().withTrimmedTop(68).withHeight(58).reduced(14, 0); }
    juce::Rectangle<int> notesArea() const { return getLocalBounds().withTrimmedTop(68 + 58 + 10).withTrimmedBottom(12 + 58 + 10).reduced(14, 0); }
    juce::Rectangle<int> bottom() const { return getLocalBounds().withTrimmedBottom(12).removeFromBottom(58).reduced(14, 0); }
    juce::Rectangle<int> caption() const { return notesArea().reduced(14, 0).withTrimmedTop(8).withHeight(22); }
    juce::String advice(bool& warn) const;
    void set(juce::RangedAudioParameter& p, float value) { p.beginChangeGesture(); p.setValueNotifyingHost(value); p.endChangeGesture(); wait = 0; }
    WriterProcessor& writer;
    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    ChainView chain; NotesView notes;
    theme::Segments source, place;
    theme::Switch ring { "Let it ring" };
    juce::TextButton preview { "Preview" }, write { "Write" }, clear { "Clear" };
    juce::String message; bool messageGood = true; juce::uint32 messageUntil = 0;
    int wait = 0, seen = -1;
};
