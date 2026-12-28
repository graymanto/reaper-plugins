#include "ChainView.h"
using namespace juce;
using theme::utf8;

namespace {
constexpr int fades[] { 5, 10, 20, 50, 100, 250, 500, 1000, 2000 };
constexpr int byPattern = 1 + rack::maxMacros + 1; // in the source box, after the Chain control and the macros
}

ChainStrip::ChainStrip(RackProcessor& p) : processor(p) {
    for (auto* c : std::initializer_list<Component*> { &source, &fade, &add, &fix }) { addAndMakeVisible(c); c->setWantsKeyboardFocus(false); }
    source.setTooltip("What moves the blend. The Chain control can be automated in REAPER.");
    source.onChange = [this] {
        const int id = source.getSelectedId();
        if (id <= 0) return;
        auto next = processor.sequence();
        next.chainSource = id == 1 ? rack::ChainSource::selector : id == byPattern ? rack::ChainSource::pattern : rack::ChainSource::macro;
        if (next.chainSource == rack::ChainSource::macro) next.chainMacro = id - 2;
        processor.apply(std::move(next), "Blend chains by");
    };
    for (int ms : fades) fade.addItem("Crossfade " + (ms < 1000 ? String(ms) + " ms" : String(ms / 1000) + " s"), ms);
    fade.setTooltip("How long a jump from one chain to another takes");
    fade.onChange = [this] {
        if (fade.getSelectedId() <= 0) return;
        auto next = processor.sequence();
        next.chainFadeMs = fade.getSelectedId();
        processor.apply(std::move(next), "Chain crossfade");
    };
    add.onClick = [this] { showAddMenu(); };
    fix.onClick = [this] { processor.tidyChains(); };
    fix.setTooltip("Something in REAPER's FX chain has come between the chains, or they no longer run in parallel, so they don't mix properly.");
    fix.setToggleState(true, dontSendNotification);
    tick();
}

void ChainStrip::resized() {
    finishRename(true);
    auto r = getLocalBounds().reduced(10, 10);
    auto right = r.removeFromRight(controls - 20);
    source.setBounds(right.removeFromTop(32));
    fade.setBounds(right.removeFromBottom(32));
    r.removeFromRight(10);
    add.setBounds(r.removeFromRight(104).removeFromTop(cardHeight));
    fix.setBounds(add.getX(), getHeight() - 32, 104, 24);
}

void ChainStrip::tick() {
    const auto& s = processor.sequence();
    if (!source.isPopupActive()) {
        for (int id = 1; id <= byPattern; ++id) {
            const auto& name = id > 1 && id < byPattern ? s.macros[size_t(id - 2)].name : std::string();
            const auto text = id == 1 ? String("Blend by Chain control") : id == byPattern ? String("Blend by pattern")
                : "Blend by " + (name.empty() ? "Macro " + String(id - 1) : utf8(name));
            if (source.getNumItems() < id) source.addItem(text, id);
            else if (source.getItemText(id - 1) != text) source.changeItemText(id, text);
        }
        const int id = s.chainSource == rack::ChainSource::selector ? 1 : s.chainSource == rack::ChainSource::pattern ? byPattern : s.chainMacro + 2;
        if (source.getSelectedId() != id || source.getText() != source.getItemText(id - 1)) { source.setSelectedId(0, dontSendNotification); source.setSelectedId(id, dontSendNotification); }
    }
    fade.setSelectedId(roundToInt(s.chainFadeMs), dontSendNotification);
    const bool any = !chains().empty();
    source.setEnabled(any); fade.setEnabled(any);
    add.setEnabled(processor.host.connected() && int(chains().size()) < rack::maxChains);
    fix.setVisible(any && processor.host.connected() && !processor.chainsTidy());
    repaint();
}

Rectangle<int> ChainStrip::card(int index) const {
    const int count = jmax(1, int(chains().size())), width = jmin(190, room() / count);
    return { 10 + index * width, 10, width - 6, cardHeight };
}
int ChainStrip::cardAt(Point<int> p) const {
    for (int i = 0; i < int(chains().size()); ++i) if (card(i).contains(p)) return i;
    return -1;
}
float ChainStrip::xOf(double position) const {
    const auto& all = chains();
    const auto centre = [&](size_t i) { return float(card(int(i)).getCentreX()); };
    for (size_t i = 0; i < all.size(); ++i) {
        const double here = all[i].number + 1;
        if (position > here) continue;
        if (i == 0) return centre(0);
        const double last = all[i - 1].number + 1;
        return centre(i - 1) + float((position - last) / (here - last)) * (centre(i) - centre(i - 1));
    }
    return centre(jmax(size_t(1), all.size()) - 1);
}
double ChainStrip::positionAt(float x) const {
    const auto& all = chains();
    for (size_t i = 0; i < all.size(); ++i) {
        const float here = float(card(int(i)).getCentreX());
        if (std::abs(x - here) < 6) return all[i].number + 1; // settles on a chain
        if (x > here) continue;
        if (i == 0) return all[0].number + 1;
        const float last = float(card(int(i) - 1).getCentreX());
        return all[i - 1].number + 1 + double((x - last) / (here - last)) * (all[i].number - all[i - 1].number);
    }
    return all.back().number + 1;
}

void ChainStrip::paint(Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(theme::panel); g.fillRoundedRectangle(bounds, 5);
    g.setColour(theme::border); g.drawRoundedRectangle(bounds.reduced(.5f), 5, 1);
    const auto& all = chains();
    if (all.empty()) {
        const Rectangle<int> text(16, 0, room() - 10, height);
        g.setColour(theme::text); g.setFont(theme::font(14.5f, true)); g.drawText("Run effects side by side", text.withTrimmedTop(24).withHeight(20), Justification::left);
        g.setColour(theme::muted); g.setFont(theme::font(13)); g.drawText("Then switch between them, or blend, such as clean with crushed.", text.withTrimmedTop(46).withHeight(20), Justification::left);
        return;
    }
    const auto mouse = getMouseXYRelative();
    const double position = processor.chainPosition();
    for (int i = 0; i < int(all.size()); ++i) {
        const auto& chain = all[size_t(i)];
        const auto r = card(i);
        const auto f = r.toFloat().reduced(.5f);
        const Colour colour(chain.colour);
        const float level = processor.chainLevel(chain.number);
        const bool over = isMouseOver() && r.contains(mouse), heard = level > .001f;
        g.setColour(theme::control.brighter(over ? .06f : 0.f)); g.fillRoundedRectangle(f, 5);
        {
            Graphics::ScopedSaveState save(g);
            Path shape; shape.addRoundedRectangle(f, 5); g.reduceClipRegion(shape);
            g.setColour(colour.withAlpha(.3f)); g.fillRect(f.withWidth(f.getWidth() * level)); // how much of it is sounding
            g.setColour(colour.withAlpha(heard ? 1.f : .45f)); g.fillRect(f.withHeight(3));
        }
        g.setColour(heard ? colour.withAlpha(.7f) : theme::border); g.drawRoundedRectangle(f, 5, 1);
        const bool roomy = r.getWidth() > 90;
        auto inside = r.reduced(roomy ? 10 : 6, 0).withTrimmedRight(roomy ? 16 : 0);
        g.setColour(heard ? theme::text : theme::muted); g.setFont(theme::font(13.5f, true));
        const auto name = chain.name.empty() ? "Chain " + String(chain.number + 1) : utf8(chain.name);
        g.drawText(roomy ? String(chain.number + 1) + "  " + name : name, inside.withY(r.getY() + 9).withHeight(18), Justification::left);
        const auto link = processor.chainLink(chain.number);
        String detail = String(roundToInt(level * 100)) + "%";
        if (chain.level < .999) detail += chain.level > 0 ? "   (" + String(roundToInt(Decibels::gainToDecibels(chain.level))) + " dB)" : "   (muted)";
        g.setColour(heard ? theme::muted : theme::dim);
        if (processor.host.connected() && link != ReaperHost::Link::ok) {
            detail = link == ReaperHost::Link::missing ? "! Missing" : link == ReaperHost::Link::conflict ? "! Wet is automated" : link == ReaperHost::Link::lost ? "! Link removed" : "Released";
            g.setColour(link == ReaperHost::Link::missing ? theme::error : theme::warning);
        }
        g.setFont(theme::font(11.5f)); g.drawText(detail, inside.withY(r.getY() + 28).withHeight(15), Justification::left);
        if (roomy) theme::drawDots(g, dots(i).reduced(2, 13), over && dots(i).contains(mouse));
    }
    if (all.size() < 2) return;
    // The blend slider, with a stop under each chain.
    const float y = float(height - 16), first = xOf(all.front().number + 1), last = xOf(all.back().number + 1), x = xOf(position);
    g.setColour(theme::raised); g.fillRoundedRectangle(first, y - 2, last - first, 4, 2);
    for (const auto& chain : all) { g.setColour(Colour(chain.colour)); g.fillEllipse(Rectangle<float>(8, 8).withCentre({ xOf(chain.number + 1), y })); }
    if (position > 0) {
        const auto handle = Rectangle<float>(18, 18).withCentre({ x, y });
        g.setColour(theme::workspace); g.fillEllipse(handle.expanded(2));
        g.setColour(theme::text); g.fillEllipse(handle);
        g.setColour(theme::accentDark); g.fillEllipse(handle.reduced(5));
    }
}

void ChainStrip::begin() {
    dragging = true;
    before = processor.sequence();
    if (before.chainSource == rack::ChainSource::selector) processor.chain->beginChangeGesture();
    if (before.chainSource == rack::ChainSource::macro) processor.macros[size_t(before.chainMacro)]->beginChangeGesture();
}
void ChainStrip::set(double position) {
    const auto& s = processor.sequence();
    if (s.chainSource == rack::ChainSource::selector) *processor.chain = float(position);
    else if (s.chainSource == rack::ChainSource::macro) {
        const float first = xOf(chains().front().number + 1), last = xOf(chains().back().number + 1); // cards are evenly spaced, as the macro's sweep is
        processor.macros[size_t(s.chainMacro)]->setValueNotifyingHost(last > first ? (xOf(position) - first) / (last - first) : 0.f);
    } else {
        auto next = s;
        if (auto* at = next.chainAtOf(processor.patternShown())) { *at = position; processor.preview(next); }
    }
    repaint();
}
void ChainStrip::endDrag() {
    if (!dragging) return;
    dragging = false;
    if (before.chainSource == rack::ChainSource::selector) processor.chain->endChangeGesture();
    else if (before.chainSource == rack::ChainSource::macro) processor.macros[size_t(before.chainMacro)]->endChangeGesture();
    else processor.applyFrom(before, processor.sequence(), "Pattern's chain");
}

void ChainStrip::mouseDown(const MouseEvent& e) {
    finishRename(true);
    endDrag();
    const auto p = e.getPosition();
    const int i = cardAt(p);
    if (i >= 0 && (e.mods.isPopupMenu() || (card(i).getWidth() > 90 && dots(i).contains(p)))) { showMenu(i); return; }
    if (e.mods.isPopupMenu() || chains().size() < 2) return;
    if (i >= 0) { begin(); set(chains()[size_t(i)].number + 1); endDrag(); }
    else if (p.y > 10 + cardHeight && float(p.x) > xOf(1) - 14 && p.x < room()) { begin(); set(positionAt(e.position.x)); }
}
void ChainStrip::mouseDrag(const MouseEvent& e) { if (dragging) set(positionAt(e.position.x)); }
void ChainStrip::mouseUp(const MouseEvent&) { endDrag(); }
void ChainStrip::mouseDoubleClick(const MouseEvent& e) {
    const int i = cardAt(e.getPosition());
    if (i >= 0 && !dots(i).contains(e.getPosition())) processor.host.open(chains()[size_t(i)].fxGuid);
}
String ChainStrip::getTooltip() {
    const auto p = getMouseXYRelative();
    if (cardAt(p) >= 0) return "Click to hear this chain alone. Double-click to open it in REAPER and change its effects.";
    return chains().size() > 1 && p.y > 10 + cardHeight ? "Drag to blend from one chain to the next" : String();
}

void ChainStrip::change(int number, const String& name, const std::function<void(rack::Chain&)>& edit) {
    auto next = processor.sequence();
    for (auto& chain : next.chains) if (chain.number == number) edit(chain);
    processor.apply(std::move(next), name);
}

void ChainStrip::showAddMenu() {
    PopupMenu m;
    m.addItem("From effects in this chain...", [safe = SafePointer<ChainStrip>(this)] { if (safe && safe->onPick) safe->onPick(); });
    m.addItem(chains().empty() ? "Empty, for the clean sound" : "Empty", [safe = SafePointer<ChainStrip>(this)] { if (safe) safe->processor.addChain({}); });
    m.setLookAndFeel(&getLookAndFeel());
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(add));
}
void ChainStrip::showMenu(int index) {
    const auto chain = chains()[size_t(index)];
    const SafePointer<ChainStrip> safe(this);
    PopupMenu m;
    m.addItem("Open in REAPER", processor.host.find(chain.fxGuid) != nullptr, false, [safe, guid = chain.fxGuid] { if (safe) safe->processor.host.open(guid); });
    m.addItem("Rename...", [safe, index] { if (safe) safe->rename(index); });
    PopupMenu levels;
    for (int dB : { 0, -1, -2, -3, -4, -6, -9, -12, -18, -24 }) {
        const double gain = Decibels::decibelsToGain(double(dB));
        levels.addItem(String(dB) + " dB", true, std::abs(chain.level - gain) < 1e-3, [safe, n = chain.number, gain] {
            if (safe) safe->change(n, "Chain level", [gain](auto& c) { c.level = gain; }); });
    }
    m.addSubMenu("Level", levels);
    m.addSeparator();
    const auto link = processor.chainLink(chain.number);
    if (link != ReaperHost::Link::ok)
        m.addItem("Connect again", link != ReaperHost::Link::missing, false, [safe, n = chain.number] { if (safe) safe->processor.reconnect(RackProcessor::none, RackProcessor::none, n); });
    m.addItem("Remove, and bypass its effects", [safe, n = chain.number] { if (safe) safe->processor.removeChain(n); });
    m.setLookAndFeel(&getLookAndFeel());
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(card(index))));
}

void ChainStrip::rename(int index) {
    if (!isPositiveAndBelow(index, int(chains().size()))) return;
    const auto& chain = chains()[size_t(index)];
    renaming = std::make_unique<TextEditor>();
    renaming->setComponentID(String(chain.number));
    renaming->setFont(theme::font(13.5f));
    renaming->setText(utf8(chain.name));
    renaming->setBounds(card(index).reduced(4, 0).withY(card(index).getY() + 6).withHeight(26));
    addAndMakeVisible(*renaming);
    renaming->onReturnKey = [this] { finishRename(true); };
    renaming->onEscapeKey = [this] { finishRename(false); };
    renaming->onFocusLost = [this] { finishRename(true); };
    renaming->grabKeyboardFocus();
    renaming->selectAll();
}
void ChainStrip::finishRename(bool keep) {
    if (!renaming) return;
    const auto editor = std::move(renaming); // cleared first, because removing it reports lost focus
    const auto name = editor->getText().trim().substring(0, 200);
    if (!keep || name.isEmpty()) return;
    const int number = editor->getComponentID().getIntValue();
    for (const auto& chain : chains()) if (chain.number == number && utf8(chain.name) != name) {
        processor.host.rename(chain.fxGuid, name);
        change(number, "Rename chain", [&](auto& c) { c.name = name.toStdString(); });
        return;
    }
}
