#pragma once
#include "Theme.h"

// A searchable list to tick several things in, shown over the rest of the editor. With groups, such as the effects
// the parameters belong to, there is a list of those beside it to look inside just one.
class Picker final : public juce::Component {
public:
    struct Row { juce::String number, title, detail, reason; bool chosen = false; int group = -1; }; // a reason means it can't be chosen
    struct Group { juce::String section, number, name; juce::Colour colour; }; // rows and sections have to be together, in order
    struct Request {
        juce::String title, subtitle, hint, verb, noun; // the button reads "verb 3 noun"
        std::vector<Row> rows;
        int room = 0;
        std::function<void(const std::vector<int>&)> done; // indexes into rows
        std::vector<Group> groups;
        int group = -1;                                     // the one to open, or -1 for everything
    };
    Picker();
    void open(Request);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    std::function<void()> onClose;

    // For tests: where a row or a group is, if it's listed
    juce::Point<int> spotOf(int row);
    juce::Point<int> spotOfGroup(int group);
private:
    class List final : public juce::Component {
    public:
        explicit List(Picker& p) : owner(p) {}
        void paint(juce::Graphics&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent& e) override { hover = e.y; repaint(); }
        void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
        Picker& owner;
        int hover = -1;
    };
    class Side final : public juce::Component {
    public:
        explicit Side(Picker& p) : owner(p) {}
        void paint(juce::Graphics&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent& e) override { hover = e.y; repaint(); }
        void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
        Picker& owner;
        int hover = -1;
    };
    struct Line { int y = 0, height = 0, row = -1, group = -1; }; // a row, or a group's heading
    struct Entry { int y = 0, height = 0, group = -2; juce::String section; }; // a group, -1 for everything, or a section's heading
    static constexpr int rowHeight = 44, headingHeight = 34;
    Request request;
    std::vector<Line> lines;
    std::vector<Entry> entries;
    std::vector<int> matches; // in each group
    int group = -1;
    juce::Rectangle<int> card;
    juce::TextEditor search;
    juce::Viewport viewport, sideView;
    List list { *this };
    Side side { *this };
    juce::TextButton cancel { "Cancel" }, add;
    bool grouped() const { return request.groups.size() > 1; }
    void look(int group);
    void filter();
    void close();
    void commit();
    int chosen(int group = -1) const;
    int lineAt(int y) const;
};
