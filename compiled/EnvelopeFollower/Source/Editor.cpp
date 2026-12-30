#include "Editor.h"
using namespace juce;
using namespace theme;

EnvelopeEditor::EnvelopeEditor(EnvelopeProcessor& p) : AudioProcessorEditor(p), processor_(p), levels(p),
    lowCut(*p.lowCut, "Low cut", "Leaves out what is below this, so the envelope doesn't follow the bass.\nThe track's own sound isn't changed."),
    highCut(*p.highCut, "High cut", "Leaves out what is above this. Turn it down to follow only a kick drum.\nThe track's own sound isn't changed."),
    attack(*p.attack, "Attack", "How fast the envelope rises"), hold(*p.hold, "Hold", "How long it waits before it falls"), release(*p.release, "Release", "How long it takes to fall by 20 dB"),
    targets(*this, { "Moves", "The value when it's quiet", "The value when it's loud. Put it on the left to turn the parameter down.", "The sound doesn't move anything yet.",
        "Choose Map parameters, or turn on Learn and move a control.", "That's in another chain. Add an Envelope Follower there, and let it listen to this track.",
        "This parameter already has automation or modulation, so Envelope Follower is leaving it alone." }), powerLink(*p.on, power) {
    setLookAndFeel(&look);
    power.setTooltip("Off, the parameters rest where they are when it's quiet");
    source.setTooltip("The sound to follow. Choose another track and the send is made for you."); source.onClick = [this] { chooseSource(); };
    mode.setTooltip("Peak follows every hit. RMS follows loudness, and moves more smoothly.");
    mode.onClick = [this] { auto* m = processor_.mode; m->beginChangeGesture(); *m = 1 - m->getIndex(); m->endChangeGesture(); update(); };
    for (auto* c : std::initializer_list<Component*> { &power, &source, &mode, &levels, &lowCut, &highCut, &attack, &hold, &release, &targets }) addAndMakeVisible(c);
    addChildComponent(picker);
    setResizable(true, true);
    setResizeLimits(720, 470, 1800, 1400);
    setSize(880, 600);
    processor_.link.searchAgain(); processor_.refreshHost();
    update();
    startTimerHz(30);
}
EnvelopeEditor::~EnvelopeEditor() { stopTimer(); setLookAndFeel(nullptr); }

void EnvelopeEditor::update() {
    powerLink.sendInitialUpdate(); // an undo doesn't tell it
    levels.repaint(); targets.tick();
    mode.setButtonText(processor_.mode->getCurrentChoiceName());
    if (message.isNotEmpty() && Time::getMillisecondCounter() > messageUntil) message.clear();
    const auto words = message.isNotEmpty() ? message : "Listening to: " + processor_.sourceName();
    if (words != shown) { shown = words; source.setButtonText(words); source.setColour(TextButton::textColourOffId, message.isNotEmpty() ? warning : theme::text); }
}
std::vector<RangeList::Row> EnvelopeEditor::ranges() {
    std::vector<RangeList::Row> rows;
    for (const auto& t : processor_.targets()) rows.push_back({ t.output, t.guid, t.fx, t.name, t.param, t.from, t.to, t.curve, double(processor_.now()), -1, processor_.stateOf(t.output), lanes[size_t(t.output) % std::size(lanes)], {} });
    return rows;
}
env::Targets EnvelopeEditor::with(const RangeList::Row& r) const {
    auto next = processor_.targets();
    for (auto& t : next) if (t.output == r.id) { t.from = r.from; t.to = r.to; t.curve = r.curve; }
    return next;
}
void EnvelopeEditor::removeRange(int id) {
    auto next = processor_.targets();
    std::erase_if(next, [id](const auto& t) { return t.output == id; });
    processor_.apply(next, "Remove parameter");
}
bool EnvelopeEditor::mapRange(const std::string& guid, int parameter) {
    auto next = processor_.targets();
    if (!processor_.map(next, guid, parameter)) return false;
    processor_.apply(next, "Map parameter");
    return true;
}
void EnvelopeEditor::listenTo(const String& guid) {
    message = processor_.listenTo(guid);
    messageUntil = Time::getMillisecondCounter() + 5000;
    update();
}
void EnvelopeEditor::chooseSource() {
    PopupMenu m;
    const SafePointer<EnvelopeEditor> safe(this);
    const bool side = processor_.input->getIndex() == 1;
    m.addItem("This track", true, !side, [safe] { if (safe) safe->listenTo({}); });
    const auto now = processor_.link.listening();
    const auto hears = [&](const String& guid) { return std::any_of(now.begin(), now.end(), [&](const auto& t) { return t.guid == guid; }); };
    if (!side && !now.empty()) m.addItem("What is sent to the sidechain", [safe] { if (safe) { auto* i = safe->processor_.input; i->beginChangeGesture(); *i = 1; i->endChangeGesture(); safe->processor_.refreshHost(); } });
    const auto tracks = processor_.link.tracks();
    m.addSectionHeader("Another track");
    if (tracks.empty()) m.addItem("There are no other tracks", false, false, nullptr);
    for (const auto& t : tracks) {
        PopupMenu::Item item(t.name + (t.feedsBack ? "  (hears this track)" : ""));
        item.setEnabled(!t.feedsBack).setTicked(side && hears(t.guid)).setAction([safe, guid = t.guid] { if (safe) safe->listenTo(guid); });
        if (!t.colour.isTransparent()) item.setColour(t.feedsBack ? dim : t.colour.interpolatedWith(theme::text, .35f));
        m.addItem(item);
    }
    m.setLookAndFeel(&look);
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(source).withMinimumWidth(source.getWidth()));
}
void EnvelopeEditor::openPicker() {
    processor_.refreshHost();
    const auto& have = processor_.targets();
    Picker::Request request { "Map parameters", "The effects beside this one, on the same track.", "Search effects and parameters", "Map", "", {}, env::maxTargets - int(have.size()), {}, {} };
    std::vector<std::pair<std::string, int>> places;
    for (const auto& fx : processor_.link.chain()) {
        if (fx.self) continue;
        const auto guid = fx.guid.toStdString(); const auto place = String(fx.index + 1).paddedLeft('0', 2);
        request.groups.push_back({ "Effects", place, fx.name, {} });
        for (const auto& p : processor_.link.parameters(fx)) {
            Picker::Row row { place, p.name, fx.name, {}, false, int(request.groups.size()) - 1 };
            if (std::any_of(have.begin(), have.end(), [&](const auto& t) { return t.guid == guid && t.param == p.index; })) row.reason = "Already mapped";
            else if (p.taken) row.reason = "Already automated";
            request.rows.push_back(std::move(row)); places.push_back({ guid, p.index });
        }
    }
    request.done = [this, places](const std::vector<int>& picked) {
        processor_.refreshHost();
        auto next = processor_.targets();
        for (int i : picked) processor_.map(next, places[size_t(i)].first, places[size_t(i)].second);
        processor_.apply(next, picked.size() == 1 ? "Map parameter" : "Map parameters"); targets.scrollToEnd();
    };
    picker.open(std::move(request));
}

void EnvelopeEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    const float h[] { 6, 20, 14, 9, 5 };
    for (int i = 0; i < 5; ++i) { g.setColour(accent.withAlpha(.45f)); g.fillRoundedRectangle(badge.getX() + 5.5f + float(i) * 5, badge.getBottom() - 7 - h[i], 3, h[i], 1.2f); }
    Path curve; curve.startNewSubPath(badge.getX() + 5, badge.getBottom() - 12); curve.lineTo(badge.getX() + 12, badge.getY() + 6.5f); curve.quadraticTo(badge.getX() + 17, badge.getBottom() - 12, badge.getRight() - 5, badge.getBottom() - 11);
    g.setColour(solo); g.strokePath(curve, PathStrokeType(2, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("ENVELOPE / FOLLOWER", 62, 9, 250, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("Moves controls with sound", 62, 30, 250, 16, Justification::centredLeft);
}
void EnvelopeEditor::paintOverChildren(Graphics& g) { // the source button opens a menu
    if (picker.isVisible()) return;
    const auto c = source.getBounds().removeFromRight(28).getCentre().toFloat();
    Path arrow; arrow.startNewSubPath(c.x - 4, c.y - 2); arrow.lineTo(c.x, c.y + 2); arrow.lineTo(c.x + 4, c.y - 2);
    g.setColour(muted); g.strokePath(arrow, PathStrokeType(1.5f));
}
void EnvelopeEditor::resized() {
    picker.setBounds(getLocalBounds());
    power.setBounds(getWidth() - 82, 13, 68, 30);
    source.setBounds(jmax(300, getWidth() - 388), 13, jmin(290, getWidth() - 398), 30);
    auto area = getLocalBounds().withTrimmedTop(68).reduced(14, 0).withTrimmedBottom(14);
    levels.setBounds(area.removeFromTop(jmax(170, area.getHeight() * 43 / 100))); area.removeFromTop(8);
    auto bars = area.removeFromTop(26); area.removeFromTop(10);
    mode.setBounds(bars.removeFromLeft(60)); bars.removeFromLeft(8);
    int left = 5; for (auto* c : { &attack, &hold, &release, &lowCut, &highCut }) { const int w = (bars.getWidth() + 8) / left--; c->setBounds(bars.removeFromLeft(w - 8)); bars.removeFromLeft(8); }
    targets.setBounds(area);
}
