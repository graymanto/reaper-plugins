#include "Views.h"
using namespace juce;
using theme::font;
using hub::Type;

// ---- Cards ----

int RackView::cardAt(int x) const { const int n = (x + scrollX) / (cardWidth() + gap); return isPositiveAndBelow(n, cards()) && card(n).contains(x, 1) ? n : -1; }
void RackView::scroll(int by) { scrollX = jlimit(0, jmax(0, cards() * (cardWidth() + gap) - gap - getWidth()), scrollX + by); repaint(); }
void RackView::showSelected() {
    const auto& all = bench.scene().modulators;
    for (int n = 0; n < int(all.size()); ++n) if (all[size_t(n)].slot == bench.plugin.selected) { const auto r = card(n); if (r.getX() < 0) scroll(r.getX()); else if (r.getRight() > getWidth()) scroll(r.getRight() - getWidth()); }
}
void RackView::drawPreview(Graphics& g, Rectangle<float> r, const hub::Modulator& m) {
    const auto colour = pictures::colourOf(m.slot).withAlpha(m.on ? 1.f : .4f);
    const auto now = bench.plugin.now(m.slot);
    const auto at = [&](float x) { return Point<float>(r.getX() + r.getWidth() * x, r.getBottom() - r.getHeight() * now.value); };
    if (m.type == Type::shape && m.steps) pictures::steps(g, m.levels, r, colour, jlimit(0, int(m.levels.size()) - 1, int(now.phase * float(m.levels.size()))));
    else if (m.type == Type::shape) { pictures::stroke(g, pictures::curve(m.points, r), r, colour); if (bench.plugin.isLive(m.slot)) pictures::dot(g, at(now.phase), colour); }
    else if (m.type == Type::envelope) { g.setColour(colour); g.strokePath(pictures::envelope(pictures::outline(m, r)), PathStrokeType(1.8f, PathStrokeType::curved, PathStrokeType::rounded)); g.setColour(colour.withMultipliedAlpha(.25f)); g.fillRect(r.withTop(r.getBottom() - r.getHeight() * now.value)); }
    else if (m.type == Type::note) { pictures::keys(g, r.withTrimmedTop(r.getHeight() * .25f), colour, now.value); }
    else if (m.type == Type::pad) { const auto box = r.withSizeKeepingCentre(r.getHeight() * 1.5f, r.getHeight()); g.setColour(colour.withMultipliedAlpha(.12f)); g.fillRoundedRectangle(box, 3); g.setColour(colour.withMultipliedAlpha(.6f)); g.drawRoundedRectangle(box, 3, 1); pictures::dot(g, { box.getX() + box.getWidth() * now.value, box.getBottom() - box.getHeight() * now.second }, colour); }
    else if (m.type == Type::knob) {
        const auto c = r.getCentre(); const float radius = r.getHeight() * .46f, a = MathConstants<float>::pi * 1.25f, b = MathConstants<float>::pi * 2.75f, v = a + (b - a) * now.value;
        Path track; track.addCentredArc(c.x, c.y, radius, radius, 0, a, b, true); g.setColour(theme::raised); g.strokePath(track, PathStrokeType(4, PathStrokeType::curved, PathStrokeType::rounded));
        Path lit; lit.addCentredArc(c.x, c.y, radius, radius, 0, a, v, true); g.setColour(colour); g.strokePath(lit, PathStrokeType(4, PathStrokeType::curved, PathStrokeType::rounded));
        g.drawLine({ c, c.getPointOnCircumference(radius * .62f, v) }, 2);
    } else { pictures::stroke(g, pictures::trail(bench.plugin, m.slot, r, 3 * HubProcessor::columnsPerSecond, [](const auto& c) { return c.value; }), r, colour); pictures::dot(g, at(1), colour); }
}
void RackView::paint(Graphics& g) {
    const auto& s = bench.scene();
    for (int n = 0; n < cards(); ++n) {
        const auto r = card(n);
        if (r.getRight() < 0 || r.getX() > getWidth()) continue;
        const auto f = r.toFloat().reduced(.5f);
        const bool over = r.contains(hover);
        if (n == int(s.modulators.size())) {
            g.setColour(over ? theme::panel.brighter(.05f) : theme::panel.withAlpha(.6f)); g.fillRoundedRectangle(f, 6);
            Path edge, dashed; edge.addRoundedRectangle(f, 6); const float dash[] { 5, 4 }; PathStrokeType(1).createDashedStroke(dashed, edge, dash, 2); g.setColour(over ? theme::accent : theme::border.brighter(.2f)); g.fillPath(dashed);
            g.setColour(over ? theme::accent : theme::muted); g.setFont(font(24)); g.drawText("+", r.withTrimmedBottom(26), Justification::centred);
            g.setFont(font(13.5f)); g.drawText("Add modulator", r.withTrimmedTop(r.getHeight() / 2 + 6).withHeight(22), Justification::centred);
            continue;
        }
        const auto& m = s.modulators[size_t(n)];
        const bool lit = m.slot == bench.plugin.selected;
        const auto colour = pictures::colourOf(m.slot);
        g.setColour(lit ? theme::control : over ? theme::panel.brighter(.05f) : theme::panel); g.fillRoundedRectangle(f, 6);
        g.setColour(lit ? colour : theme::border); g.drawRoundedRectangle(f.reduced(lit ? .5f : 0), 6, lit ? 2.f : 1.f);
        g.setColour(colour.withAlpha(m.on ? 1.f : .4f)); g.fillRoundedRectangle(float(r.getX() + 10), 11, 4, 14, 2);
        g.setColour(m.on ? theme::text : theme::dim); g.setFont(font(14.5f, true)); g.drawText(pictures::nameOf(m), r.getX() + 20, 8, cardWidth() - 72, 20, Justification::centredLeft);
        const auto p = powerArea(n).toFloat().withSizeKeepingCentre(12, 12);
        g.setColour(m.on ? theme::accent : powerArea(n).contains(hover) ? theme::text : theme::dim);
        Path arc; arc.addCentredArc(p.getCentreX(), p.getCentreY(), 5.5f, 5.5f, 0, .6f, MathConstants<float>::twoPi - .6f, true); g.strokePath(arc, PathStrokeType(1.6f)); g.fillRect(p.getCentreX() - .8f, p.getY() - .5f, 1.6f, 6.5f);
        theme::drawDots(g, menuArea(n), menuArea(n).contains(hover));
        const auto box = Rectangle<int>(r.getX() + 10, 34, cardWidth() - 20, r.getHeight() - 34 - 28).toFloat();
        g.setColour(theme::canvas); g.fillRoundedRectangle(box, 4);
        { Graphics::ScopedSaveState save(g); g.reduceClipRegion(box.toNearestInt()); drawPreview(g, box.reduced(6, 7), m); }
        const auto count = std::count_if(s.routes.begin(), s.routes.end(), [&](const auto& x) { return x.slot == m.slot; });
        const auto foot = Rectangle<int>(r.getX() + 11, r.getBottom() - 24, cardWidth() - 22, 18);
        g.setFont(font(12)); g.setColour(theme::muted);
        g.drawText(hub::isTimed(m.type) ? pictures::rateOf(m) : m.type == Type::envelope ? String(m.fromSound ? "From sound" : "From notes") : m.type == Type::follower ? String(m.sidechain ? "Sidechain" : "This track") : hub::isFromNotes(m.type) ? String("MIDI") : String("By hand"), foot, Justification::centredLeft);
        g.setColour(count ? colour : theme::dim); g.drawText(count ? "Moves " + String(int(count)) : String("Unused"), foot, Justification::centredRight);
        if (m.gated) { const auto tag = Rectangle<float>(21, 11).withPosition(box.getRight() - 24, box.getY() + 3); g.setColour(theme::accentDark); g.fillRoundedRectangle(tag, 3); g.setColour(theme::accent); for (int i = 0; i < 3; ++i) g.fillRect(tag.getX() + 4 + float(i) * 5, tag.getY() + 3, 3.f, 5.f); }
    }
}
void RackView::mouseDown(const MouseEvent& e) {
    const int n = cardAt(e.x);
    if (n < 0) return;
    const auto& all = bench.scene().modulators;
    if (n == int(all.size())) { if (onAdd) onAdd(); return; }
    const int slot = all[size_t(n)].slot;
    if (powerArea(n).contains(e.getPosition()) && !e.mods.isPopupMenu()) { bench.editScene("Switch modulator", true, [slot](auto& s) { s.at(slot)->on = !s.at(slot)->on; }); return; }
    bench.select(slot);
    if (e.mods.isPopupMenu() || menuArea(n).contains(e.getPosition())) showMenu(slot);
}
void RackView::mouseDoubleClick(const MouseEvent& e) { const int n = cardAt(e.x); if (n >= 0 && n < int(bench.scene().modulators.size()) && e.y < 32 && !powerArea(n).contains(e.getPosition()) && !menuArea(n).contains(e.getPosition()) && onRename) onRename(bench.scene().modulators[size_t(n)].slot); }
void RackView::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& w) { scroll(roundToInt(-(std::abs(w.deltaX) > std::abs(w.deltaY) ? w.deltaX : w.deltaY) * 250)); }
String RackView::getTooltip() {
    const auto p = getMouseXYRelative(); const int n = cardAt(p.x);
    if (n < 0) return {};
    if (n == int(bench.scene().modulators.size())) return "Choose from everything ModHub can move things with";
    return powerArea(n).contains(p) ? "Off, what it moves goes back to rest" : p.y < 32 ? "Double-click to rename" : String();
}
void RackView::showMenu(int slot) {
    const SafePointer<RackView> safe(this);
    const auto edit = [safe](const String& name, std::function<void(hub::Scene&)> f) { return [safe, name, f] { if (safe) safe->bench.editScene(name, true, f); }; };
    PopupMenu menu;
    menu.addItem("Rename", [safe, slot] { if (safe && safe->onRename) safe->onRename(slot); });
    menu.addItem("Duplicate", bench.scene().modulators.size() < hub::maxModulators, false, edit("Duplicate modulator", [slot](auto& s) {
        auto copy = *s.at(slot);
        if (auto* m = s.add(copy.type)) { copy.slot = m->slot; *m = copy; }
    }));
    PopupMenu scenes;
    for (const auto& s : bench.plugin.model().scenes) if (s.number != bench.number()) scenes.addItem(s.name.empty() ? "Scene " + String(s.number + 1) : theme::utf8(s.name), [safe, slot, to = s.number] {
        if (!safe) return;
        auto next = safe->bench.plugin.model(); // with what it moves, in place of what is in that slot there
        const auto& from = *next.scene(safe->bench.number()); auto& target = *next.scene(to);
        const auto m = *from.at(slot); std::vector<hub::Route> routes;
        for (const auto& r : from.routes) if (r.slot == slot) routes.push_back(r);
        std::erase_if(target.routes, [slot](const auto& r) { return r.slot == slot; });
        if (auto* there = target.at(slot)) *there = m; else target.modulators.insert(std::upper_bound(target.modulators.begin(), target.modulators.end(), slot, [](int v, const auto& x) { return v < x.slot; }), m);
        for (const auto& r : routes) if (r.output >= 0 || target.at(r.into)) target.routes.push_back(r);
        safe->bench.plugin.apply(next, "Copy modulator to scene"); safe->bench.changed();
    });
    menu.addSubMenu("Copy to scene", scenes, scenes.getNumItems() > 0);
    menu.addSeparator();
    menu.addItem("Remove", edit("Remove modulator", [slot](auto& s) { s.remove(slot); }));
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(PopupMenu::Options());
}

// ---- Scenes ----

float SceneBar::markerX(double position) const {
    const auto& s = all();
    const auto centre = [&](size_t n) { return chip(int(n)).getCentreX(); };
    for (size_t n = 0; n < s.size(); ++n) if (position <= s[n].number + 1) {
        if (n == 0) return centre(0);
        const double share = (position - (s[n - 1].number + 1)) / (s[n].number - s[n - 1].number);
        return centre(n - 1) + (centre(n) - centre(n - 1)) * float(share);
    }
    return centre(s.size() - 1);
}
void SceneBar::paint(Graphics& g) {
    const auto& s = all();
    const int open = bench.plugin.openScene();
    for (int n = 0; n < int(s.size()); ++n) {
        const auto r = chip(n).reduced(.5f);
        const float share = bench.plugin.mixOf(s[size_t(n)].number);
        const bool lit = s[size_t(n)].number == open;
        g.setColour(theme::control.interpolatedWith(theme::accentDark, share).brighter(r.contains(hover.toFloat()) ? .08f : 0.f)); g.fillRoundedRectangle(r, 4);
        g.setColour(lit ? theme::accent.withAlpha(.7f) : theme::border); g.drawRoundedRectangle(r, 4, 1);
        const auto name = s[size_t(n)].name.empty() || r.getWidth() < 44 ? String(s[size_t(n)].number + 1) : theme::utf8(s[size_t(n)].name);
        g.setColour(lit ? theme::accent : theme::muted); g.setFont(font(13, true)); g.drawText(name, r.reduced(4, 0), Justification::centred);
    }
    if (s.size() < hub::maxScenes) { const auto r = plus(); const bool over = r.contains(hover.toFloat()); g.setColour(over ? theme::accent : theme::muted); g.setFont(font(19)); g.drawText("+", r, Justification::centred); }
    if (s.size() > 1) {
        const float y = float(getHeight()) - 4;
        g.setColour(theme::raised); g.fillRoundedRectangle(chip(0).getCentreX(), y - 1.5f, chip(int(s.size()) - 1).getCentreX() - chip(0).getCentreX(), 3, 1.5f);
        const bool over = sliding || hover.y > getHeight() - 12;
        g.setColour(theme::accent); g.fillEllipse(Rectangle<float>(over ? 10.f : 7.f, over ? 10.f : 7.f).withCentre({ markerX(double(bench.plugin.scene->get())), y - (over ? 1.f : 0.f) }));
    }
}
void SceneBar::slide(float x) {
    const auto& s = all();
    for (size_t n = 0; n < s.size(); ++n) if (const float c = chip(int(n)).getCentreX(); std::abs(x - c) < 4) { *bench.plugin.scene = float(s[n].number + 1); return; }
    for (size_t n = 1; n < s.size(); ++n) if (const float a = chip(int(n) - 1).getCentreX(), b = chip(int(n)).getCentreX(); x < b || n + 1 == s.size()) { *bench.plugin.scene = float(s[n - 1].number + 1) + float(s[n].number - s[n - 1].number) * jlimit(0.f, 1.f, (x - a) / (b - a)); return; }
}
void SceneBar::mouseDown(const MouseEvent& e) {
    const auto& s = all();
    if (e.y > getHeight() - 12 && s.size() > 1 && !e.mods.isPopupMenu()) { sliding = true; bench.plugin.scene->beginChangeGesture(); slide(e.position.x); return; }
    if (plus().contains(e.position) && s.size() < hub::maxScenes) {
        auto next = bench.plugin.model();
        const int made = next.copyScene(bench.number());
        if (made >= 0) { bench.plugin.apply(next, "Add scene"); bench.plugin.playScene(made + 1); bench.changed(); }
        return;
    }
    for (int n = 0; n < int(s.size()); ++n) if (chip(n).contains(e.position)) {
        const int number = s[size_t(n)].number;
        if (e.mods.isPopupMenu()) showMenu(number);
        else { bench.plugin.playScene(number + 1); bench.changed(); }
        return;
    }
}
void SceneBar::mouseDrag(const MouseEvent& e) { if (sliding) { slide(e.position.x); repaint(); } }
void SceneBar::mouseUp(const MouseEvent&) { if (sliding) bench.plugin.scene->endChangeGesture(); sliding = false; bench.changed(); }
String SceneBar::getTooltip() {
    const auto p = getMouseXYRelative();
    if (p.y > getHeight() - 12 && all().size() > 1) return "Slide between scenes to play some of both";
    if (plus().contains(p.toFloat())) return "Add a copy of this scene";
    return "Click to play and edit. Right-click to rename, copy or delete.\nTo change scenes in a song, automate ModHub's Scene parameter.";
}
void SceneBar::showMenu(int number) {
    const SafePointer<SceneBar> safe(this);
    PopupMenu menu;
    menu.addItem("Rename", [safe, number] { if (safe && safe->onRename) safe->onRename(number); });
    menu.addItem("Duplicate", all().size() < hub::maxScenes, false, [safe, number] { if (safe) { auto next = safe->bench.plugin.model(); if (const int made = next.copyScene(number); made >= 0) { safe->bench.plugin.apply(next, "Duplicate scene"); safe->bench.plugin.playScene(made + 1); safe->bench.changed(); } } });
    menu.addItem("Delete", all().size() > 1, false, [safe, number] { if (safe) { auto next = safe->bench.plugin.model(); if (next.removeScene(number)) { safe->bench.plugin.apply(next, "Delete scene"); safe->bench.plugin.playScene(safe->bench.plugin.openScene() + 1); safe->bench.changed(); } } });
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(PopupMenu::Options());
}

// ---- Tiles ----

void Tiles::open(String t, std::vector<Tile> all, int c, Point<int> s) {
    title = std::move(t); tiles = std::move(all); columns = c; size = s; hover = { -1, -1 };
    resized(); setVisible(true); toFront(false); setWantsKeyboardFocus(true); grabKeyboardFocus(); startTimerHz(30);
}
void Tiles::resized() {
    places.clear(); headings.clear();
    constexpr int gap = 8, margin = 18;
    int y = 52, x = 0; String group;
    for (const auto& t : tiles) {
        if (t.group != group || x == columns) { if (!places.empty()) y += size.y + gap; x = 0; if (t.group != group) { group = t.group; headings.push_back({ group, y }); y += 22; } }
        places.push_back({ margin + x * (size.x + gap), y, size.x, size.y }); ++x;
    }
    card = getLocalBounds().withSizeKeepingCentre(margin * 2 + columns * (size.x + gap) - gap, y + size.y + margin);
    for (auto& p : places) p += card.getPosition();
}
void Tiles::paint(Graphics& g) {
    g.fillAll(theme::workspace.withAlpha(.72f));
    g.setColour(theme::panel); g.fillRoundedRectangle(card.toFloat(), 8); g.setColour(theme::border.brighter(.2f)); g.drawRoundedRectangle(card.toFloat().reduced(.5f), 8, 1);
    g.setColour(theme::text); g.setFont(font(18, true)); g.drawText(title, card.getX() + 18, card.getY() + 14, card.getWidth() - 36, 26, Justification::centredLeft);
    for (const auto& [name, y] : headings) if (name.isNotEmpty()) { g.setColour(theme::muted); g.setFont(font(13)); g.drawText(name, card.getX() + 18, card.getY() + y, 300, 18, Justification::centredLeft); }
    const float time = float(Time::getMillisecondCounter() % 600000) / 1000;
    for (size_t n = 0; n < tiles.size(); ++n) {
        const auto& t = tiles[n]; const auto r = places[n].toFloat().reduced(.5f); const bool over = places[n].contains(hover);
        const auto colour = theme::lanes[n % std::size(theme::lanes)];
        g.setColour(over || t.lit ? theme::control : theme::canvas); g.fillRoundedRectangle(r, 6); g.setColour(over ? colour : t.lit ? theme::accent.withAlpha(.6f) : theme::border); g.drawRoundedRectangle(r, 6, over ? 1.6f : 1.f);
        const bool words = t.words.isNotEmpty();
        auto inner = r.reduced(10, 8);
        auto text = inner.removeFromBottom(words ? 34.f : 17.f);
        { Graphics::ScopedSaveState save(g); g.reduceClipRegion(inner.toNearestInt().expanded(3)); t.draw(g, inner.withTrimmedBottom(6), over ? time : 0, colour); }
        g.setColour(theme::text); g.setFont(font(14, true)); g.drawText(t.title, text.removeFromTop(17), words ? Justification::centredLeft : Justification::centred);
        if (words) { g.setColour(theme::muted); g.setFont(font(12)); g.drawText(t.words, text, Justification::centredLeft); }
    }
}
void Tiles::mouseDown(const MouseEvent& e) {
    for (size_t n = 0; n < places.size(); ++n) if (places[n].contains(e.getPosition())) { const auto choose = tiles[n].choose; close(); choose(); return; }
    if (!card.contains(e.getPosition())) close();
}
bool Tiles::keyPressed(const KeyPress& k) { if (k == KeyPress::escapeKey) { close(); return true; } return false; }
