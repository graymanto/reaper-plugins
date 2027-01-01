#pragma once
#include "PadKeys.h"
#include "../../Shared/Controls.h"

// Everything about the chord on the chosen key.
class ChordPanel final : public juce::Component {
public:
    explicit ChordPanel(PadProcessor&);
    void tick();
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    // A small labelled button that hears its chord while it's pressed
    struct Chip final : juce::Component, juce::SettableTooltipClient {
        void paint(juce::Graphics& g) override { theme::drawPill(g, getLocalBounds(), name, lit, theme::accent, theme::accentDark, isMouseOver()); }
        void mouseEnter(const juce::MouseEvent&) override { repaint(); }
        void mouseExit(const juce::MouseEvent&) override { repaint(); }
        void mouseDown(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu()) down(); }
        void mouseUp(const juce::MouseEvent&) override { up(); }
        void set(const juce::String& n, bool l) { if (n != name || l != lit) { name = n; lit = l; repaint(); } }
        juce::String name; bool lit = false;
        std::function<void()> down, up;
    };
    void apply(const std::function<void(chords::Pad&)>&, bool listen);
    static constexpr int aside = 64; // for the name of a row
    PadProcessor& pads;
    std::array<Chip, 12> roots;
    std::array<Chip, chords::typeCount> kinds;
    theme::Segments voicing, inversion, octave;
    juce::ComboBox bass;
    juce::TextButton learn { "Learn" }, remove { "Remove" };
    juce::String title, about;
    int seenChange = -1;
    chords::Settings seen;
    std::optional<notes::Scale> seenKey;
    int seenPad = -1, seenSet = -1, seenLearn = -2;
};

// Chords that go well after the chosen one.
class NextList final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit NextList(PadProcessor& p) : pads(p) { setTooltip(" "); }
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { pads.hush(); }
    void mouseMove(const juce::MouseEvent& e) override { hover(e.getPosition()); }
    void mouseExit(const juce::MouseEvent&) override { hover({ -1, -1 }); }
    juce::String getTooltip() override;
    static constexpr int top = 30, high = 25;
private:
    int rowAt(juce::Point<int> p) const { const int n = (p.y - top) / high; return p.y >= top && p.x >= 0 && n < rows() ? n : -1; }
    int rows() const { return juce::jmin(int(list.size()), juce::jmax(0, (getHeight() - top) / high)); }
    bool onPlus(juce::Point<int> p) const { return p.x >= getWidth() - 28; }
    void hover(juce::Point<int> p) { const int r = rowAt(p); const bool plus = r >= 0 && onPlus(p); if (r != hovered || plus != overPlus) { hovered = r; overPlus = plus; repaint(); } }
    int free() const; // the next white key without a chord, or -1
    PadProcessor& pads;
    std::vector<chords::Suggestion> list;
    juce::String after;
    notes::Scale key;
    int hovered = -1, pressed = -1, seenChange = -1, seenPad = -1, seenSet = -1;
    bool overPlus = false;
};

// A small keyboard with the notes of the chosen chord, and those that sound.
class NoteKeys final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit NoteKeys(PadProcessor& p) : pads(p) { setTooltip("The notes of the chosen chord, and the ones that sound now.\nClick a note to add it to the chord or take it out."); }
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { pads.hush(); }
private:
    static constexpr int low = 24, high = 96; // C1 to C7
    juce::Rectangle<float> area(int) const;
    PadProcessor& pads;
    std::array<bool, 128> lit {};
    chords::Notes chord;
    int centre = -1;
};
