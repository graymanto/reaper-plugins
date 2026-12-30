#include "Editor.h"
using namespace juce;
using namespace theme;

DynEqEditor::DynEqEditor(DynEqProcessor& p) : AudioProcessorEditor(p), processor_(p), output(*p.output, "Output", "The level after all bands"), graph(p), panel(p, graph), powerLink(*p.on, power) {
    setLookAndFeel(&look);
    power.setTooltip("Off, the sound passes through unchanged");
    room.setTooltip("Finds where this track and another one get in each other's way, and adds bands that dip only while the other one sounds");
    room.onClick = [this] { if (roomInput >= 0) stopRoom(); else chooseRoom(); };
    ahead.setTooltip("Lets the bands react just before the sound arrives, so they catch the start of a hit.\nAdds this much latency, which REAPER makes up for."); ahead.onClick = [this] { chooseLookAhead(); };
    graph.onSelect = panel.onSelect = [this] { panel.show(); graph.repaint(); };
    for (auto* c : std::initializer_list<Component*> { &power, &room, &ahead, &output, &graph, &panel }) addAndMakeVisible(c);
    setWantsKeyboardFocus(true);
    setResizable(true, true);
    setResizeLimits(820, 540, 2200, 1500);
    setSize(1020, 660);
    processor_.link.searchAgain(); processor_.refreshHost();
    panel.show(); update();
    startTimerHz(30);
}
DynEqEditor::~DynEqEditor() { stopTimer(); if (roomInput >= 0) stopRoom(); processor_.otherInput = -1; setLookAndFeel(nullptr); }

void DynEqEditor::update() {
    powerLink.sendInitialUpdate(); // an undo doesn't tell it
    if (++ticks % 15 == 0) processor_.refreshHost();
    graph.tick(); panel.tick();
    if (const auto words = "Look-ahead: " + processor_.lookAhead->getCurrentChoiceName().toLowerCase(); ahead.getButtonText() != words) ahead.setButtonText(words);
    if (roomInput < 0) return;
    processor_.otherInput = roomInput;
    eq::Room::Frame own, other, heard; using R = eq::Room;
    graph.before.frame(own, processor_.rate(), R::sharpQ); graph.other.frame(other, processor_.rate(), R::sharpQ); graph.other.frame(heard, processor_.rate(), R::bandQ);
    listening.add(own, other, heard);
    graph.strip = (listening.progress() == 0 ? "Play a part where both sound: this track and " : "Keep playing. Listening to this track and ") + roomName;
    graph.stripDone = listening.progress();
    if (listening.progress() >= 1) finishRoom();
}

// ---- Making room ----

void DynEqEditor::chooseRoom() {
    if (processor_.freeBand() < 0) { graph.say("All eight bands are in use, so there is no room for more", true); return; }
    processor_.refreshHost();
    PopupMenu m; const SafePointer<DynEqEditor> safe(this);
    m.addSectionHeader("Make room for");
    const auto tracks = processor_.link.tracks();
    if (tracks.empty()) m.addItem(processor_.link.connected() ? "There are no other tracks" : "This needs REAPER", false, false, nullptr);
    for (const auto& t : tracks) {
        PopupMenu::Item item(t.name + (t.feedsBack ? "  (hears this track)" : ""));
        item.setEnabled(!t.feedsBack).setAction([safe, guid = t.guid, name = t.name] {
            if (!safe) return;
            auto& p = safe->processor_; int input = -1; String wrong;
            p.edit("Make room for " + name, [&] { wrong = p.connect(guid, input); });
            if (wrong.isNotEmpty()) safe->graph.say(wrong, true); else safe->makeRoom(input, name);
        });
        if (!t.colour.isTransparent()) item.setColour(t.feedsBack ? dim : t.colour.interpolatedWith(theme::text, .35f));
        m.addItem(item);
    }
    m.setLookAndFeel(&look);
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(room));
}
void DynEqEditor::makeRoom(int input, const String& name) {
    listening.clear(); roomInput = input; roomName = name; processor_.keep(input);
    room.setButtonText("Cancel"); update();
}
void DynEqEditor::stopRoom() {
    roomInput = -1; graph.strip.clear(); graph.stripDone = -1; room.setButtonText("Make room");
    processor_.keep(-1);
    processor_.edit("Stop making room", [this] { processor_.releaseUnused(); });
}
void DynEqEditor::finishRoom() {
    int spare = 0; for (const auto& b : processor_.bands) spare += !b.used();
    const auto found = listening.suggest(roomInput + 1, spare);
    int first = -1;
    processor_.edit("Make room for " + roomName, [&] { for (const auto& b : found) { const int n = processor_.add(b); if (first < 0) first = n; } });
    if (first >= 0) processor_.selected = first;
    stopRoom(); processor_.refreshHost(); panel.show();
    graph.say(found.empty() ? "They hardly overlap, so there is nothing to change" : String(int(found.size())) + (found.size() == 1 ? " band now dips" : " bands now dip") + " while " + roomName + " sounds");
}
void DynEqEditor::chooseLookAhead() {
    PopupMenu m; const SafePointer<DynEqEditor> safe(this); auto* p = processor_.lookAhead;
    for (int n = 0; n < p->choices.size(); ++n) m.addItem(p->choices[n], true, p->getIndex() == n, [safe, p, n] { if (safe) DynEqProcessor::put(p, float(n)); });
    m.setLookAndFeel(&look);
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(ahead));
}

bool DynEqEditor::keyPressed(const KeyPress& k) {
    if ((k == KeyPress::deleteKey || k == KeyPress::backspaceKey) && processor_.selected >= 0 && processor_.bands[size_t(processor_.selected)].used()) { processor_.remove(processor_.selected); panel.show(); return true; }
    if (k == KeyPress::escapeKey && roomInput >= 0) { stopRoom(); return true; }
    return false;
}
void DynEqEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(theme::panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    const auto dip = [&](float depth) { Path p; const float y = badge.getY() + 13; p.startNewSubPath(badge.getX() + 5, y); p.cubicTo(badge.getX() + 14, y, badge.getX() + 12, y + depth, badge.getCentreX(), y + depth); p.cubicTo(badge.getRight() - 12, y + depth, badge.getRight() - 14, y, badge.getRight() - 5, y); return p; };
    g.setColour(accent.withAlpha(.4f)); g.strokePath(dip(5), PathStrokeType(1.6f)); g.setColour(accent); g.strokePath(dip(13), PathStrokeType(2));
    g.setColour(solo); g.fillEllipse(Rectangle<float>(6, 6).withCentre({ badge.getCentreX(), badge.getY() + 26 }));
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("DYN / EQ", 62, 9, 250, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("An equaliser that listens", 62, 30, 250, 16, Justification::centredLeft);
}
void DynEqEditor::paintOverChildren(Graphics& g) { // buttons that open a menu
    const auto arrow = [&](Component& c) { const auto at = c.getBounds().removeFromRight(24).getCentre().toFloat(); Path p; p.startNewSubPath(at.x - 4, at.y - 2); p.lineTo(at.x, at.y + 2); p.lineTo(at.x + 4, at.y - 2); g.setColour(muted); g.strokePath(p, PathStrokeType(1.5f)); };
    arrow(ahead); if (roomInput < 0) arrow(room);
}
void DynEqEditor::resized() {
    auto top = getLocalBounds().removeFromTop(56).reduced(14, 13);
    power.setBounds(top.removeFromRight(68)); top.removeFromRight(10);
    output.setBounds(top.removeFromRight(150)); top.removeFromRight(8);
    ahead.setBounds(top.removeFromRight(154)); top.removeFromRight(8);
    room.setBounds(top.removeFromRight(118));
    auto area = getLocalBounds().withTrimmedTop(66).reduced(14, 0).withTrimmedBottom(14);
    panel.setBounds(area.removeFromBottom(178)); area.removeFromBottom(10);
    graph.setBounds(area);
}
