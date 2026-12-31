#pragma once
#include "Processor.h"
#include "../../Shared/Controls.h"

inline juce::Colour rowColour(int row, bool line) { if (line) return row == rhythm::note ? theme::accent : row > rhythm::note ? theme::lanes[1] : theme::lanes[2]; return row == rhythm::all ? theme::accent : row >= rhythm::octave ? theme::lanes[1] : theme::lanes[2]; }

// The chosen pattern: a row for every note, then the strokes, if it is for chords, and how hard each step is played.
class PatternGrid final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit PatternGrid(RhythmProcessor& p) : processor(p) { setTooltip(" "); setWantsKeyboardFocus(false); }
    void tick();
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hovered = {}; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    juce::Rectangle<float> cell(int row, int step) const; // rows, then strokes, then levels
    static constexpr int strokes = rhythm::rowCount, levels = rhythm::rowCount + 1;
private:
    struct Place { int row = -1, step = -1; bool edge = false; bool operator==(const Place&) const = default; };
    Place at(juce::Point<int>) const;
    int stepAt(int x) const;
    void menu(const Place&);
    static constexpr int side = 104;
    RhythmProcessor& processor;
    enum class Drag { none, press, length, move, level } drag = Drag::none;
    Place hovered, from;
    rhythm::Pattern before, now;
    bool changed = false;
    int seen = -1, seenNumber = -1, playing = -1;
    bool guitar = false; rhythm::Voices voices;
};
