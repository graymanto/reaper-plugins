#pragma once
#include "Pictures.h"
#include "../../Shared/Controls.h"
#include "../../Shared/RangeList.h"
#include <map>

// What the views need from the editor. Changes go to the open scene.
class Workbench {
public:
    virtual ~Workbench() = default;
    HubProcessor& plugin;
    explicit Workbench(HubProcessor& p) : plugin(p) {}
    int number() const { return pinned >= 0 && plugin.model().scene(pinned) ? pinned : plugin.openScene(); }
    const hub::Scene& scene() const { return *plugin.model().scene(number()); }
    const hub::Modulator* chosen() const { return scene().at(plugin.selected); }
    // Edits stay with the scene they began in, even if automation moves on.
    void pin() { pinned = plugin.openScene(); }
    void unpin() { pinned = -1; }
    void editScene(const juce::String& name, bool done, const std::function<void(hub::Scene&)>& f) {
        auto next = plugin.model();
        f(*next.scene(number()));
        if (done) plugin.apply(next, name); else plugin.preview(next);
        changed();
    }
    void edit(const juce::String& name, bool done, const std::function<void(hub::Modulator&)>& f) { editScene(name, done, [&](auto& s) { if (auto* m = s.at(plugin.selected)) f(*m); }); }
    virtual void changed() = 0;
    virtual void select(int slot) = 0;
    virtual void pickFor(int slot, bool second, const std::string& fx) = 0; // what else it should move. fx is the effect to look in, if any
    virtual void openShape() = 0;           // the chosen modulator's own page
    juce::String nameOf(const hub::Modulator& m) const { return pictures::nameOf(scene(), m); }
    // Where a route goes, such as "Cutoff" or "LFO 2's rate".
    juce::String placeOf(const hub::Route&) const;
    void setScales(int slot, int id, bool);
private:
    int pinned = -1;
};

// The curve or the steps of a shape, to draw on.
class ShapeView final : public juce::Component, public juce::TooltipClient {
public:
    explicit ShapeView(Workbench& b) : bench(b) { setWantsKeyboardFocus(true); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = { -1, -1 }; }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::String getTooltip() override;
    int grid = 16;          // divisions across, to snap to. 0 is off
    bool pencil = false;
private:
    enum class Gesture { none, point, bend, handle, draw, steps };
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced(14, 14); }
    juce::Point<float> pixel(double x, double y) const { const auto r = plot(); return { r.getX() + r.getWidth() * float(x), r.getBottom() - r.getHeight() * float(y) }; }
    juce::Point<double> value(juce::Point<float> p, bool snap) const;
    juce::Point<float> handle(const hub::Points&, int segment, int which) const;
    int pointAt(juce::Point<float>) const;
    int segmentAt(juce::Point<float>) const;
    void sketch(juce::Point<float>);
    void setSteps(juce::Point<float>);
    void showMenu(int point, int segment, juce::Point<float>);
    void set(hub::Points, bool done, const juce::String& name);
    Workbench& bench;
    Gesture gesture = Gesture::none;
    hub::Points before, now;
    std::vector<double> levels;
    int active = -1, whichHandle = 0, lit = -1;
    juce::Point<float> last, hover { -1, -1 };
};

// Everything that isn't a shape: what it has done lately, or its envelope, or something to hold.
class SignalView final : public juce::Component, public juce::TooltipClient {
public:
    explicit SignalView(Workbench& b) : bench(b) {}
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = 0; }
    juce::String getTooltip() override;
private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced(14, 14); }
    int partAt(juce::Point<float>) const; // 1 floor or attack, 2 ceiling or decay and sustain, 3 release, 4 the pad
    void movePad(const juce::MouseEvent&);
    Workbench& bench;
    int active = 0, hover = 0;
    hub::Modulator start;
};

// When each modulator gets through, drawn as blocks like Rack Manager's.
class GateView final : public juce::Component, public juce::TooltipClient {
public:
    explicit GateView(Workbench& b) : bench(b) {}
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = { -1, -1 }; }
    juce::String getTooltip() override;
private:
    enum class Gesture { none, paint, erase, resizeStart, resizeEnd, move };
    static constexpr int headerWidth = 210, rulerHeight = 40;
    int rowHeight() const;
    juce::Rectangle<int> row(int n) const { return { 0, rulerHeight + n * rowHeight(), getWidth(), rowHeight() }; }
    juce::Rectangle<int> pill(int n) const { return { headerWidth - 64, row(n).getCentreY() - 12, 52, 24 }; }
    int rowAt(int y) const;
    float xOf(double tick) const { return float(headerWidth) + float(tick / double(bench.scene().length)) * float(getWidth() - headerWidth); }
    double tickAt(float x) const { return double(x - float(headerWidth)) / std::max(1, getWidth() - headerWidth) * double(bench.scene().length); }
    seq::Tick step() const;
    int edgeAt(juce::Point<int>, int row, int& block) const;
    void cells(seq::Tick from, seq::Tick to, bool done);
    void change(const seq::Blocks&, bool done, const juce::String& name);
    void showMenu(int row);
    Workbench& bench;
    Gesture gesture = Gesture::none;
    seq::Blocks before, now;
    int slot = -1, block = -1;
    seq::Tick pressed = 0, lastCell = 0;
    bool moved = false;
    juce::Point<int> hover { -1, -1 };
};

// What moves what, as a picture to draw connections on. Signals run from left to right, and it lays itself out.
class RouteView final : public juce::Component, public juce::TooltipClient, private RangeList::Owner {
public:
    RouteView(Workbench&, RangeList::Owner& all);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = { -1, -1 }; }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    juce::String getTooltip() override;
    void tick();
    void settle() { arrange(true); }        // without gliding there

    // For tests: where things are
    juce::Point<float> portOf(int slot, bool second = false) const;
    juce::Point<float> fieldOf(int slot, hub::Field) const;
    juce::Point<float> socketOf(int output) const;
    juce::Point<float> middleOf(int slot, int id) const;
    int chosenWire() const { return wire; }
private:
    using Box = juce::Rectangle<float>;
    struct Node { int slot = 0; Box box; };
    struct Effect { std::string guid; juce::String number, name; bool missing = false; Box box; std::vector<int> outputs; };
    struct Wire { hub::Route route; int id = 0; bool loops = false; juce::Point<float> start, knot, end; juce::Path path; }; // knot is where others join it
    struct Drop { enum class Kind { none, own, field, socket, effect, wire, empty } kind = Kind::none; int slot = -1, id = -1, output = -1; hub::Field field = hub::Field::depth; std::string guid; Box box; };
    static constexpr int stripHeight = RangeList::rowHeight + 2;
    juce::Rectangle<int> canvas() const { return getLocalBounds().withTrimmedBottom(stripHeight + 10); }
    void arrange(bool now);
    void string();                          // the wires, between where everything is
    Box socket(const Effect&, size_t n) const;
    const Node* nodeAt(juce::Point<float>) const;
    const Wire* wireAt(juce::Point<float>, float reach, int notFrom = -1) const;
    const Wire* find(int slot, int id) const;
    float columnX(int n) const { return left + float(n) * pitch; }
    static std::vector<hub::Field> fieldsOf(const hub::Modulator&);
    Drop dropAt(juce::Point<float>) const;
    void finish(const Drop&);
    void choose(int slot, int id);
    void removeWire();
    void drawNode(juce::Graphics&, const Node&);
    void drawEffect(juce::Graphics&, const Effect&);

    // The chosen wire, as a list of one
    ReaperLink& rangeLink() override { return all.rangeLink(); }
    std::vector<RangeList::Row> ranges() override;
    unsigned rangesRevision() override { return all.rangesRevision(); }
    juce::String say(const RangeList::Row& r, double v) override { return all.say(r, v); }
    void previewRange(const RangeList::Row& r) override { all.previewRange(r); }
    void setRange(const RangeList::Row& r, const juce::String& name) override { all.setRange(r, name); }
    void removeRange(int id) override { all.removeRange(id); }
    void reconnectRange(int id) override { all.reconnectRange(id); }
    bool mapRange(const std::string&, int) override { return false; }
    void openPicker() override {}
    void addToMenu(const RangeList::Row& r, juce::PopupMenu& m) override { all.addToMenu(r, m); }
    void refresh() override { all.refresh(); }

    Workbench& bench;
    RangeList::Owner& all;
    RangeList strip;
    theme::Segments mode;
    juce::TextButton remove { "Remove" };
    std::vector<Node> nodes;
    std::vector<Effect> effects;
    std::vector<Wire> wires;
    std::map<std::pair<int, int>, std::vector<std::pair<int, float>>> lanes; // by slot and id: the columns a wire passes, and how high
    std::array<int, hub::maxModulators> column {};
    std::vector<std::pair<int, int>> looping; // the wires that go back to an earlier one
    float left = 0, pitch = 1, nodeWidth = 100, floorY = 0;
    std::map<std::string, Box> shown;       // where each thing is while it glides to its place
    int wire = -1;                          // the chosen one's id. It belongs to the chosen modulator
    int scrollY = 0, contentHeight = 0;
    int from = -1;                          // the slot being dragged from
    bool fromSecond = false, dragging = false;
    juce::Point<float> pointer;
    juce::Point<int> hover { -1, -1 };
};

// A card for each modulator, always moving, and one to add more.
class RackView final : public juce::Component, public juce::TooltipClient {
public:
    explicit RackView(Workbench& b) : bench(b) {}
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover = e.getPosition(); }
    void mouseExit(const juce::MouseEvent&) override { hover = { -1, -1 }; }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void resized() override { scroll(0); }
    juce::String getTooltip() override;
    std::function<void()> onAdd;
    std::function<void(int slot)> onRename;
    void showSelected();
    int cardWidth() const { return juce::jlimit(118, 184, (getWidth() + gap) / std::max(1, cards()) - gap); }
private:
    static constexpr int gap = 8;
    juce::Rectangle<int> card(int n) const { return { n * (cardWidth() + gap) - scrollX, 0, cardWidth(), getHeight() - 1 }; }
    juce::Rectangle<int> powerArea(int n) const { return { card(n).getRight() - 48, 8, 20, 20 }; }
    juce::Rectangle<int> menuArea(int n) const { return { card(n).getRight() - 26, 8, 20, 20 }; }
    int cards() const { return int(bench.scene().modulators.size()) + (bench.scene().modulators.size() < hub::maxModulators ? 1 : 0); }
    int cardAt(int x) const;
    void scroll(int by);
    void drawPreview(juce::Graphics&, juce::Rectangle<float>, const hub::Modulator&);
    void showMenu(int slot);
    Workbench& bench;
    int scrollX = 0;
    juce::Point<int> hover { -1, -1 };
};

// The scenes, and a line to slide along for a blend of two.
class SceneBar final : public juce::Component, public juce::TooltipClient {
public:
    explicit SceneBar(Workbench& b) : bench(b) {}
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover = e.getPosition(); }
    void mouseExit(const juce::MouseEvent&) override { hover = { -1, -1 }; }
    juce::String getTooltip() override;
    std::function<void(int number)> onRename;
private:
    const std::vector<hub::Scene>& all() const { return bench.plugin.model().scenes; }
    float chipWidth() const { return juce::jlimit(24.f, 86.f, (float(getWidth()) - 30) / float(all().size())); }
    juce::Rectangle<float> chip(int n) const { return { float(n) * chipWidth(), 0, chipWidth() - 4, float(getHeight()) - 11 }; }
    juce::Rectangle<float> plus() const { return { float(all().size()) * chipWidth(), 0, 26, float(getHeight()) - 11 }; }
    float markerX(double position) const;
    void slide(float x);
    void showMenu(int number);
    Workbench& bench;
    bool sliding = false;
    juce::Point<int> hover { -1, -1 };
};

// Tiles to choose one of, over the rest of the editor.
class Tiles final : public juce::Component, private juce::Timer {
public:
    struct Tile { juce::String group, title, words; std::function<void(juce::Graphics&, juce::Rectangle<float>, float time, juce::Colour)> draw; std::function<void()> choose; bool lit = false; };
    void open(juce::String title, std::vector<Tile>, int columns, juce::Point<int> size);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover = e.getPosition(); repaint(); }
    bool keyPressed(const juce::KeyPress&) override;
private:
    void timerCallback() override { repaint(); }
    void close() { stopTimer(); setVisible(false); }
    juce::String title;
    std::vector<Tile> tiles;
    std::vector<juce::Rectangle<int>> places;
    std::vector<std::pair<juce::String, int>> headings;
    int columns = 4;
    juce::Point<int> size { 180, 100 }, hover { -1, -1 };
    juce::Rectangle<int> card;
};
