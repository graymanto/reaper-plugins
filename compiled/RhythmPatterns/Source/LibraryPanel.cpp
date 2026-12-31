#include "LibraryPanel.h"
using namespace juce;
using namespace theme;

void drawSmall(Graphics& g, Rectangle<float> r, const rhythm::Pattern& p, float alpha) {
    std::array<int, rhythm::rowCount> used {}; int rows = 0;
    for (int row = 0; row < rhythm::rowCount; ++row) { used[size_t(row)] = -1; for (int s = 0; s < p.length; ++s) if (p.steps[size_t(s)].rows[size_t(row)].length) { used[size_t(row)] = rows++; break; } }
    if (!rows) return;
    const float w = r.getWidth() / float(p.length), h = jmin(7.f, r.getHeight() / float(rows)); const float top = r.getCentreY() - h * float(rows) / 2;
    for (int row = 0; row < rhythm::rowCount; ++row) for (int s = 0; s < p.length; ++s) if (const auto& c = p.steps[size_t(s)].rows[size_t(row)]; c.length) {
        g.setColour(rowColour(row, p.line).withAlpha(alpha * (c.muted ? .35f : jlimit(.45f, 1.f, float(p.steps[size_t(s)].level) / 115.f))));
        g.fillRoundedRectangle(r.getX() + w * float(s) + .5f, top + h * float(used[size_t(row)]) + .5f, w * float(jmin<int>(c.length, p.length - s)) - 1, jmax(1.5f, h - 1), 1);
    }
}

LibraryPanel::LibraryPanel(RhythmProcessor& p) : processor(p) {
    style.setTooltip("Which patterns to show"); style.onChange = [this] { fill(); view.setViewPosition(0, 0); };
    save.setTooltip("Keep the pattern you're working on, for any project"); save.onClick = [this] { if (onSave) onSave(); };
    view.setViewedComponent(&list, false); view.setScrollBarsShown(true, false); view.setScrollBarThickness(8);
    for (auto* c : std::initializer_list<Component*> { &style, &save, &view }) addAndMakeVisible(c);
    showStyles();
}
void LibraryPanel::showStyles() {
    line = processor.isLine(); styles.clear();
    const auto add = [this](const auto& all) { for (const auto& w : all) styles.addIfNotAlreadyThere(w.style); };
    if (line) add(rhythm::lines); else add(rhythm::library);
    style.clear(dontSendNotification); style.addItemList(styles, 1); style.addSeparator(); style.addItem("Saved by you", styles.size() + 1); style.setSelectedId(1, dontSendNotification);
    fill(); view.setViewPosition(0, 0);
}
void LibraryPanel::fill() {
    entries.clear();
    if (const int n = style.getSelectedId() - 1; n < styles.size()) {
        const auto add = [&](const auto& all) { for (const auto& w : all) if (styles[n] == w.style) entries.push_back({ w.name, rhythm::read(w.rate, w.rows, line), {} }); };
        if (line) add(rhythm::lines); else add(rhythm::library);
    }
    else if (const auto folder = processor.patternsFolder(); folder != File()) {
        auto files = folder.findChildFiles(File::findFiles, false, "*.rhythm"); files.sort();
        for (const auto& f : files) if (f.getSize() < 65536) entries.push_back({ f.getFileNameWithoutExtension(), rhythm::readSaved(f.loadFileAsString().toStdString()), f });
    }
    resized(); list.repaint();
}
void LibraryPanel::reload() { if (style.getSelectedId() == styles.size() + 1) fill(); else style.setSelectedId(styles.size() + 1); }
void LibraryPanel::use(const Entry& e) { if (e.pattern.empty() || e.pattern.line != processor.isLine()) { if (onProblem) onProblem(e.pattern.empty() ? "There is no pattern in that file" : e.pattern.line ? "That pattern is for one note" : "That pattern is for chords"); return; } processor.change(e.pattern, "Rhythm Patterns: Load pattern", e.name); }
void LibraryPanel::resized() {
    auto r = getLocalBounds(), line = r.removeFromTop(26); r.removeFromTop(8);
    save.setBounds(line.removeFromRight(68)); line.removeFromRight(6); style.setBounds(line);
    view.setBounds(r); const int all = jmax(high, int(entries.size()) * high);
    list.setSize(r.getWidth() - (all > r.getHeight() ? 12 : 0), jmax(all, r.getHeight()));
}
String LibraryPanel::List::getTooltip() { const int n = getMouseXYRelative().y / high; return n >= 0 && n < int(owner.entries.size()) ? "Put it in pattern " + String(owner.processor.chosen() + 1) + ", in place of what is there" : String(); }
void LibraryPanel::List::paint(Graphics& g) {
    if (owner.entries.empty()) { g.setColour(dim); g.setFont(font(13)); g.drawFittedText("Nothing saved yet.\nSave... keeps the pattern you're working on.", getLocalBounds().withHeight(60), Justification::centred, 3); return; }
    for (int i = 0; i < int(owner.entries.size()); ++i) {
        const auto& e = owner.entries[size_t(i)]; auto r = Rectangle<int>(0, i * high, getWidth(), high - 4);
        if (!g.clipRegionIntersects(r)) continue;
        const bool now = owner.processor.nameOf(owner.processor.chosen()) == e.name && owner.processor.pattern() == e.pattern;
        g.setColour(now ? accentDark : i == hovered ? raised : control); g.fillRoundedRectangle(r.toFloat(), 4);
        if (now) { g.setColour(accent.withAlpha(.6f)); g.drawRoundedRectangle(r.toFloat().reduced(.5f), 4, 1); }
        r.reduce(9, 4); auto top = r.removeFromTop(16);
        const double beats = e.pattern.beats(); g.setColour(dim); g.setFont(font(11.5f)); g.drawText(String(beats) + (approximatelyEqual(beats, 1.0) ? " beat" : " beats"), top.removeFromRight(48), Justification::centredRight);
        g.setColour(now ? accent : theme::text); g.setFont(font(13, true)); g.drawText(e.name, top, Justification::centredLeft);
        drawSmall(g, r.toFloat().withTrimmedTop(2), e.pattern, i == hovered || now ? 1.f : .8f);
    }
}
void LibraryPanel::List::mouseDown(const MouseEvent& e) {
    const int n = e.y / high;
    if (n < 0 || n >= int(owner.entries.size())) return;
    const auto entry = owner.entries[size_t(n)];
    if (!e.mods.isPopupMenu()) { owner.use(entry); repaint(); return; }
    if (entry.file == File()) return;
    PopupMenu m; m.setLookAndFeel(&getLookAndFeel());
    m.addItem("Move to the trash", [safe = SafePointer<LibraryPanel>(&owner), entry] { if (!safe) return; if (!entry.file.moveToTrash() && safe->onProblem) safe->onProblem("Couldn't move it to the trash"); safe->fill(); });
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMousePosition());
}
