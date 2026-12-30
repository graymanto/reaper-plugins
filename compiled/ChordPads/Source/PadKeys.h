#pragma once
#include "Processor.h"
#include "../../Shared/Theme.h"

inline bool isBlack(int p) { const int n = p % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
inline juce::String keyName(int p) { return juce::MidiMessage::getMidiNoteName(p, true, true, 4); }

// What is dragged onto a key: a chord from another key, or a suggestion.
struct Carried { int from = -1; chords::Pad pad; };
juce::var pack(const Carried&);
std::optional<Carried> unpack(const juce::var&);
juce::ScaledImage chip(const juce::String& name); // the picture that follows the mouse

// Two octaves of large keys, with the chord that each one plays.
class PadKeys final : public juce::Component, public juce::DragAndDropTarget, public juce::SettableTooltipClient {
public:
    explicit PadKeys(PadProcessor&);
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { over(keyAt(e.getPosition())); }
    void mouseExit(const juce::MouseEvent&) override { over(-1); }
    juce::String getTooltip() override;
    bool isInterestedInDragSource(const SourceDetails& d) override { return unpack(d.description).has_value(); }
    void itemDragMove(const SourceDetails& d) override { aim(keyAt(d.localPosition)); }
    void itemDragExit(const SourceDetails&) override { aim(-1); }
    void itemDropped(const SourceDetails&) override;
    juce::Rectangle<float> area(int key) const;
    int keyAt(juce::Point<int>) const;
    std::function<void()> onSelect;
    static constexpr int shown = 24;
private:
    void over(int k) { if (hovered != k) { hovered = k; repaint(); } }
    void aim(int k) { if (target != k) { target = k; repaint(); } }
    void menu(int key);
    PadProcessor& pads;
    std::optional<chords::Pad> copied;
    int hovered = -1, target = -1, playing = -1, seen = -1, learning = -1, seenFirst = -1, seenSet = -1, seenSelected = -1, seenTranspose = 0;
    std::optional<notes::Scale> key;
    bool on = true;
};
