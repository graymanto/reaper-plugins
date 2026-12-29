#pragma once
#include "Processor.h"
#include "../../Shared/Controls.h"

// A keyboard to choose the notes a groove applies to. Notes light up as they arrive.
class NoteKeys final : public juce::Component, public juce::TooltipClient {
public:
    explicit NoteKeys(GrooveProcessor& p) : processor(p) {}
    void tick(const std::bitset<128>& heard);
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent& e) override { const int n = noteAt(e.position); if (n != hover) { hover = n; repaint(); } }
    void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    juce::String getTooltip() override { return "Click the notes to change, or drag across several.\nNotes light up as they play."; }
private:
    static constexpr int low = 21, high = 108;
    static bool black(int pitch) { return (0b010101001010 >> pitch % 12 & 1) != 0; }
    juce::Rectangle<float> key(int pitch) const;
    int noteAt(juce::Point<float>) const;
    GrooveProcessor& processor;
    std::bitset<128> seen;
    std::array<int, 128> glow {};
    int hover = -1;
    bool dragging = false, turnOn = true;
};

class NotePicker final : public juce::Component {
public:
    explicit NotePicker(GrooveProcessor&);
    void tick();
    void close() { learn.setToggleState(false, juce::dontSendNotification); }
    bool onlyChosen() const { return takeThese.getToggleState(); }
    void resized() override;
    void paint(juce::Graphics&) override;
    static juce::String describe(const groove::Filter&);
private:
    GrooveProcessor& processor;
    juce::ComboBox channel;
    juce::TextButton learn { "Learn" }, everything { "All notes" }, takeThese { "Take only these" };
    NoteKeys keys;
    juce::String hint;
    juce::Rectangle<int> hintArea;
};
