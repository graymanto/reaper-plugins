#pragma once
#include "Theme.h"

// Asks for a name to save under, over the rest of the editor.
class SavePrompt final : public juce::Component {
public:
    struct Words { juce::String title, about, where, taken, extension; }; // without an extension, any name will do
    explicit SavePrompt(Words);
    Words words;
    void open(const juce::String& name, const juce::File& folder, std::function<void(const juce::String&)> done);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    std::function<void()> onClose;
private:
    juce::File folder;
    std::function<void(const juce::String&)> done;
    juce::Rectangle<int> card;
    juce::TextEditor name;
    juce::TextButton cancel { "Cancel" }, save { "Save" };
    bool replaces = false;
    juce::String fileName() const;
    void check();
    void close();
    void commit();
};
