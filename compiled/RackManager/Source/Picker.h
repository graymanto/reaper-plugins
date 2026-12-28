#pragma once
#include "../../Shared/Theme.h"

// A searchable list to tick several things in, shown over the rest of the editor.
class Picker final : public juce::Component {
public:
    struct Row { juce::String number, title, detail, reason; bool chosen = false; }; // a reason means it can't be chosen
    struct Request {
        juce::String title, subtitle, hint, verb, noun; // the button reads "verb 3 noun"
        std::vector<Row> rows;
        int room = 0;
        std::function<void(const std::vector<int>&)> done; // indexes into rows
    };
    Picker();
    void open(Request);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    std::function<void()> onClose;
private:
    class List final : public juce::Component {
    public:
        explicit List(Picker& p) : owner(p) {}
        void paint(juce::Graphics&) override;
        void mouseUp(const juce::MouseEvent&) override;
        Picker& owner;
    };
    static constexpr int rowHeight = 44;
    Request request;
    std::vector<int> visible;
    juce::Rectangle<int> card;
    juce::TextEditor search;
    juce::Viewport viewport;
    List list { *this };
    juce::TextButton cancel { "Cancel" }, add;
    void filter();
    void close();
    void commit();
    int chosen() const;
};
