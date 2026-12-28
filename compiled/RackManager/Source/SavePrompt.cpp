#include "SavePrompt.h"
using namespace juce;

SavePrompt::SavePrompt() {
    setWantsKeyboardFocus(true);
    for (auto* c : std::initializer_list<Component*> { &name, &cancel, &save }) addAndMakeVisible(c);
    name.setFont(theme::font(14));
    name.setTextToShowWhenEmpty("Name", theme::dim);
    name.setInputRestrictions(100);
    name.onTextChange = [this] { check(); };
    name.onEscapeKey = [this] { close(); };
    name.onReturnKey = [this] { commit(); };
    cancel.onClick = [this] { close(); };
    save.onClick = [this] { commit(); };
    save.setToggleState(true, dontSendNotification);
}
void SavePrompt::open(const String& current, const File& racks, std::function<void(const String&)> next) {
    folder = racks;
    done = std::move(next);
    name.setText(current, dontSendNotification);
    check();
    setVisible(true);
    toFront(false);
    name.grabKeyboardFocus();
    name.selectAll();
}
String SavePrompt::fileName() const { return File::createLegalFileName(name.getText()).trimCharactersAtStart(". ").trimEnd(); }
void SavePrompt::check() {
    const auto file = fileName();
    replaces = file.isNotEmpty() && folder.getChildFile(file + ".RfxChain").existsAsFile();
    save.setButtonText(replaces ? "Replace" : "Save");
    save.setEnabled(file.isNotEmpty());
    repaint();
}
void SavePrompt::close() { setVisible(false); if (onClose) onClose(); }
void SavePrompt::commit() {
    const auto file = fileName();
    if (file.isEmpty()) return;
    close();
    if (done) done(file);
}
void SavePrompt::resized() {
    card = getLocalBounds().withSizeKeepingCentre(440, 212);
    auto r = card.reduced(18, 16);
    r.removeFromTop(56);
    name.setBounds(r.removeFromTop(34));
    name.setIndents(10, 8);
    auto bottom = r.removeFromBottom(34);
    save.setBounds(bottom.removeFromRight(100));
    bottom.removeFromRight(8);
    cancel.setBounds(bottom.removeFromRight(84));
}
void SavePrompt::paint(Graphics& g) {
    g.fillAll(theme::workspace.withAlpha(.72f));
    g.setColour(theme::panel); g.fillRoundedRectangle(card.toFloat(), 8);
    g.setColour(theme::border.brighter(.2f)); g.drawRoundedRectangle(card.toFloat().reduced(.5f), 8, 1);
    auto r = card.reduced(18, 16);
    g.setColour(theme::text); g.setFont(theme::font(18, true)); g.drawText("Save rack", r.removeFromTop(24), Justification::left);
    g.setColour(theme::muted); g.setFont(theme::font(13)); g.drawText("With its effects, blocks, patterns, macros and chains.", r.removeFromTop(20), Justification::left);
    g.setColour(replaces ? theme::warning : theme::dim); g.setFont(theme::font(12.5f));
    g.drawText(replaces ? "A saved rack has this name. Saving replaces it." : "REAPER lists it under FX chains / Racks, for any project.",
        Rectangle<int>(name.getX(), name.getBottom() + 8, name.getWidth(), 18), Justification::left);
}
void SavePrompt::mouseDown(const MouseEvent& e) { if (!card.contains(e.getPosition())) close(); }
bool SavePrompt::keyPressed(const KeyPress& key) { if (key == KeyPress::escapeKey) { close(); return true; } return false; }
