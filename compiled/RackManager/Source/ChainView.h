#pragma once
#include "Processor.h"
#include "../../Shared/Theme.h"

// Parallel chains as a row of cards, with one slider that blends along them.
class ChainStrip final : public juce::Component, public juce::TooltipClient {
public:
    explicit ChainStrip(RackProcessor&);
    ~ChainStrip() override { endDrag(); }
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    void tick();
    std::function<void()> onPick; // choose effects to make into a chain
    static constexpr int height = 92;
private:
    static constexpr int cardHeight = 50, controls = 188;
    RackProcessor& processor;
    juce::ComboBox source, fade;
    juce::TextButton add { "+ Add chain" }, fix { "Put side by side" };
    std::unique_ptr<juce::TextEditor> renaming;
    bool dragging = false;
    rack::Sequence before; // while dragging a pattern's own blend

    const std::vector<rack::Chain>& chains() const { return processor.sequence().chains; }
    int room() const { return getWidth() - controls - 124; }
    juce::Rectangle<int> card(int index) const;
    juce::Rectangle<int> dots(int index) const { return card(index).removeFromRight(24); }
    int cardAt(juce::Point<int>) const;
    float xOf(double position) const;
    double positionAt(float x) const;
    void set(double position); // through whatever moves the blend
    void begin();
    void endDrag();
    void change(int number, const juce::String& name, const std::function<void(rack::Chain&)>&);
    void showAddMenu();
    void showMenu(int index);
    void rename(int index);
    void finishRename(bool keep);
};
