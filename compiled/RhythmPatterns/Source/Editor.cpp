#include "Editor.h"
using namespace juce;
using namespace theme;
using rhythm::patternCount;

Rectangle<int> PatternTabs::area(int n) const { const float w = float(getWidth() + 6) / float(patternCount); return Rectangle<float>::leftTopRightBottom(w * float(n), 0, w * float(n + 1) - 6, float(getHeight())).toNearestInt(); }
void PatternTabs::tick() { const int p = processor.playingPattern(); if (seen == processor.changes() && seenNumber == processor.chosen() && p == seenPlaying) return; seen = processor.changes(); seenNumber = processor.chosen(); seenPlaying = p; repaint(); }
void PatternTabs::paint(Graphics& g) {
    for (int i = 0; i < patternCount; ++i) {
        const auto f = area(i).toFloat().reduced(.5f); const bool now = i == processor.chosen(), playing = i == seenPlaying && !now;
        g.setColour((now ? accentDark : control).brighter(i == hovered ? .08f : 0.f)); g.fillRoundedRectangle(f, 5);
        g.setColour(now ? accent.withAlpha(.6f) : playing ? solo : border); g.drawRoundedRectangle(f, 5, playing ? 1.5f : 1.f);
        auto r = area(i).reduced(7, 4); auto top = r.removeFromTop(15);
        g.setColour(now ? accent : playing ? solo : muted); g.setFont(font(12, true)); g.drawText(String(i + 1), top.removeFromLeft(12), Justification::centredLeft);
        g.setColour(now ? theme::text : muted); g.setFont(font(12)); g.drawText(processor.nameOf(i), top, Justification::centredLeft);
        drawSmall(g, r.toFloat().withTrimmedTop(2), processor.pattern(i), now ? 1.f : .6f);
    }
}
String PatternTabs::getTooltip() { const int n = at(getMouseXYRelative().x); return n < 0 ? String() : (processor.nameOf(n).isEmpty() ? "Pattern " + String(n + 1) : processor.nameOf(n)) + "\nEight patterns, such as one for each part of the song. Automate Pattern to change them.\nRight-click to name, copy or empty it."; }
void PatternTabs::mouseDown(const MouseEvent& e) {
    const int n = at(e.x);
    if (n < 0) return;
    if (!e.mods.isPopupMenu()) { processor.choose(n); tick(); return; }
    PopupMenu m; m.setLookAndFeel(&getLookAndFeel());
    const int from = processor.chosen();
    m.addItem("Name...", [this, n] { if (onRename) onRename(n); });
    m.addItem("Copy pattern " + String(from + 1) + " here", n != from, false, [this, n, from] { const auto p = processor.pattern(from); const auto name = processor.nameOf(from); processor.choose(n); processor.change(p, "Rhythm Patterns: Copy pattern", name); });
    m.addItem("Empty it", [this, n] { processor.choose(n); auto p = processor.pattern(n); for (auto& s : p.steps) s = {}; processor.change(p, "Rhythm Patterns: Empty pattern", String()); });
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMousePosition());
}

RhythmEditor::RhythmEditor(RhythmProcessor& p) : AudioProcessorEditor(p), rhythms(p), tabs(p), grid(p), library(p),
    strum(*p.strum, "Strum", "The time a stroke takes, from the first string to the last"), swing(*p.swing, "Swing", "Plays every second step late. At 66% that is a triplet feel."),
    human(*p.human, "Human", "Small differences in time and level, the same every time you play the song"), bass(*p.bassOctave, "Bass octave", "Moves the Root, Fifth and Octave rows"),
    octave(*p.bassOctave, "Octave", "Moves the whole line up or down"), noteLength(*p.noteLength, "Note length", "How much of its length a note is held. Lower it for plucks.\nOver 100% it runs into the next step, so a mono synth slides."),
    mode({ "One note", "Chord" }, "One note: bass lines, plucks and other lines, from the note you hold.\nChord: strumming, picking and keyboard patterns, from the chord you hold.\nEach has its own eight patterns and library.", [&p](int n) { p.mode->beginChangeGesture(); *p.mode = n; p.mode->endChangeGesture(); }),
    onLink(*p.on, on), prompt({ "", "", "", "", "" }) {
    setLookAndFeel(&look);
    const auto choice = [this](ComboBox& box, AudioParameterChoice& parameter, const StringArray& words, const String& tip) { box.addItemList(words, 1); box.setTooltip(tip); choices.push_back(std::make_unique<ComboBoxParameterAttachment>(parameter, box)); };
    choice(sound, *p.sound, { "Notes as you play them", "Notes as on a guitar" }, "As you play them: a full stroke is the chord you hold.\nAs on a guitar: the chord is fingered on six strings, and an upstroke catches the four thinnest.");
    choice(lasts, *p.lasts, { "Plays while held", "-" }, "Until the next one: it carries on after you let go, until the song stops.");
    choice(start, *p.start, { "Starts with the bar", "-" }, "With the bar: the pattern stays in time with the song, whenever you play.\nWith each one: it starts again every time you play.");
    choice(from, *p.from, { "Follows what you play", "Follows the Chords track" }, "The Chords track: while the song plays, the pattern takes its notes from the chords there, with nothing to hold.\nOne note follows the root, or the bass of a chord such as C/G. To make the track, run Chords_and_Scales.lua.");
    choice(steps, *p.steps, { "Steps in the project's key", "Steps of a major scale", "Steps of a minor scale" }, "Where the 2nd to the 7th come from. They follow the Scales track, or the key you set in Note FX or Chord Pads, and a chord if you hold one.\nWithout a key, or with Major or Minor, the scale starts on the note you hold.");
    StringArray every { "No fill" }, with, places { "No pattern keys" }, all { "All channels" };
    for (int b : { 2, 4, 8, 16 }) every.add("Fill every " + String(b) + " bars");
    for (int i = 1; i <= patternCount; ++i) with.add("Pattern " + String(i));
    for (int o = -1; o <= 8; ++o) places.add("Pattern keys C" + String(o) + " to G" + String(o));
    for (int i = 1; i <= 16; ++i) all.add("Channel " + String(i));
    choice(fillEvery, *p.fillEvery, every, "Plays another pattern in the last bar of every so many"); choice(fill, *p.fill, with, "The pattern to fill with");
    choice(keys, *p.keys, places, "Eight white and black keys that choose the pattern as you play. They make no sound themselves.");
    choice(channel, *p.channel, all, "The MIDI channel to listen to. Others pass through as they are.");
    for (int i = 1; i <= rhythm::maxSteps; ++i) length.addItem(String(i) + (i == 1 ? " step" : " steps"), i);
    for (int i = 0; i < rhythm::rateCount; ++i) rate.addItem(rhythm::rates[i].name, i + 1);
    length.setTooltip("How long the pattern is. One that is as long as a bar starts with every bar."); rate.setTooltip("The length of a step");
    length.onChange = [this] { auto n = rhythms.pattern(); n.length = length.getSelectedId(); if (n.length > 0) rhythms.change(n, "Rhythm Patterns: Change length"); };
    rate.onChange = [this] { auto n = rhythms.pattern(); n.rate = rate.getSelectedId() - 1; if (n.rate >= 0) rhythms.change(n, "Rhythm Patterns: Change step"); };
    on.setTooltip("Off, notes pass through as you play them");
    hear.setClickingTogglesState(true); hear.setTooltip("Holds the last thing you played, so you can try patterns with your hands free"); hear.onClick = [this] { rhythms.hear(hear.getToggleState()); };
    write.setTooltip("Turns the notes in the selected MIDI items on this track into the rhythm they play"); write.onClick = [this] { const auto [good, words] = rhythms.write(); say(words, good); };
    dots.setTooltip("Shift, double or empty the pattern"); dots.onClick = [this] { more(); };
    tabs.onRename = [this](int n) { prompt.words = { "Name pattern " + String(n + 1), "Such as Verse or Chorus.", "", "", "" }; prompt.open(rhythms.nameOf(n), {}, [this, n](const String& s) { rhythms.rename(n, s); }); };
    library.onSave = [this] { save(); }; library.onProblem = [this](const String& s) { say(s, false); };
    for (auto* c : std::initializer_list<Component*> { &tabs, &grid, &library, &on, &hear, &write, &dots, &length, &rate, &sound, &lasts, &start, &fillEvery, &fill, &keys, &channel, &strum, &swing, &human, &bass, &mode, &steps, &octave, &noteLength, &from }) addAndMakeVisible(c);
    addChildComponent(prompt);
    setResizable(true, true); setResizeLimits(1000, 640, 1800, 1200);
    setSize(1000, 660);
    refresh();
    startTimerHz(30);
}
RhythmEditor::~RhythmEditor() { stopTimer(); rhythms.hear(false); setLookAndFeel(nullptr); }

void RhythmEditor::refresh() {
    if (const bool line = rhythms.isLine(); seenLine != int(line)) suit(line);
    tabs.tick(); grid.tick(); library.tick();
    onLink.sendInitialUpdate(); for (auto& c : choices) c->sendInitialUpdate(); // an undo doesn't tell them
    if (seen != rhythms.changes() || seenNumber != rhythms.chosen()) {
        seen = rhythms.changes(); seenNumber = rhythms.chosen(); library.repaint();
        length.setSelectedId(rhythms.pattern().length, dontSendNotification); rate.setSelectedId(rhythms.pattern().rate + 1, dontSendNotification);
    }
    const auto dimmed = [](Component& c, bool d) { const float a = d ? .45f : 1.f; if (!approximatelyEqual(c.getAlpha(), a)) c.setAlpha(a); };
    dimmed(fill, rhythms.fillEvery->getIndex() == 0);
    String words;
    if (rhythms.isLine()) { if (const auto lead = rhythms.lead(); rhythms.holding() && lead.pitch >= 0) words = MidiMessage::getMidiNoteName(lead.pitch, true, true, 4); }
    else if (const auto chord = rhythms.heldChord(); chord.count && rhythms.holding()) { const auto n = chords::identify(chord); words = n ? String(chords::nameOf(n->root, n->type, n->bass, rhythms.projectKey())) : "Playing"; }
    if (words != chordName || shownHint != hint() || seenFollows != rhythms.followsTrack()) { chordName = words; shownHint = hint(); seenFollows = rhythms.followsTrack(); repaint(); }
    if (message.isNotEmpty() && Time::getMillisecondCounter() > messageUntil) { message = {}; repaint(); }
}
void RhythmEditor::suit(bool line) {
    seenLine = line; mode.choose(line ? 0 : 1);
    lasts.changeItemText(2, line ? "Plays until the next note" : "Plays until the next chord"); start.changeItemText(2, line ? "Starts with each note" : "Starts with each chord");
    for (auto* c : std::initializer_list<Component*> { &steps, &octave, &noteLength }) c->setVisible(line);
    for (auto* c : std::initializer_list<Component*> { &sound, &strum, &bass }) c->setVisible(!line);
    chordName = {}; resized(); repaint();
}
void RhythmEditor::more() {
    PopupMenu m; m.setLookAndFeel(&look);
    const auto item = [&](const String& name, bool enabled, const char* what, auto f) { m.addItem(name, enabled, false, [this, f, what] { auto p = rhythms.pattern(); f(p); rhythms.change(p, what); }); };
    const int n = rhythms.pattern().length;
    const auto turn = [](rhythm::Pattern& p, int by) { const auto was = p; for (int i = 0; i < p.length; ++i) p.steps[size_t((i + by + p.length) % p.length)] = was.steps[size_t(i)]; for (int i = 0; i < p.length; ++i) for (auto& c : p.steps[size_t(i)].rows) c.length = uint8(jmin<int>(c.length, p.length - i)); p.tidy(); };
    item("Shift left", true, "Rhythm Patterns: Shift", [turn](auto& p) { turn(p, -1); });
    item("Shift right", true, "Rhythm Patterns: Shift", [turn](auto& p) { turn(p, 1); });
    item("Double the length", n * 2 <= rhythm::maxSteps, "Rhythm Patterns: Double", [](auto& p) { for (int i = 0; i < p.length; ++i) { for (auto& c : p.steps[size_t(i)].rows) c.length = uint8(jmin<int>(c.length, p.length - i)); p.steps[size_t(i + p.length)] = p.steps[size_t(i)]; } p.length *= 2; });
    m.addSeparator();
    item("Empty it", !rhythms.pattern().empty(), "Rhythm Patterns: Empty pattern", [](auto& p) { for (auto& s : p.steps) s = {}; });
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(dots));
}
void RhythmEditor::save() {
    const auto folder = rhythms.patternsFolder();
    if (folder == File()) { say("This needs REAPER", false); return; }
    prompt.words = { "Save pattern", "Keeps pattern " + String(rhythms.chosen() + 1) + " in the library.", "You can use it in any project.", "A saved pattern has this name. Saving replaces it.", ".rhythm" };
    prompt.open(rhythms.nameOf(rhythms.chosen()), folder, [this, folder](const String& name) {
        const bool good = folder.createDirectory() && folder.getChildFile(name + ".rhythm").replaceWithText(String(rhythm::write(rhythms.pattern())) + "\n");
        if (good) { rhythms.rename(rhythms.chosen(), name); library.reload(); }
        say(good ? "Saved " + name : "Couldn't write " + folder.getChildFile(name + ".rhythm").getFullPathName(), good);
    });
}

void RhythmEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    for (const auto& [x, y, w, c] : { std::tuple { 7.f, 8.f, 5.f, accent }, { 15.f, 8.f, 12.f, accent }, { 7.f, 15.f, 12.f, solo }, { 22.f, 15.f, 5.f, solo }, { 7.f, 22.f, 5.f, accent }, { 15.f, 22.f, 5.f, accent }, { 22.f, 22.f, 5.f, accent } }) { g.setColour(c); g.fillRoundedRectangle(badge.getX() + x, badge.getY() + y, w, 4, 1.5f); }
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("RHYTHM / PATTERNS", 62, 9, 220, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText(rhythms.followsTrack() ? "Plays the chords of the Chords track" : "Hold a note or a chord, and it plays", 62, 30, 230, 16, Justification::centredLeft);
    if (message.isNotEmpty()) { g.setColour(messageGood ? accent : warning); g.setFont(font(13)); g.drawFittedText(message, Rectangle<int>::leftTopRightBottom(mode.getRight() + 14, 8, hear.getX() - 14, 48), Justification::centredRight, 2, 1.f); }
    for (auto r : { main(), side(), bottom() }) { g.setColour(panel); g.fillRoundedRectangle(r.toFloat(), 8); g.setColour(border); g.drawRoundedRectangle(r.toFloat().reduced(.5f), 8, 1); }
    const auto line = Rectangle<int>::leftTopRightBottom(main().getX() + 14, length.getY(), length.getX() - 10, length.getBottom());
    const auto name = rhythms.nameOf(rhythms.chosen());
    g.setColour(theme::text); g.setFont(font(16, true)); const auto title = name.isEmpty() ? "Pattern " + String(rhythms.chosen() + 1) : name; g.drawText(title, line, Justification::centredLeft);
    const int w = roundToInt(GlyphArrangement::getStringWidth(font(16, true), title));
    g.setColour(chordName.isEmpty() ? dim : accent); g.setFont(font(13, chordName.isNotEmpty())); g.drawText(chordName.isEmpty() ? hint() : chordName, line.withTrimmedLeft(w + 14), Justification::centredLeft);
}
void RhythmEditor::resized() {
    prompt.setBounds(getLocalBounds());
    auto top = getLocalBounds().withHeight(55).withTrimmedRight(14).withSizeKeepingCentre(getWidth() - 14, 30).withX(0);
    on.setBounds(top.removeFromRight(116)); top.removeFromRight(12); write.setBounds(top.removeFromRight(70)); top.removeFromRight(8); hear.setBounds(top.removeFromRight(76));
    mode.setBounds(306, top.getY(), mode.width(), 30);
    auto r = main().reduced(14, 12);
    tabs.setBounds(r.removeFromTop(44)); r.removeFromTop(10);
    auto line = r.removeFromTop(26); r.removeFromTop(10);
    dots.setBounds(line.removeFromRight(34)); line.removeFromRight(6); rate.setBounds(line.removeFromRight(112)); line.removeFromRight(6); length.setBounds(line.removeFromRight(96));
    grid.setBounds(r);
    library.setBounds(side().reduced(12, 12));
    r = bottom().reduced(14, 11);
    const auto row = [](Rectangle<int> area, std::initializer_list<std::pair<Component*, float>> parts) { float all = 0; for (auto& p : parts) all += p.second; const float room = float(area.getWidth() - 8 * (int(parts.size()) - 1)); float x = float(area.getX()); for (auto& [c, w] : parts) { const float wide = room * w / all; c->setBounds(Rectangle<float>(x, float(area.getY()), wide, float(area.getHeight())).toNearestInt()); x += wide + 8; } };
    const auto upper = r.removeFromTop(30); r.removeFromTop(10);
    row(upper, { { &from, 1.2f }, { &steps, 1.25f }, { &noteLength, 1 }, { &swing, 1 }, { &human, 1 }, { &octave, 1 } });
    if (!rhythms.isLine()) row(upper, { { &from, 1.2f }, { &sound, 1.25f }, { &strum, 1 }, { &swing, 1 }, { &human, 1 }, { &bass, 1 } });
    row(r, { { &lasts, 1.15f }, { &start, 1.15f }, { &fillEvery, 1 }, { &fill, .7f }, { &keys, 1.25f }, { &channel, .8f } });
}
