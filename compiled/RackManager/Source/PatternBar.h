#pragma once
#include "Processor.h"
#include "Theme.h"

// Tabs for the patterns, above the lanes. The bright tab is open for editing; the triangle marks
// the one playing, and a pulsing outline the one waiting for the next bar.
class PatternBar final : public juce::Component, public juce::TooltipClient {
public:
    explicit PatternBar(RackProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    void tick();
    std::function<void()> onOpen; // another pattern is showing
    static constexpr int height = 32;
private:
    RackProcessor& processor;
    juce::TextButton follow { "Follow" };
    juce::ComboBox timing;
    std::unique_ptr<juce::TextEditor> renaming;

    std::vector<int> numbers() const;
    int tabWidth() const;
    juce::Rectangle<int> tab(int position) const { return { position * tabWidth(), 0, tabWidth() - 4, height }; }
    juce::Rectangle<int> plus() const { return { processor.sequence().patternCount() * tabWidth(), 0, height, height }; }
    int numberAt(juce::Point<int>) const; // -1 if there's no tab there
    void open(int number);
    void add(bool copy);
    void showMenu(int number);
    void rename(int number);
    void finishRename(bool keep);
};
