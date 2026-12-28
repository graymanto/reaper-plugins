#include "Picker.h"
using namespace juce;

Picker::Picker() {
    setWantsKeyboardFocus(true);
    for (auto* c : std::initializer_list<Component*> { &search, &viewport, &cancel, &add }) addAndMakeVisible(c);
    viewport.setViewedComponent(&list, false);
    viewport.setScrollBarsShown(true, false);
    search.setFont(theme::font(14));
    search.onTextChange = [this] { filter(); };
    search.onEscapeKey = [this] { close(); };
    search.onReturnKey = [this] { commit(); };
    cancel.onClick = [this] { close(); };
    add.onClick = [this] { commit(); };
    add.setToggleState(true, dontSendNotification);
}
void Picker::open(Request next) {
    request = std::move(next);
    search.setTextToShowWhenEmpty(request.hint, theme::dim);
    search.setText({}, dontSendNotification);
    viewport.setViewPosition(0, 0);
    filter();
    setVisible(true);
    toFront(false);
    search.grabKeyboardFocus();
}
void Picker::filter() {
    visible.clear();
    const auto words = StringArray::fromTokens(search.getText(), " ", ""); // each word may match either line
    for (int i = 0; i < int(request.rows.size()); ++i) {
        const auto text = request.rows[size_t(i)].title + " " + request.rows[size_t(i)].detail;
        if (std::all_of(words.begin(), words.end(), [&](const String& w) { return text.containsIgnoreCase(w); })) visible.push_back(i);
    }
    list.setSize(viewport.getMaximumVisibleWidth(), jmax(rowHeight, int(visible.size()) * rowHeight));
    const int n = chosen();
    add.setButtonText(n == 0 ? request.verb : (request.verb + " " + String(n) + " " + request.noun).trim());
    add.setEnabled(n > 0 && n <= request.room);
    list.repaint();
    repaint();
}
int Picker::chosen() const { return int(std::count_if(request.rows.begin(), request.rows.end(), [](const Row& r) { return r.chosen; })); }
void Picker::close() { setVisible(false); if (onClose) onClose(); }
void Picker::commit() {
    std::vector<int> picked;
    for (int i = 0; i < int(request.rows.size()); ++i) if (request.rows[size_t(i)].chosen) picked.push_back(i);
    if (picked.empty() || int(picked.size()) > request.room) return;
    if (request.done) request.done(picked);
    close();
}
void Picker::resized() {
    card = getLocalBounds().withSizeKeepingCentre(440, jmin(500, getHeight() - 24));
    auto r = card.reduced(18, 16);
    r.removeFromTop(50);
    search.setBounds(r.removeFromTop(34));
    search.setIndents(10, 8);
    auto bottom = r.removeFromBottom(34);
    add.setBounds(bottom.removeFromRight(100));
    bottom.removeFromRight(8);
    cancel.setBounds(bottom.removeFromRight(84));
    r.removeFromTop(10); r.removeFromBottom(12);
    viewport.setBounds(r);
    filter();
}
void Picker::paint(Graphics& g) {
    g.fillAll(theme::workspace.withAlpha(.72f));
    g.setColour(theme::panel); g.fillRoundedRectangle(card.toFloat(), 8);
    g.setColour(theme::border.brighter(.2f)); g.drawRoundedRectangle(card.toFloat().reduced(.5f), 8, 1);
    auto r = card.reduced(18, 16);
    g.setColour(theme::text); g.setFont(theme::font(18, true)); g.drawText(request.title, r.removeFromTop(24), Justification::left);
    g.setColour(theme::muted); g.setFont(theme::font(13)); g.drawText(request.subtitle, r.removeFromTop(20), Justification::left);
    const int room = request.room;
    g.setColour(chosen() > room ? theme::warning : theme::muted);
    g.drawText(chosen() > room ? "Only " + String(room) + " more will fit" : String(chosen()) + " selected",
        card.reduced(18, 16).removeFromBottom(34).withWidth(190), Justification::centredLeft);
}
void Picker::mouseDown(const MouseEvent& e) { if (!card.contains(e.getPosition())) close(); }
bool Picker::keyPressed(const KeyPress& key) { if (key == KeyPress::escapeKey) { close(); return true; } return false; }
void Picker::List::paint(Graphics& g) {
    if (owner.visible.empty()) { g.setColour(theme::dim); g.setFont(theme::font(13)); g.drawText("Nothing matches", getLocalBounds(), Justification::centred); return; }
    const auto clip = g.getClipBounds(); // an effect can have thousands of parameters
    for (int i = clip.getY() / rowHeight; i < jmin(int(owner.visible.size()), clip.getBottom() / rowHeight + 1); ++i) {
        const auto& row = owner.request.rows[size_t(owner.visible[size_t(i)])];
        const bool usable = row.reason.isEmpty();
        const auto r = Rectangle<int>(0, i * rowHeight, getWidth() - 4, rowHeight - 4);
        if (row.chosen) { g.setColour(theme::accentDark); g.fillRoundedRectangle(r.toFloat(), 5); g.setColour(theme::accent.withAlpha(.5f)); g.drawRoundedRectangle(r.toFloat().reduced(.5f), 5, 1); }
        const auto tick = Rectangle<float>(17, 17).withCentre({ 20, float(r.getCentreY()) });
        g.setColour(row.chosen ? theme::accent : usable ? theme::muted : theme::border);
        if (row.chosen) {
            g.fillRoundedRectangle(tick, 4);
            Path p; p.startNewSubPath(tick.getX() + 4.5f, tick.getCentreY()); p.lineTo(tick.getX() + 7.5f, tick.getCentreY() + 3); p.lineTo(tick.getX() + 12.5f, tick.getCentreY() - 3);
            g.setColour(Colour(0xff0c2a25)); g.strokePath(p, PathStrokeType(2));
        } else g.drawRoundedRectangle(tick, 4, 1.2f);
        g.setColour(theme::dim); g.setFont(theme::font(12)); g.drawText(row.number, 40, r.getY(), 24, r.getHeight(), Justification::centredLeft);
        g.setColour(usable ? theme::text : theme::dim); g.setFont(theme::font(14, true)); g.drawText(row.title, 70, r.getY() + 3, getWidth() - 190, 19, Justification::left);
        g.setColour(theme::dim); g.setFont(theme::font(11.5f)); g.drawText(row.detail, 70, r.getY() + 21, getWidth() - 190, 15, Justification::left);
        g.drawText(row.reason, r.withTrimmedRight(10), Justification::centredRight);
    }
}
void Picker::List::mouseUp(const MouseEvent& e) {
    const int i = e.y / rowHeight;
    if (!isPositiveAndBelow(i, int(owner.visible.size()))) return;
    auto& row = owner.request.rows[size_t(owner.visible[size_t(i)])];
    if (row.reason.isEmpty()) { row.chosen = !row.chosen; owner.filter(); }
}
