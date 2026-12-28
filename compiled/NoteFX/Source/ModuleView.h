#pragma once
#include "StepGrid.h"

// The picture in the middle of the window for every module but the arpeggio. Chance and chord are edited in it.
class ModuleView final : public juce::Component, public juce::SettableTooltipClient {
public:
    enum Module { chance, chord, arpeggio, strum, echo, moduleCount };
    explicit ModuleView(NoteProcessor& p) : notes(p) {}
    void show(Module);
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { setHover(columnAt(e.x)); }
    void mouseExit(const juce::MouseEvent&) override { setHover(-1); }
private:
    int columns() const;
    int columnAt(int x) const;
    juce::Rectangle<float> column(int) const;
    void setHover(int);
    void drag(int y);
    void paintChance(juce::Graphics&) const;
    void paintChord(juce::Graphics&) const;
    void paintNotes(juce::Graphics&) const;
    NoteProcessor& notes;
    Module module = chance;
    int hover = -1, held = -1;
    std::vector<int> shown;
};
