#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// The suite's shared look. Values and names come from reaperthemes/palette.json.
namespace theme {
using juce::Colour;
const Colour workspace(0xff15171e), panel(0xff1c2029), canvas(0xff191d25), control(0xff252b36), raised(0xff303846),
    border(0xff394351), hairline(0xff232831), text(0xffdee3eb), muted(0xffa5afbf), dim(0xff778496),
    accent(0xff62e6cf), accentDark(0xff254748), mute(0xfff0855a), muteDark(0xff4f2f22),
    solo(0xffe8bd69), soloDark(0xff51402b), warning(0xffe8bd69), error(0xfff16d83);
// Softer than the mute, solo and record colours, so a lane never looks like a warning.
const Colour lanes[] { Colour(0xff6ac8b2), Colour(0xffd9a26d), Colour(0xff82a9de), Colour(0xffb39cdb),
                       Colour(0xffd391ae), Colour(0xff9fc48a), Colour(0xff8fb8c9), Colour(0xffc9b58a) };

// Funnel Sans has a shorter lowercase than the system font, hence the scale.
inline juce::Font font(float height, bool bold = false) {
    static const bool funnel = juce::Font::findAllTypefaceNames().contains("Funnel Sans");
    if (!funnel) return juce::Font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
    return juce::Font(juce::FontOptions("Funnel Sans", bold ? "SemiBold" : "Regular", height * 1.09f));
}

inline juce::String utf8(const std::string& s) { return juce::String(juce::CharPointer_UTF8(s.c_str())); }

inline void drawPill(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& label, bool on, juce::Colour onText, juce::Colour onFill, bool over) {
    const auto f = r.toFloat().reduced(.5f);
    g.setColour((on ? onFill : control).brighter(over ? .08f : 0.f)); g.fillRoundedRectangle(f, 4);
    g.setColour(on ? onText.withAlpha(.6f) : border); g.drawRoundedRectangle(f, 4, 1);
    g.setColour(on ? onText : muted); g.setFont(font(12.5f, true)); g.drawText(label, r, juce::Justification::centred);
}

inline void drawDots(juce::Graphics& g, juce::Rectangle<int> r, bool over) { // a menu button
    if (over) { g.setColour(control); g.fillRoundedRectangle(r.toFloat(), 4); }
    g.setColour(muted);
    for (int i = -1; i < 2; ++i) g.fillEllipse(juce::Rectangle<float>(3, 3).withCentre({ float(r.getCentreX()), float(r.getCentreY() + i * 6) }));
}

class Look final : public juce::LookAndFeel_V4 {
public:
    Look() {
        using namespace juce;
        if (Font::findAllTypefaceNames().contains("Funnel Sans")) setDefaultSansSerifTypefaceName("Funnel Sans");
        setColour(ComboBox::backgroundColourId, control); setColour(ComboBox::outlineColourId, border);
        setColour(ComboBox::textColourId, text); setColour(ComboBox::arrowColourId, muted);
        setColour(PopupMenu::backgroundColourId, panel); setColour(PopupMenu::textColourId, text);
        setColour(PopupMenu::highlightedBackgroundColourId, accentDark); setColour(PopupMenu::highlightedTextColourId, text);
        setColour(TextButton::buttonColourId, control); setColour(TextButton::textColourOffId, text);
        setColour(TextButton::buttonOnColourId, accentDark); setColour(TextButton::textColourOnId, accent);
        setColour(TextEditor::backgroundColourId, canvas); setColour(TextEditor::textColourId, text);
        setColour(TextEditor::outlineColourId, border); setColour(TextEditor::focusedOutlineColourId, accent);
        setColour(TextEditor::highlightColourId, accentDark); setColour(TextEditor::highlightedTextColourId, text);
        setColour(CaretComponent::caretColourId, accent);
        setColour(ScrollBar::thumbColourId, raised);
        setColour(TooltipWindow::backgroundColourId, control); setColour(TooltipWindow::textColourId, text);
        setColour(TooltipWindow::outlineColourId, border);
    }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return font(13.5f); }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return font(13.5f); }
    juce::Font getPopupMenuFont() override { return font(14); }
    void drawComboBoxTextWhenNothingSelected(juce::Graphics& g, juce::ComboBox& box, juce::Label& label) override {
        g.setColour(muted.withMultipliedAlpha(box.isEnabled() ? 1.f : .5f)); g.setFont(getLabelFont(label));
        g.drawText(box.getTextWhenNothingSelected(), getLabelBorderSize(label).subtractedFrom(label.getLocalBounds()), juce::Justification::centredLeft); // in line with a chosen item
    }
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto r = b.getLocalBounds().toFloat().reduced(.5f);
        const bool on = b.getToggleState();
        auto fill = on ? accentDark : control;
        if (over || down) fill = fill.brighter(down ? .12f : .06f);
        g.setColour(b.isEnabled() ? fill : fill.withAlpha(.5f)); g.fillRoundedRectangle(r, 5);
        g.setColour(on ? accent.withAlpha(.5f) : border); g.drawRoundedRectangle(r, 5, 1);
    }
    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override {
        const auto r = juce::Rectangle<int>(w, h).toFloat().reduced(.5f);
        g.setColour(control.brighter(box.isMouseOver(true) ? .06f : 0.f)); g.fillRoundedRectangle(r, 5);
        g.setColour(border); g.drawRoundedRectangle(r, 5, 1);
        juce::Path arrow;
        const float x = float(w) - 17, y = float(h) * .5f - 2;
        arrow.startNewSubPath(x, y); arrow.lineTo(x + 4, y + 4); arrow.lineTo(x + 8, y);
        g.setColour(muted); g.strokePath(arrow, juce::PathStrokeType(1.5f));
    }
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override {
        label.setBounds(6, 1, box.getWidth() - 26, box.getHeight() - 2);
        label.setFont(getComboBoxFont(box));
    }
};
}
