#include "Picker.h"
#include <numeric>
using namespace juce;

Picker::Picker() {
    setWantsKeyboardFocus(true);
    for (auto* c : std::initializer_list<Component*> { &search, &viewport, &sideView, &cancel, &add }) addAndMakeVisible(c);
    viewport.setViewedComponent(&list, false); sideView.setViewedComponent(&side, false);
    viewport.setScrollBarsShown(true, false); sideView.setScrollBarsShown(true, false);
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
    group = grouped() && isPositiveAndBelow(request.group, int(request.groups.size())) ? request.group : -1;
    entries.clear();
    if (grouped()) {
        int y = 0;
        const auto put = [&](int height, int which, const String& section = {}) { entries.push_back({ y, height, which, section }); y += height; };
        put(34, -1);
        for (int n = 0; n < int(request.groups.size()); ++n) {
            const auto& g = request.groups[size_t(n)];
            if (n == 0 || g.section != request.groups[size_t(n - 1)].section) put(30, -2, g.section);
            put(34, n);
        }
    }
    search.setTextToShowWhenEmpty(request.hint, theme::dim);
    search.setText({}, dontSendNotification);
    viewport.setViewPosition(0, 0); sideView.setViewPosition(0, 0);
    resized();
    if (group >= 0) for (const auto& e : entries) if (e.group == group) sideView.setViewPosition(0, jmax(0, e.y - sideView.getHeight() / 2));
    setVisible(true);
    toFront(false);
    search.grabKeyboardFocus();
}
void Picker::look(int next) { group = next; viewport.setViewPosition(0, 0); filter(); search.grabKeyboardFocus(); }
void Picker::filter() {
    lines.clear();
    matches.assign(request.groups.size(), 0);
    const auto words = StringArray::fromTokens(search.getText(), " ", ""); // each word may match any of the names
    int y = 0, last = -1;
    for (int i = 0; i < int(request.rows.size()); ++i) {
        const auto& row = request.rows[size_t(i)];
        const bool inside = grouped() && isPositiveAndBelow(row.group, int(request.groups.size()));
        const auto text = row.title + " " + row.detail + (inside ? " " + request.groups[size_t(row.group)].name : String());
        if (!std::all_of(words.begin(), words.end(), [&](const String& w) { return text.containsIgnoreCase(w); })) continue;
        if (inside) {
            ++matches[size_t(row.group)];
            if (group >= 0 && row.group != group) continue;
            if (group < 0 && row.group != last) { last = row.group; lines.push_back({ y, headingHeight, -1, last }); y += headingHeight; }
        }
        lines.push_back({ y, rowHeight, i, row.group }); y += rowHeight;
    }
    list.setSize(viewport.getMaximumVisibleWidth(), jmax(rowHeight * 2, y));
    side.setSize(sideView.getMaximumVisibleWidth(), entries.empty() ? 1 : entries.back().y + entries.back().height);
    side.repaint();
    const int n = chosen();
    add.setButtonText(n == 0 ? request.verb : (request.verb + " " + String(n) + " " + request.noun).trim());
    add.setEnabled(n > 0 && n <= request.room);
    list.repaint();
    repaint();
}
int Picker::chosen(int which) const { return int(std::count_if(request.rows.begin(), request.rows.end(), [which](const Row& r) { return r.chosen && (which < 0 || r.group == which); })); }
int Picker::lineAt(int y) const {
    const auto next = std::upper_bound(lines.begin(), lines.end(), y, [](int v, const Line& l) { return v < l.y; });
    return next == lines.begin() || y >= (next - 1)->y + (next - 1)->height ? -1 : int(next - lines.begin()) - 1;
}
Point<int> Picker::spotOf(int row) { for (const auto& l : lines) if (l.row == row) return getLocalPoint(&list, Point<int>(60, l.y + l.height / 2)); return { -1, -1 }; }
Point<int> Picker::spotOfGroup(int which) { for (const auto& e : entries) if (e.group == which) return getLocalPoint(&side, Point<int>(60, e.y + e.height / 2)); return { -1, -1 }; }
void Picker::close() { setVisible(false); if (onClose) onClose(); }
void Picker::commit() {
    std::vector<int> picked;
    for (int i = 0; i < int(request.rows.size()); ++i) if (request.rows[size_t(i)].chosen) picked.push_back(i);
    if (picked.empty() || int(picked.size()) > request.room) return;
    if (request.done) request.done(picked);
    close();
}
void Picker::resized() {
    card = getLocalBounds().withSizeKeepingCentre(jmin(grouped() ? 700 : 440, getWidth() - 24), jmin(grouped() ? 560 : 500, getHeight() - 24));
    auto r = card.reduced(18, 16);
    r.removeFromTop(50);
    sideView.setVisible(grouped());
    if (grouped()) { sideView.setBounds(r.removeFromLeft(jlimit(170, 216, r.getWidth() / 3)).withTrimmedBottom(46)); r.removeFromLeft(14); }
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
    if (owner.lines.empty()) {
        const int others = std::accumulate(owner.matches.begin(), owner.matches.end(), 0);
        auto area = getLocalBounds().withHeight(rowHeight * 2);
        g.setColour(theme::muted); g.setFont(theme::font(14)); g.drawText(others > 0 ? "Nothing here matches" : "Nothing matches", area.removeFromTop(others > 0 ? rowHeight : rowHeight * 2).withTrimmedTop(others > 0 ? 12 : 0), Justification::centred);
        if (others > 0) { g.setColour(theme::accent); g.setFont(theme::font(13, true)); g.drawText("Show " + String(others) + (others == 1 ? " match" : " matches") + " elsewhere", getLocalBounds().withTop(rowHeight).withHeight(28), Justification::centred); }
        return;
    }
    const auto clip = g.getClipBounds(); // an effect can have thousands of parameters
    for (int i = jmax(0, owner.lineAt(clip.getY())); i < int(owner.lines.size()) && owner.lines[size_t(i)].y < clip.getBottom(); ++i) {
        const auto& line = owner.lines[size_t(i)];
        if (line.row < 0) {
            const auto& heading = owner.request.groups[size_t(line.group)];
            auto r = Rectangle<int>(0, line.y, getWidth() - 4, line.height).withTrimmedTop(line.y == 0 ? 2 : 8);
            if (!heading.colour.isTransparent()) { g.setColour(heading.colour); g.fillRoundedRectangle(2, float(r.getCentreY() - 7), 4, 14, 2); r.removeFromLeft(14); }
            const bool over = hover >= line.y && hover < line.y + line.height;
            g.setColour(over ? theme::text : theme::muted); g.setFont(theme::font(13, true)); g.drawText(heading.name, r.withTrimmedRight(80), Justification::centredLeft);
            g.setColour(over ? theme::accent : theme::dim); g.setFont(theme::font(12)); g.drawText(over ? "Only these" : String(owner.matches[size_t(line.group)]), r.withTrimmedRight(10), Justification::centredRight);
            continue;
        }
        const auto& row = owner.request.rows[size_t(line.row)];
        const bool usable = row.reason.isEmpty();
        const auto r = Rectangle<int>(0, line.y, getWidth() - 4, rowHeight - 4);
        if (usable && !row.chosen && hover >= line.y && hover < line.y + line.height) { g.setColour(theme::control.withAlpha(.6f)); g.fillRoundedRectangle(r.toFloat(), 5); }
        if (row.chosen) { g.setColour(theme::accentDark); g.fillRoundedRectangle(r.toFloat(), 5); g.setColour(theme::accent.withAlpha(.5f)); g.drawRoundedRectangle(r.toFloat().reduced(.5f), 5, 1); }
        const auto tick = Rectangle<float>(17, 17).withCentre({ 20, float(r.getCentreY()) });
        g.setColour(row.chosen ? theme::accent : usable ? theme::muted : theme::border);
        if (row.chosen) {
            g.fillRoundedRectangle(tick, 4);
            Path p; p.startNewSubPath(tick.getX() + 4.5f, tick.getCentreY()); p.lineTo(tick.getX() + 7.5f, tick.getCentreY() + 3); p.lineTo(tick.getX() + 12.5f, tick.getCentreY() - 3);
            g.setColour(Colour(0xff0c2a25)); g.strokePath(p, PathStrokeType(2));
        } else g.drawRoundedRectangle(tick, 4, 1.2f);
        const bool inside = owner.grouped(), one = inside && row.detail == owner.request.groups[size_t(row.group)].name; // the heading says it already
        const int x = inside ? 42 : 70;
        if (!inside) { g.setColour(theme::dim); g.setFont(theme::font(12)); g.drawText(row.number, 40, r.getY(), 24, r.getHeight(), Justification::centredLeft); }
        g.setColour(usable ? theme::text : theme::dim); g.setFont(theme::font(14, true)); g.drawText(row.title, x, one ? r.getY() : r.getY() + 3, getWidth() - x - 120, one ? r.getHeight() : 19, Justification::centredLeft);
        g.setColour(theme::dim); g.setFont(theme::font(11.5f));
        if (!one) g.drawText(row.detail, x, r.getY() + 21, getWidth() - x - 120, 15, Justification::left);
        g.drawText(row.reason, r.withTrimmedRight(10), Justification::centredRight);
    }
}
void Picker::List::mouseUp(const MouseEvent& e) {
    if (owner.lines.empty()) { if (std::accumulate(owner.matches.begin(), owner.matches.end(), 0) > 0) owner.look(-1); return; }
    const int i = owner.lineAt(e.y);
    if (i < 0) return;
    const auto line = owner.lines[size_t(i)];
    if (line.row < 0) { owner.look(line.group); return; }
    auto& row = owner.request.rows[size_t(line.row)];
    if (row.reason.isEmpty()) { row.chosen = !row.chosen; owner.filter(); }
}
void Picker::Side::paint(Graphics& g) {
    const bool searching = owner.search.getText().trim().isNotEmpty();
    for (const auto& entry : owner.entries) {
        auto r = Rectangle<int>(0, entry.y, getWidth() - 4, entry.height);
        if (entry.group == -2) { g.setColour(theme::dim); g.setFont(theme::font(12, true)); g.drawText(entry.section, r.withTrimmedTop(8).withTrimmedLeft(8), Justification::centredLeft); continue; }
        const bool lit = entry.group == owner.group, over = hover >= entry.y && hover < entry.y + entry.height;
        const int found = entry.group < 0 ? std::accumulate(owner.matches.begin(), owner.matches.end(), 0) : owner.matches[size_t(entry.group)], ticked = owner.chosen(entry.group);
        r.removeFromBottom(2);
        if (lit || over) { g.setColour(lit ? theme::accentDark : theme::control.withAlpha(.6f)); g.fillRoundedRectangle(r.toFloat(), 5); }
        r.reduce(8, 0);
        const auto* mine = entry.group < 0 ? nullptr : &owner.request.groups[size_t(entry.group)];
        const bool faint = searching && found == 0;
        if (ticked > 0) {
            const auto tag = r.removeFromRight(22).withSizeKeepingCentre(20, 17).toFloat();
            g.setColour(theme::accent); g.fillRoundedRectangle(tag, 8); g.setColour(Colour(0xff0c2a25)); g.setFont(theme::font(11.5f, true)); g.drawText(String(ticked), tag, Justification::centred);
        } else { g.setColour(theme::dim.withAlpha(faint ? .5f : 1.f)); g.setFont(theme::font(11.5f)); g.drawText(String(found), r.removeFromRight(34), Justification::centredRight); }
        if (mine && !mine->colour.isTransparent()) { g.setColour(mine->colour.withAlpha(faint ? .4f : 1.f)); g.fillRoundedRectangle(float(r.getX()), float(r.getCentreY() - 7), 4, 14, 2); r.removeFromLeft(11); }
        else if (mine && mine->number.isNotEmpty()) { g.setColour(theme::dim); g.setFont(theme::font(11.5f)); g.drawText(mine->number, r.removeFromLeft(22), Justification::centredLeft); }
        g.setColour(lit ? theme::accent : faint ? theme::dim : theme::text); g.setFont(theme::font(13.5f, lit)); g.drawText(mine ? mine->name : String("Everything"), r.withTrimmedRight(4), Justification::centredLeft);
    }
}
void Picker::Side::mouseUp(const MouseEvent& e) {
    for (const auto& entry : owner.entries) if (entry.group >= -1 && e.y >= entry.y && e.y < entry.y + entry.height) { owner.look(entry.group); return; }
}
