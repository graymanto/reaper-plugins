#include "Editor.h"
using namespace juce;
using namespace theme;

namespace { std::function<void(int)> chooser(AudioParameterChoice* p) { return [p](int n) { p->beginChangeGesture(); *p = n; p->endChangeGesture(); }; } }

SplitterEditor::SplitterEditor(SplitterProcessor& p) : AudioProcessorEditor(p), processor_(p),
    count({ "2 bands", "3 bands", "4 bands" }, "How many bands. Effects in a band you take away stay there, and work again when it comes back.", chooser(p.count)),
    phase({ "No delay", "Linear phase" }, "No delay: for playing and mixing. The bands together keep their level, and only the phase turns.\nLinear phase: the bands together are exactly the original. It adds about 64 ms, which REAPER lines up.", chooser(p.phase)),
    view(p) {
    setLookAndFeel(&look);
    for (auto* c : std::initializer_list<Component*> { &count, &phase, &view }) addAndMakeVisible(c);
    for (int n = 0; n < bands::maxBands; ++n) { strips[size_t(n)] = std::make_unique<BandStrip>(p, n); addChildComponent(*strips[size_t(n)]); }
    setResizable(true, true);
    setResizeLimits(620, 380, 1600, 1000);
    setSize(780, 460);
    update();
    startTimerHz(30);
}
SplitterEditor::~SplitterEditor() { stopTimer(); setLookAndFeel(nullptr); }
void SplitterEditor::timerCallback() { view.tick(); update(); }
void SplitterEditor::update() {
    count.choose(processor_.count->getIndex()); phase.choose(processor_.phase->getIndex());
    const int n = processor_.bandCount(); const bool c = processor_.connected->get();
    if (n != shownCount) { shownCount = n; resized(); }
    if (c != wasConnected) { wasConnected = c; repaint(); }
    for (auto& s : strips) if (s->isVisible()) s->repaint();
}
void SplitterEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    for (int i = 0; i < 3; ++i) {
        const float y = badge.getCentreY() + float(i - 1) * 8; Path p; p.startNewSubPath(badge.getX() + 6, badge.getCentreY()); p.cubicTo(badge.getX() + 15, badge.getCentreY(), badge.getX() + 13, y, badge.getRight() - 7, y);
        g.setColour(i == 1 ? solo : accent); g.strokePath(p, PathStrokeType(2, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("BAND / SPLITTER", 62, 9, 220, 22, Justification::centredLeft);
    g.setColour(wasConnected ? muted : warning); g.setFont(font(12.5f));
    g.drawFittedText(wasConnected ? "Each band has effects of its own" : "Not in use. Add Multiband in the Chain Editor.", 62, 30, jmax(120, count.getX() - 72), 16, Justification::centredLeft, 1, .8f);
}
void SplitterEditor::resized() {
    phase.setBounds(getWidth() - 14 - phase.width(), 14, phase.width(), 28);
    count.setBounds(phase.getX() - 10 - count.width(), 14, count.width(), 28);
    auto area = getLocalBounds().withTrimmedTop(68).reduced(14, 0).withTrimmedBottom(14);
    auto row = area.removeFromBottom(92); area.removeFromBottom(10);
    view.setBounds(area);
    const int n = processor_.bandCount();
    for (int b = 0; b < bands::maxBands; ++b) {
        strips[size_t(b)]->setVisible(b < n);
        if (b < n) { const int left = row.getX() + (row.getWidth() + 10) * b / n, right = row.getX() + (row.getWidth() + 10) * (b + 1) / n - 10; strips[size_t(b)]->setBounds(left, row.getY(), right - left, row.getHeight()); }
    }
}
