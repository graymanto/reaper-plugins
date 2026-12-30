#include "PadKeys.h"
using namespace juce;
using namespace theme;
using chords::Pad;

var pack(const Carried& c) { chords::Set s {}; s[0] = c.pad; return "chord|" + String(c.from) + "|" + PadProcessor::toText(s); }
std::optional<Carried> unpack(const var& v) {
    const auto parts = StringArray::fromTokens(v.toString(), "|", "");
    if (parts.size() != 3 || parts[0] != "chord") return {};
    return Carried { parts[1].getIntValue(), PadProcessor::fromText(parts[2])[0] };
}
ScaledImage chip(const String& name) {
    const auto f = font(15, true);
    const int w = roundToInt(GlyphArrangement::getStringWidth(f, name)) + 26, h = 30;
    Image image(Image::ARGB, w * 2, h * 2, true);
    Graphics g(image); g.addTransform(AffineTransform::scale(2));
    drawPill(g, { 0, 0, w, h }, {}, true, accent, accentDark, false);
    g.setColour(accent); g.setFont(f); g.drawText(name, 0, 0, w, h, Justification::centred);
    return ScaledImage(image, 2);
}

PadKeys::PadKeys(PadProcessor& p) : pads(p) { setTooltip(" "); }

Rectangle<float> PadKeys::area(int k) const {
    const float w = float(getWidth()) / float(shown / 12 * 7), h = float(getHeight());
    int whites = 0; for (int p = pads.first; p < k; ++p) whites += !isBlack(p);
    if (isBlack(k)) return { float(whites) * w - w * .36f, 0, w * .72f, h * .58f };
    return Rectangle<float>(float(whites) * w, 0, w, h).reduced(1.5f, 0);
}
int PadKeys::keyAt(Point<int> at) const {
    for (bool black : { true, false }) for (int k = pads.first; k < jmin(128, pads.first + shown); ++k) if (isBlack(k) == black && area(k).contains(at.toFloat())) return k;
    return -1;
}
void PadKeys::tick() {
    const auto k = pads.key();
    if (pads.changes() == seen && pads.playing() == playing && pads.learning() == learning && pads.first == seenFirst && pads.set() == seenSet && pads.selected == seenSelected && k == key && pads.on->get() == on && pads.transpose->get() == seenTranspose) return;
    seen = pads.changes(); playing = pads.playing(); learning = pads.learning(); seenFirst = pads.first; seenSet = pads.set(); seenSelected = pads.selected; key = k; on = pads.on->get(); seenTranspose = pads.transpose->get();
    repaint();
}
String PadKeys::getTooltip() {
    const int k = keyAt(getMouseXYRelative());
    if (k < 0) return {};
    return pads.pad(k).on() ? "Click to hear it, drag it to another key, or hold Alt to drag a copy.\nRight-click for more." : "Click to give this key a chord.\nRight-click for more.";
}

void PadKeys::paint(Graphics& g) {
    for (bool black : { false, true }) for (int k = pads.first; k < jmin(128, pads.first + shown); ++k) {
        if (isBlack(k) != black) continue;
        const auto& pad = pads.pad(k);
        const auto r = area(k);
        const bool chosen = k == pads.selected, sounds = k == playing, learns = k == learning;
        // Keys: darker than the chords on them, black ones darker still
        auto fill = black ? workspace : control;
        if (k == hovered) fill = fill.brighter(.06f);
        g.setColour(fill); g.fillRoundedRectangle(r, 6);
        g.setColour(black ? border : hairline); g.drawRoundedRectangle(r.reduced(.5f), 6, 1);
        const auto plate = black ? r.reduced(4).withTrimmedBottom(18) : r.reduced(5).withTrimmedBottom(20).withTrimmedTop(r.getHeight() * .58f);
        if (pad.on()) {
            const auto tint = lanes[size_t(pads.set() % 8)];
            const float strength = on ? 1.f : .4f;
            g.setColour(sounds ? accent : (black ? accentDark.darker(.25f) : accentDark).withMultipliedAlpha(strength)); g.fillRoundedRectangle(plate, 5);
            g.setColour(sounds ? accent : tint.withAlpha(.35f * strength)); g.drawRoundedRectangle(plate.reduced(.5f), 5, 1);
            // The root large, what kind of chord it is below
            const auto name = String(chords::nameOf(pad, key, pads.transpose->get()));
            int split = 1; if (name.length() > 1 && (name[1] == '#' || name[1] == 'b')) split = 2;
            const auto above = name.substring(0, split), below = name.substring(split);
            const float big = black ? 17.f : 22.f, small = black ? 11.f : 13.f;
            auto words = plate.withSizeKeepingCentre(plate.getWidth() - 4, big + (below.isEmpty() ? 0 : small + 3));
            g.setColour(sounds ? workspace : theme::text.withMultipliedAlpha(strength)); g.setFont(font(big, true)); g.drawText(above, words.removeFromTop(big), Justification::centred, false);
            if (below.isNotEmpty()) { g.setColour(sounds ? workspace : accent.withMultipliedAlpha(strength)); g.setFont(font(small, true)); g.drawFittedText(below, words.toNearestInt(), Justification::centred, 1, .7f); }
        } else if (k == hovered || learns) {
            g.setColour(dim); g.drawRoundedRectangle(plate.reduced(.5f), 5, 1);
            g.setFont(font(20)); if (!learns) g.drawText("+", plate, Justification::centred);
        }
        if (learns) { g.setColour(soloDark); g.fillRoundedRectangle(plate, 5); g.setColour(solo); g.drawRoundedRectangle(plate.reduced(.5f), 5, 1.5f); g.setFont(font(12.5f, true)); g.drawFittedText("Play it", plate.toNearestInt(), Justification::centred, 2); }
        if (chosen) { g.setColour(accent); g.drawRoundedRectangle(r.reduced(1), 6, 2); }
        if (k == target) { g.setColour(solo); g.drawRoundedRectangle(r.reduced(1), 6, 2.5f); }
        g.setColour(chosen ? accent : dim); g.setFont(font(11)); g.drawText(keyName(k), r.withTop(r.getBottom() - 19).withTrimmedBottom(3), Justification::centred);
    }
}

void PadKeys::mouseDown(const MouseEvent& e) {
    const int k = keyAt(e.getPosition());
    if (k < 0) return;
    pads.selected = k; if (onSelect) onSelect();
    if (e.mods.isPopupMenu()) { menu(k); return; }
    if (pads.pad(k).on()) pads.hear(pads.pad(k), k);
}
void PadKeys::mouseDrag(const MouseEvent& e) {
    if (e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6) return;
    auto* box = DragAndDropContainer::findParentDragContainerFor(this);
    const int k = keyAt(e.getMouseDownPosition());
    if (!box || box->isDragAndDropActive() || k < 0 || !pads.pad(k).on()) return;
    pads.hush();
    box->startDragging(pack({ k, pads.pad(k) }), this, chip(String(chords::nameOf(pads.pad(k), pads.key(), pads.transpose->get()))));
}
void PadKeys::mouseUp(const MouseEvent&) { pads.hush(); }
void PadKeys::itemDropped(const SourceDetails& d) {
    const int k = keyAt(d.localPosition);
    aim(-1);
    const auto c = unpack(d.description);
    if (!c || k < 0 || k == c->from) return;
    pads.selected = k;
    if (c->from < 0 || ModifierKeys::currentModifiers.isAltDown()) pads.change(k, c->pad, "Chord Pads: Place chord");
    else { auto next = pads.pads(); std::swap(next[size_t(k)], next[size_t(c->from)]); pads.change(next, "Chord Pads: Move chord"); }
    if (onSelect) onSelect();
}
void PadKeys::menu(int k) {
    PopupMenu m; m.setLookAndFeel(&getLookAndFeel());
    const bool has = pads.pad(k).on();
    m.addItem("Learn it by playing", [this, k] { pads.learn(k); });
    m.addSeparator();
    m.addItem("Copy", has, false, [this, k] { copied = pads.pad(k); });
    m.addItem("Paste", copied.has_value(), false, [this, k] { pads.change(k, *copied, "Chord Pads: Paste chord"); });
    m.addItem("Remove", has, false, [this, k] { pads.change(k, {}, "Chord Pads: Remove chord"); });
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMousePosition());
}
