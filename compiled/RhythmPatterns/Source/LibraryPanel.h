#pragma once
#include "PatternGrid.h"

// Every pattern there is to start from, each drawn small. A click puts one in the chosen place.
class LibraryPanel final : public juce::Component {
public:
    explicit LibraryPanel(RhythmProcessor&);
    void resized() override;
    void reload();                                  // after saving one
    void tick() { if (line != processor.isLine()) showStyles(); }
    std::function<void()> onSave;
    std::function<void(const juce::String&)> onProblem;
    struct Entry { juce::String name; rhythm::Pattern pattern; juce::File file; };
    void use(const Entry&);
    const std::vector<Entry>& shown() const { return entries; }
    juce::ComboBox style;
private:
    struct List final : juce::Component, juce::SettableTooltipClient {
        explicit List(LibraryPanel& o) : owner(o) { setTooltip(" "); }
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent& e) override { hover(e.y / high); }
        void mouseExit(const juce::MouseEvent&) override { hover(-1); }
        juce::String getTooltip() override;
        void hover(int n) { if (n != hovered) { hovered = n; repaint(); } }
        LibraryPanel& owner; int hovered = -1;
    };
    static constexpr int high = 46;
    void fill();
    void showStyles();                                   // the styles for this mode
    bool line = false;
    RhythmProcessor& processor;
    juce::TextButton save { "Save..." };
    juce::Viewport view;
    List list { *this };
    std::vector<Entry> entries;
    juce::StringArray styles;
};
void drawSmall(juce::Graphics&, juce::Rectangle<float>, const rhythm::Pattern&, float alpha);
