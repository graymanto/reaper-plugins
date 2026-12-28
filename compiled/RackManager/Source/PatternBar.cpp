#include "PatternBar.h"
using namespace juce;
using theme::utf8;

PatternBar::PatternBar(RackProcessor& p) : processor(p) {
    addAndMakeVisible(follow);
    addAndMakeVisible(timing);
    follow.setWantsKeyboardFocus(false);
    follow.setTooltip("On: the editor shows the pattern that's playing, and clicking a tab plays it. Off: clicking a tab only opens it for editing.");
    follow.onClick = [this] { processor.follow = !processor.follow; tick(); };
    timing.addItem("Switch at next bar", 1);
    timing.addItem("Switch at once", 2);
    timing.setTooltip("When a change of pattern takes effect during playback");
    timing.onChange = [this] {
        auto next = processor.sequence();
        next.switchAtBar = timing.getSelectedId() != 2;
        processor.apply(std::move(next), "Pattern switching");
    };
    tick();
}
void PatternBar::resized() {
    auto r = getLocalBounds().reduced(0, 1);
    timing.setBounds(r.removeFromRight(148));
    r.removeFromRight(6);
    follow.setBounds(r.removeFromRight(66));
}
std::vector<int> PatternBar::numbers() const {
    std::vector<int> result;
    for (int n = 0; n < rack::maxPatterns; ++n) if (processor.sequence().hasPattern(n)) result.push_back(n);
    return result;
}
int PatternBar::tabWidth() const {
    const int room = (timelineShown() ? timelineTab().getX() : follow.getX()) - height - 14;
    return jlimit(24, 130, room / jmax(1, processor.sequence().patternCount()));
}
int PatternBar::numberAt(Point<int> p) const {
    const auto all = numbers();
    for (int i = 0; i < int(all.size()); ++i) if (tab(i).contains(p)) return all[size_t(i)];
    return -1;
}

void PatternBar::tick() {
    follow.setToggleState(processor.follow, dontSendNotification);
    timing.setSelectedId(processor.sequence().switchAtBar ? 1 : 2, dontSendNotification);
    repaint();
}

void PatternBar::paint(Graphics& g) {
    const auto& s = processor.sequence();
    const auto all = numbers();
    const int playing = processor.playingPattern(), wanted = processor.chosenPattern();
    const auto mouse = getMouseXYRelative();
    for (int i = 0; i < int(all.size()); ++i) {
        const int n = all[size_t(i)];
        const auto r = tab(i);
        const auto f = r.toFloat().reduced(.5f);
        const bool open = n == s.pattern, over = isMouseOver() && r.contains(mouse);
        g.setColour((open ? theme::accentDark : theme::control).brighter(over ? .08f : 0.f)); g.fillRoundedRectangle(f, 5);
        g.setColour(open ? theme::accent.withAlpha(.5f) : theme::border); g.drawRoundedRectangle(f, 5, 1);
        if (n == wanted && n != playing) {
            const auto phase = float(Time::getMillisecondCounter() % 600) / 600.f;
            g.setColour(theme::accent.withAlpha(.35f + .65f * std::abs(phase * 2 - 1))); g.drawRoundedRectangle(f.reduced(.5f), 5, 2);
        }
        auto inside = r.reduced(r.getWidth() > 60 ? 9 : 4, 0);
        const bool roomy = inside.getWidth() > 40;
        if (n == playing) {
            Path arrow;
            if (roomy) {
                const float x = float(inside.getX()), y = float(r.getCentreY());
                arrow.addTriangle(x, y - 4.5f, x, y + 4.5f, x + 7, y);
                inside.removeFromLeft(12);
            } else arrow.addRectangle(f.getX() + 5, f.getBottom() - 4, f.getWidth() - 10, 2);
            g.setColour(theme::accent); g.fillPath(arrow);
        }
        const auto& name = *s.nameOf(n);
        const auto number = String(n + 1);
        g.setFont(theme::font(13, open));
        g.setColour(open ? theme::accent : theme::text);
        const auto label = name.empty() ? (roomy ? "Pattern " + number : number) : roomy ? number + "  " + utf8(name) : number;
        g.drawText(label, inside, roomy ? Justification::centredLeft : Justification::centred, true);
    }
    if (timelineShown()) {
        const auto r = timelineTab();
        const auto f = r.toFloat().reduced(.5f);
        const bool open = processor.timelineOpen();
        g.setColour((open ? theme::accentDark : theme::control).brighter(isMouseOver() && r.contains(mouse) ? .08f : 0.f)); g.fillRoundedRectangle(f, 5);
        g.setColour(open ? theme::accent.withAlpha(.5f) : theme::border); g.drawRoundedRectangle(f, 5, 1);
        if (s.playSong && s.songHasBlocks()) {
            Path arrow;
            arrow.addTriangle(f.getX() + 9, f.getCentreY() - 4.5f, f.getX() + 9, f.getCentreY() + 4.5f, f.getX() + 16, f.getCentreY());
            g.setColour(theme::accent); g.fillPath(arrow);
        }
        g.setColour(open ? theme::accent : theme::text); g.setFont(theme::font(13, open));
        g.drawText("Timeline", r.withTrimmedLeft(21), Justification::centredLeft);
    }
    if (int(all.size()) < rack::maxPatterns) theme::drawPill(g, plus().withSizeKeepingCentre(28, 28), "+", false, theme::accent, theme::accentDark, isMouseOver() && plus().contains(mouse));
}

void PatternBar::open(int number) {
    if (processor.midiChooses() && number != processor.playingPattern()) processor.follow = false; // or it would flip straight back
    if (processor.follow) processor.choosePattern(number);
    processor.openPattern(number);
    if (onOpen) onOpen();
    repaint();
}
void PatternBar::toggleTimeline() {
    if (processor.timelineOpen()) {
        const int chosen = processor.chosenPattern();
        processor.openPattern(processor.sequence().hasPattern(chosen) ? chosen : numbers().front());
    } else processor.openTimeline();
    if (onOpen) onOpen();
    repaint();
}
void PatternBar::add(bool copy) {
    auto next = processor.sequence();
    if (processor.timelineOpen()) next.openPattern(processor.chosenPattern());
    const int number = next.addPattern(copy);
    if (number < 0) return;
    processor.apply(std::move(next), "Add pattern");
    open(number);
}

void PatternBar::mouseUp(const MouseEvent& e) {
    if (e.mouseWasDraggedSinceMouseDown() || e.getNumberOfClicks() > 1) return;
    const auto p = e.getPosition();
    const int number = numberAt(p);
    if (number >= 0) { if (e.mods.isPopupMenu()) showMenu(number); else open(number); }
    else if (timelineShown() && timelineTab().contains(p)) toggleTimeline();
    else if (plus().contains(p) && processor.sequence().patternCount() < rack::maxPatterns) add(true);
}
void PatternBar::mouseDoubleClick(const MouseEvent& e) {
    const int number = numberAt(e.getPosition());
    if (number >= 0) rename(number);
}

void PatternBar::showMenu(int number) {
    PopupMenu m;
    const SafePointer<PatternBar> safe(this);
    const bool room = processor.sequence().patternCount() < rack::maxPatterns;
    m.addItem("Rename...", [safe, number] { if (safe) safe->rename(number); });
    m.addItem("Duplicate", room, false, [safe, number] { if (safe) { safe->processor.openPattern(number); safe->add(true); } });
    m.addItem("New blank pattern", room, false, [safe] { if (safe) safe->add(false); });
    m.addSeparator();
    m.addItem("Delete", processor.sequence().patternCount() > 1, false, [safe, number] {
        if (!safe) return;
        auto& p = safe->processor;
        auto next = p.sequence();
        if (!next.removePattern(number)) return;
        p.apply(std::move(next), "Delete pattern");
        if (p.chosenPattern() == number) p.choosePattern(p.sequence().pattern);
        if (safe->onOpen) safe->onOpen();
    });
    m.setLookAndFeel(&getLookAndFeel());
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMousePosition());
}

void PatternBar::rename(int number) {
    const auto all = numbers();
    const auto found = std::find(all.begin(), all.end(), number);
    if (found == all.end()) return;
    renaming = std::make_unique<TextEditor>();
    renaming->setComponentID(String(number));
    renaming->setFont(theme::font(13));
    renaming->setText(utf8(*processor.sequence().nameOf(number)));
    renaming->setTextToShowWhenEmpty("Pattern " + String(number + 1), theme::dim);
    const auto r = tab(int(found - all.begin()));
    renaming->setBounds(r.withWidth(jmax(120, r.getWidth())).constrainedWithin(getLocalBounds()).reduced(0, 3));
    addAndMakeVisible(*renaming);
    renaming->onReturnKey = [this] { finishRename(true); };
    renaming->onEscapeKey = [this] { finishRename(false); };
    renaming->onFocusLost = [this] { finishRename(true); };
    renaming->grabKeyboardFocus();
    renaming->selectAll();
}
void PatternBar::finishRename(bool keep) {
    if (!renaming) return;
    const auto editor = std::move(renaming); // cleared first, because removing it reports lost focus
    if (!keep) return;
    auto next = processor.sequence();
    if (auto* name = next.nameOf(editor->getComponentID().getIntValue())) {
        *name = editor->getText().trim().substring(0, 200).toStdString();
        processor.apply(std::move(next), "Rename pattern");
    }
}

String PatternBar::getTooltip() {
    const auto p = getMouseXYRelative();
    const int number = numberAt(p);
    if (timelineShown() && timelineTab().contains(p)) return "Blocks for one place in the song. Lanes with nothing drawn there play their pattern.";
    if (number < 0) return plus().contains(p) ? "Add a copy of this pattern" : String();
    const auto& name = *processor.sequence().nameOf(number);
    return (name.empty() ? String() : String(number + 1) + "  " + utf8(name) + ". ") + "Double-click to rename, right-click for more.";
}
