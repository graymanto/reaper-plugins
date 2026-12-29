#include "Editor.h"
using namespace juce;
using namespace theme;

namespace { constexpr int lengths[] { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64 }; }

GrooveEditor::GrooveEditor(GrooveProcessor& p) : AudioProcessorEditor(p), processor_(p), picker(p), view(p),
    timing(*p.timing, "Timing", "How far notes move towards the groove"), velocity(*p.velocity, "Velocity", "How much of the groove's loud and quiet steps you hear"),
    quantize(*p.quantize, "Quantize", "Pulls notes to the grid before the groove moves them"), random(*p.random, "Random", "Small differences in timing and velocity, the same every time you play the song"),
    powerLink(*p.on, power) {
    setLookAndFeel(&look);
    power.setTooltip("Off, notes pass straight through");
    name.setTooltip("Choose a groove"); name.onClick = [this] { chooseGroove(); };
    previous.setButtonText(String::fromUTF8("\xe2\x80\xb9")); next.setButtonText(String::fromUTF8("\xe2\x80\xba"));
    const auto step = [this](int by) {
        std::vector<Project::Shared> list; for (auto& g : ::groove::builtIn()) list.push_back({ {}, g }); for (auto& s : processor_.project.all()) list.push_back(s);
        int at = by > 0 ? -1 : int(list.size());
        for (int i = 0; i < int(list.size()); ++i) if (list[size_t(i)].id == (processor_.shared() ? processor_.id() : String()) && list[size_t(i)].groove.name == processor_.groove().name) at = i;
        const auto& chosen = list[size_t((at + by + int(list.size())) % int(list.size()))];
        processor_.choose(chosen.groove, chosen.id); processor_.finishEdit("Choose groove", false); refresh();
    };
    previous.setTooltip("Previous groove"); next.setTooltip("Next groove"); previous.onClick = [step] { step(-1); }; next.onClick = [step] { step(1); };
    take.setTooltip("Makes a groove from the item selected in the arrangement: its notes, or the hits in its audio.\nEvery Groove Pool in the project can then use it.");
    take.onClick = [this] { const auto problem = processor_.take(picker.onlyChosen()); if (problem.isNotEmpty()) say(problem); refresh(); };
    share.setTooltip("Shared: a change here changes every track that uses this groove. It's kept in the project.\nOff: this track has its own copy.");
    share.onClick = [this] { if (!processor_.project.connected()) say("This needs REAPER"); processor_.share(!processor_.shared()); refresh(); };
    for (int i = 0; i < ::groove::gridCount; ++i) grid.addItem(::groove::grids[i].name, i + 1);
    grid.setTooltip("The length of a step. A groove taken from an item is worked out again."); grid.onChange = [this] { processor_.setGrid(grid.getSelectedId() - 1); refresh(); };
    for (int n : lengths) length.addItem(String(n) + (n == 1 ? " step" : " steps"), n);
    length.setTooltip("How long the groove is before it repeats"); length.onChange = [this] { if (const int n = length.getSelectedId(); n > 0 && n != processor_.groove().length) processor_.setLength(n); refresh(); };
    for (auto* c : std::initializer_list<Component*> { &power, &previous, &name, &next, &take, &share, &grid, &length, &view, &timing, &velocity, &quantize, &random }) addAndMakeVisible(c);
    applies.setTooltip("The notes this groove changes. Click to choose, such as only the hi-hats of a drum part.");
    applies.onClick = [this] { const bool open = !picker.isVisible(); if (!open) picker.close(); picker.setVisible(open); resized(); };
    addAndMakeVisible(applies); addChildComponent(picker); addChildComponent(title);
    title.setFont(font(13.5f)); title.setJustificationType(Justification::centred); title.setColour(Label::backgroundWhenEditingColourId, canvas); title.setColour(Label::textWhenEditingColourId, theme::text);
    title.onEditorHide = [this] {
        title.setVisible(false); name.setVisible(true);
        auto g = processor_.groove(); g.name = title.getText().trim().toStdString();
        if (!g.name.empty() && g.name != processor_.groove().name) { processor_.setGroove(g); processor_.finishEdit("Rename groove"); }
        refresh();
    };
    setResizable(true, true);
    setResizeLimits(700, 380, 1600, 900);
    setSize(860, 420);
    refresh();
    startTimerHz(30);
}
GrooveEditor::~GrooveEditor() { stopTimer(); title.onEditorHide = nullptr; setLookAndFeel(nullptr); }

void GrooveEditor::say(const String& what) { message = what; messageUntil = Time::getMillisecondCounter() + 5000; repaint(statusArea); }

void GrooveEditor::chooseGroove() {
    PopupMenu m;
    const auto& now = processor_.groove();
    m.addSectionHeader("Built in");
    for (auto& g : ::groove::builtIn()) m.addItem(utf8(g.name), true, !processor_.shared() && now == g, [this, g] { processor_.choose(g); processor_.finishEdit("Choose groove", false); refresh(); });
    const auto pool = processor_.project.all();
    m.addSectionHeader("In this project");
    if (pool.empty()) m.addItem("None yet. Take one from an item, or share this one.", false, false, nullptr);
    for (auto& s : pool) m.addItem(utf8(s.groove.name), true, processor_.shared() && s.id == processor_.id(), [this, s] { processor_.choose(s.groove, s.id); processor_.finishEdit("Choose groove", false); refresh(); });
    m.addSeparator();
    m.addItem("Rename...", [this] { rename(); });
    if (processor_.shared()) m.addItem("Remove from the project", [this] { processor_.removeShared(); refresh(); });
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(name).withMinimumWidth(name.getWidth()));
}
void GrooveEditor::rename() { title.setText(utf8(processor_.groove().name), dontSendNotification); name.setVisible(false); title.setVisible(true); title.showEditor(); }

void GrooveEditor::refresh() {
    processor_.follow();
    view.tick(); picker.tick();
    const auto chosen = processor_.filter();
    applies.setButtonText(NotePicker::describe(chosen)); applies.setToggleState(chosen.any(), dontSendNotification);
    const auto& g = processor_.groove();
    name.setButtonText(utf8(g.name).isEmpty() ? String("Choose a groove") : utf8(g.name));
    share.setToggleState(processor_.shared(), dontSendNotification); share.setButtonText(processor_.shared() ? "Shared" : "Share");
    if (!grid.isPopupActive()) grid.setSelectedId(g.grid + 1, dontSendNotification);
    if (!length.isPopupActive()) { length.setSelectedId(g.length, dontSendNotification); if (length.getSelectedId() == 0) length.setText(String(g.length) + " steps", dontSendNotification); }
    const bool on = processor_.on->get();
    for (auto* c : std::initializer_list<Component*> { &view, &timing, &velocity, &quantize, &random }) { const float a = on ? 1.f : .45f; if (!approximatelyEqual(c->getAlpha(), a)) c->setAlpha(a); }
    if (message.isNotEmpty() && Time::getMillisecondCounter() > messageUntil) message.clear();
    const int ms = roundToInt(processor_.lookAhead() * 1000);
    const auto line = message.isNotEmpty() ? message : ms > 0 ? "Looking " + String(ms) + " ms ahead" : String();
    if (line != status) { status = line; repaint(statusArea); }
}

void GrooveEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    const float x[] { 6, 14.5f, 20, 27.5f }, h[] { 20, 11, 16, 9 }; // off the grid, on purpose
    for (int i = 0; i < 4; ++i) { g.setColour(i == 1 ? solo : accent); g.fillRoundedRectangle(badge.getX() + x[i] - 1.5f, badge.getBottom() - 7 - h[i], 3.5f, h[i], 1.5f); }
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("GROOVE / POOL", 62, 9, 170, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("Moves notes, not items", 62, 30, 170, 16, Justification::centredLeft);
    const auto r = mainPanel().toFloat();
    g.setColour(panel); g.fillRoundedRectangle(r, 8); g.setColour(border); g.drawRoundedRectangle(r.reduced(.5f), 8, 1);
    g.setColour(message.isNotEmpty() ? warning : dim); g.setFont(font(12.5f)); g.drawText(status, statusArea, Justification::centredLeft);
}
void GrooveEditor::resized() {
    auto head = getLocalBounds().withHeight(55).withTrimmedLeft(236).withTrimmedRight(14).withSizeKeepingCentre(getWidth() - 250, 30);
    share.setBounds(head.removeFromRight(72)); head.removeFromRight(6); take.setBounds(head.removeFromRight(118)); head.removeFromRight(14);
    head = head.removeFromRight(jmin(head.getWidth(), 380));
    previous.setBounds(head.removeFromLeft(28)); head.removeFromLeft(4); next.setBounds(head.removeFromRight(28)); head.removeFromRight(4); name.setBounds(head); title.setBounds(head);
    auto area = mainPanel().reduced(14, 12);
    auto row = area.removeFromTop(28);
    power.setBounds(row.removeFromLeft(104)); applies.setBounds(row.removeFromLeft(128)); row.removeFromLeft(12); length.setBounds(row.removeFromRight(110)); row.removeFromRight(8); grid.setBounds(row.removeFromRight(120)); row.removeFromRight(12); statusArea = row;
    area.removeFromTop(10);
    if (picker.isVisible()) { picker.setBounds(area.removeFromTop(82)); area.removeFromTop(10); }
    row = area.removeFromBottom(26); area.removeFromBottom(10);
    int left = 4; for (auto* c : { &timing, &velocity, &quantize, &random }) { const int w = (row.getWidth() + 8) / left--; c->setBounds(row.removeFromLeft(w - 8)); row.removeFromLeft(8); }
    view.setBounds(area);
}
