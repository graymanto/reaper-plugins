#pragma once
#include "Range.h"
#include "ReaperLink.h"
#include "Theme.h"

// The parameters a plugin moves, with a range and curve for each. The plugin supplies the rows and keeps them.
class RangeList final : public juce::Component, public juce::TooltipClient {
public:
    struct Row {
        int id = 0;                     // fixed for the row's life
        std::string guid, fx, name;     // the effect's id, and what both are called
        int param = -1;                 // -1 for something that isn't an effect's parameter
        double from = 0, to = 1, curve = 0;
        double source = 0;              // where the row's own source is now, from 0 to 1
        double value = -1;              // where the parameter is, if something else moves it too
        ReaperLink::State state = ReaperLink::State::ok;
        juce::Colour colour;
        juce::String note;              // shown after the effect's name
    };
    struct Words { juce::String title, low, high, nothing, hint, elsewhere, taken; };
    class Owner {
    public:
        virtual ~Owner() = default;
        virtual ReaperLink& rangeLink() = 0;
        virtual std::vector<Row> ranges() = 0;
        virtual unsigned rangesRevision() = 0;                         // changes whenever anything does
        virtual juce::String say(const Row& row, double value) { return rangeLink().describe(row.guid, row.param, value); }
        virtual void previewRange(const Row&) = 0;                     // from, to and curve, while the mouse is down
        virtual void setRange(const Row&, const juce::String& name) = 0;
        virtual void removeRange(int id) = 0;
        virtual void reconnectRange(int) {}
        virtual bool mapRange(const std::string& guid, int parameter) = 0;
        virtual bool reachesElsewhere() { return false; }              // can it move a parameter in another chain?
        virtual bool mapElsewhere() { return false; }                  // the one the user moved last
        virtual bool present(const Row& r) { return rangeLink().find(r.guid) != nullptr; }
        virtual void openEffect(const Row& r) { rangeLink().open(r.guid); }
        virtual void openPicker() = 0;
        virtual void addToMenu(const Row&, juce::PopupMenu&) {}
        virtual void refresh() = 0;                                    // look at REAPER again
    };
    RangeList(Owner&, Words, bool bare = false); // bare has no title or buttons, only the rows
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = { -1, -1 }; }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;
    void tick();
    void setWords(Words next) { words = std::move(next); repaint(); }
    void setUsable(bool); // false while there is nothing to map for
    void stopLearning() { learn.setToggleState(false, juce::dontSendNotification); }
    void scrollToEnd() { scrollY = 1 << 20; rows = owner.ranges(); clampScroll(); repaint(); }
    static float rangeLeft(int width) { return float(std::max(std::min(190, width * 9 / 25), width * 3 / 10)); } // where the bars start
private:
    enum class Gesture { none, from, to, curve };
public:
    static constexpr int rowHeight = 58;
private:
    Owner& owner;
    const int headerHeight;
    Words words;
    std::vector<Row> rows;
    int scrollY = 0;
    Gesture gesture = Gesture::none;
    Row before, dragged;
    float grab = 0;
    juce::Point<int> hover { -1, -1 };
    ReaperLink::Touched touched;
    bool pending = false, elsewhere = false;
    unsigned revision = 0;
    int quiet = 0; // ticks to ignore, because a linked control settles a little after an undo
    juce::TextButton learn { "Learn" }, add { "+ Map parameters" };
    int rowY(int n) const { return headerHeight + n * rowHeight - scrollY; }
    juce::Rectangle<int> row(int n) const { return { 0, rowY(n), getWidth(), rowHeight }; }
    juce::Rectangle<float> rangeArea(int n) const;
    juce::Rectangle<int> curveArea(int n) const { const int w = getWidth() < 500 ? 46 : 62; return { getWidth() - 50 - w, rowY(n) + 8, w, rowHeight - 16 }; }
    juce::Rectangle<int> menuArea(int n) const { return { getWidth() - 38, row(n).getCentreY() - 12, 24, 24 }; }
    int rowAt(int y) const;
    Gesture gestureAt(juce::Point<int>, int n) const;
    void clampScroll();
    void change(const Row&, const juce::String& name, const std::function<void(Row&)>&);
    void showMenu(int n);
};
