#pragma once
#include "Views.h"
#include "../../Shared/Controls.h"
#include "../../Shared/Picker.h"
#include "../../Shared/RangeList.h"

class HubEditor final : public juce::AudioProcessorEditor, private juce::Timer, public Workbench, private RangeList::Owner {
public:
    explicit HubEditor(HubProcessor&);
    ~HubEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    void choose(int slot) { select(slot); }
    enum Page { shaping, routing, gating };
    void showPage(int);
    void showGates(bool on) { showPage(on ? gating : shaping); }
    void showTypes();
    void showWaves();
    void update();
private:
    void timerCallback() override { update(); }
    void changed() override;
    void select(int slot) override;
    void pickFor(int slot, bool second, const std::string& fx) override;
    void openShape() override { showPage(shaping); }
    void build();                       // the controls for the chosen modulator
    juce::String signature() const;     // changes when different controls are needed
    void bar(const juce::String& name, const juce::String& tip, theme::NumberBar::Value);
    void scale(const juce::String& name, const juce::String& tip, double hub::Modulator::* field, double low, double high, double centre, double start, juce::String (*say)(double));
    void whole(const juce::String& name, const juce::String& tip, int hub::Modulator::* field, int low, int high, int start, std::function<juce::String(int)> say);
    void chooseSource();
    void chooseGrid();
    void rename(const juce::String& title, const juce::String& now, std::function<void(const std::string&)>);
    void showMenu();
    void addModulator(hub::Type, std::function<void(hub::Modulator&)>);
    void say(const juce::String&);

    // The list of what the chosen modulator moves
    ReaperLink& rangeLink() override { return plugin.link; }
    std::vector<RangeList::Row> ranges() override;
    unsigned rangesRevision() override { return plugin.revision(); }
    juce::String say(const RangeList::Row&, double) override;
    void previewRange(const RangeList::Row& r) override { setRow(r, {}, false); }
    void setRange(const RangeList::Row& r, const juce::String& name) override { setRow(r, name, true); }
    void removeRange(int) override;
    void reconnectRange(int id) override { if (const auto* r = routeOf(id)) plugin.reconnect(r->output); }
    const hub::Route* routeOf(int id) const;
    bool mapRange(const std::string& guid, int parameter) override;
    void openPicker() override { pickFor(plugin.selected, second, {}); }
    void addToMenu(const RangeList::Row&, juce::PopupMenu&) override;
    void refresh() override { plugin.refreshHost(); }
    void setRow(const RangeList::Row&, const juce::String& name, bool done);

    theme::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    theme::Switch power { "On" };
    juce::ButtonParameterAttachment powerLink;
    SceneBar scenes { *this };
    juce::TextButton menu;
    RackView rack { *this };
    theme::Segments pages;
    ShapeView shape { *this };
    SignalView signal { *this };
    GateView gates { *this };
    RouteView routes { *this, *this };
    RangeList list;
    Picker picker;
    Tiles tiles;
    std::vector<std::unique_ptr<juce::Component>> tools, bars; // above and below the picture
    std::unique_ptr<juce::TextButton> source;
    juce::ComboBox gateLength, gateGrid;
    std::unique_ptr<theme::NumberBar> gateFade;
    std::unique_ptr<juce::TextEditor> renaming;
    std::function<void(const std::string&)> renamed;
    juce::String built, message;
    juce::uint32 messageUntil = 0;
    unsigned seen = ~0u;
    int shownNumber = -1, page = shaping;
    bool stale = true, learnController = false, second = false;
    int controllerBefore = -1;
    juce::Rectangle<int> panel, renameCard;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HubEditor)
};
