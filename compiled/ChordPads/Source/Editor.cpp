#include "Editor.h"
using namespace juce;
using namespace theme;

Rectangle<int> SetTabs::area(int n) const { const int w = (getWidth() + 4) / chords::setCount; return { n * w, 0, w - 4, getHeight() }; }
void SetTabs::tick() { if (seen == pads.changes() && seenSet == pads.set()) return; seen = pads.changes(); seenSet = pads.set(); repaint(); }
void SetTabs::paint(Graphics& g) {
    for (int i = 0; i < chords::setCount; ++i) {
        const auto r = area(i); bool any = false; for (const auto& p : pads.pads(i)) any = any || p.on();
        drawPill(g, r, String(i + 1), i == pads.set(), accent, accentDark, i == hovered);
        if (any) { g.setColour(i == pads.set() ? accent : dim); g.fillRoundedRectangle(Rectangle<float>(10, 2).withCentre({ float(r.getCentreX()), float(r.getBottom()) - 4 }), 1); }
    }
}
String SetTabs::getTooltip() {
    const int n = at(getMouseXYRelative().x);
    if (n < 0) return {};
    return (pads.setName(n).isEmpty() ? "Set " + String(n + 1) : pads.setName(n)) + "\nEight sets of chords, such as one for each part of the song. Automate Set to change them.\nRight-click to name, copy or empty it.";
}
void SetTabs::mouseDown(const MouseEvent& e) {
    const int n = at(e.x);
    if (n < 0) return;
    if (!e.mods.isPopupMenu()) { pads.chooseSet(n); tick(); return; }
    PopupMenu m; m.setLookAndFeel(&getLookAndFeel());
    m.addItem("Name...", [this, n] { if (onRename) onRename(n); });
    m.addItem("Copy set " + String(pads.set() + 1) + " here", n != pads.set(), false, [this, n] { const auto from = pads.pads(); pads.chooseSet(n); pads.change(from, "Chord Pads: Copy set"); });
    m.addItem("Empty it", [this, n] { pads.chooseSet(n); pads.change({}, "Chord Pads: Empty set"); });
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMousePosition());
}

PadEditor::PadEditor(PadProcessor& p) : AudioProcessorEditor(p), pads(p), tabs(p), keys(p), chord(p), next(p), small(p),
    centre(*p.centre, "Around", "Where your hands stay: the middle of every chord is near this note"), transpose(*p.transpose, "Transpose", "Moves every chord by semitones. The keys stay where they are."),
    onLink(*p.on, on), stillLink(*p.still, still), prompt({ "", "", "", "", "" }) {
    setLookAndFeel(&look);
    const auto choice = [this](ComboBox& box, AudioParameterChoice& parameter, const String& tip) { if (box.getNumItems() == 0) box.addItemList(parameter.choices, 1); box.setTooltip(tip); choices.push_back(std::make_unique<ComboBoxParameterAttachment>(parameter, box)); };
    choice(source, *p.source, "Project: one key for the whole project, or the Scales track where it has a scale.\nOwn: a key for this one alone.");
    lasts.addItemList({ "Chords last while held", "Chords last until the next" }, 1); others.addItemList({ "Other keys play as they are", "Other keys stay silent" }, 1);
    choice(lasts, *p.lasts, "While held: a chord stops when you let go.\nUntil the next chord: it carries on, until another one or until the song stops.");
    choice(others, *p.others, "What a key without a chord does. Playing as it is lets you add a melody or a bass line.");
    root.setTooltip("The key, for suggestions and for naming chords"); scaleName.setTooltip("The scale, for suggestions and for naming chords");
    for (int i = 0; i < 12; ++i) root.addItem(notes::noteNames[i], i + 1);
    for (int i = 0; i < notes::scaleCount; ++i) scaleName.addItem(notes::scales[i].name, i + 1);
    root.setTextWhenNothingSelected("Key"); scaleName.setTextWhenNothingSelected("Scale");
    root.onChange = scaleName.onChange = [this] { chooseKey(); };
    on.setTooltip("Off, keys are just keys"); still.setTooltip("Chooses the inversion of every chord so your hands hardly move between them.\nOff, each chord uses its own inversion.");
    sets.setTooltip("Fill the keys with the chords of a key, a progression, or a set you saved"); sets.onClick = [this] { showSets(); };
    write.setTooltip("Turns the notes in the selected MIDI items on this track into the chords they play"); write.onClick = [this] { const auto [good, words] = pads.write(); say(words, good); };
    down.setTooltip("An octave down"); up.setTooltip("An octave up"); down.onClick = [this] { shift(-1); }; up.onClick = [this] { shift(1); };
    keys.onSelect = [this] { refresh(); };
    tabs.onRename = [this](int n) { prompt.words = { "Name set " + String(n + 1), "Such as Verse or Chorus.", "", "", "" }; prompt.open(pads.setName(n), {}, [this, n](const String& s) { pads.rename(n, s); }); };
    for (auto* c : std::initializer_list<Component*> { &tabs, &keys, &chord, &next, &small, &on, &still, &sets, &write, &down, &up, &source, &root, &scaleName, &lasts, &others, &centre, &transpose }) addAndMakeVisible(c);
    addChildComponent(prompt);
    setResizable(true, true); setResizeLimits(1000, 732, 1800, 1200);
    setSize(1000, 732);
    refresh();
    startTimerHz(30);
}
PadEditor::~PadEditor() { stopTimer(); pads.hush(); pads.learn(-1); setLookAndFeel(nullptr); }

void PadEditor::refresh() {
    onLink.sendInitialUpdate(); stillLink.sendInitialUpdate(); for (auto& c : choices) c->sendInitialUpdate(); // an undo doesn't tell them
    tabs.tick(); keys.tick(); chord.tick(); next.tick(); small.tick();
    if (const bool track = pads.usesTrack(); track != onTrack) { onTrack = track; source.changeItemText(1, track ? "Scales track" : "Project"); source.setSelectedId(source.getSelectedId(), dontSendNotification); }
    const auto k = pads.key();
    if (!root.isPopupActive()) root.setSelectedId(k ? k->root + 1 : 0, dontSendNotification);
    if (!scaleName.isPopupActive()) scaleName.setSelectedId(k ? notes::scaleNumber(k->mask) + 1 : 0, dontSendNotification);
    const float a = pads.still->get() ? 1.f : .45f; if (!approximatelyEqual(centre.getAlpha(), a)) centre.setAlpha(a);
    if (shownFirst != pads.first) { shownFirst = pads.first; down.setEnabled(pads.first > 0); up.setEnabled(pads.first < 96); repaint(); }
    if (message.isNotEmpty() && Time::getMillisecondCounter() > messageUntil) { message = {}; repaint(); }
}
void PadEditor::chooseKey() {
    const auto now = pads.key(); const int r = root.getSelectedId() - 1, s = scaleName.getSelectedId() - 1;
    if (r < 0 && s < 0) return;
    pads.setKey({ r >= 0 ? r : 0, s >= 0 ? notes::scales[s].mask : now ? now->mask : notes::scales[0].mask });
    refresh();
}
void PadEditor::put(const chords::Progression& p) {
    auto set = pads.pads(); const auto list = chords::chordsOf(p, pads.workingKey());
    for (int i = 0; i < 12; ++i) set[size_t(pads.first + i)] = {};
    for (size_t i = 0; i < list.size(); ++i) set[size_t(jmin(127, chords::white(pads.first, int(i))))] = list[i];
    pads.selected = pads.first; pads.change(set, "Chord Pads: Place progression");
}
void PadEditor::showSets() {
    PopupMenu m, forMajor, forMinor, saved; m.setLookAndFeel(&look);
    const auto k = pads.workingKey(); const auto harmony = chords::harmonyOf(k);
    const auto keyWords = String(chords::spell(k.root, k)) + " " + (notes::scaleNumber(k.mask) >= 0 ? String(notes::scales[notes::scaleNumber(k.mask)].name).toLowerCase() : String("own scale"));
    const auto from = keyName(pads.first);
    m.addSectionHeader("Put on the white keys from " + from);
    for (bool sevenths : { false, true }) m.addItem((sevenths ? "Sevenths of " : "Chords of ") + keyWords, [this, k, sevenths] { auto set = pads.pads(); chords::fillFromKey(set, pads.first, k, sevenths); pads.selected = pads.first; pads.change(set, "Chord Pads: Fill from key"); });
    for (const auto& p : chords::progressions) (p.minorKey ? forMinor : forMajor).addItem(p.name, [this, &p] { put(p); });
    const auto rootName = String(chords::spell(k.root, harmony));
    m.addSubMenu("Progressions in " + rootName + " major", forMajor); m.addSubMenu("Progressions in " + rootName + " minor", forMinor);
    m.addSeparator();
    const auto folder = pads.host.setsFolder();
    auto files = folder == File() ? Array<File>() : folder.findChildFiles(File::findFiles, false, "*.chords"); files.sort();
    for (const auto& f : files) saved.addItem(f.getFileNameWithoutExtension(), [this, f] { const auto set = PadProcessor::fromText(f.loadFileAsString()); if (set == chords::Set {}) { say("There are no chords in that file", false); return; } pads.change(set, "Chord Pads: Load set"); if (pads.setName(pads.set()).isEmpty()) pads.rename(pads.set(), f.getFileNameWithoutExtension()); });
    m.addSubMenu("Load a saved set", saved, !files.isEmpty());
    m.addItem("Save this set...", folder != File(), false, [this] { saveSet(); });
    m.addSeparator();
    const auto move = [this](int by) { auto set = pads.pads(); for (auto& p : set) if (p.on()) { p.root = (p.root + by + 12) % 12; if (p.bass >= 0) p.bass = (p.bass + by + 12) % 12; for (int i = 0; i < p.count; ++i) p.played[size_t(i)] += by; } pads.change(set, "Chord Pads: Move chords"); };
    m.addItem("Move every chord up a semitone", [move] { move(1); }); m.addItem("Move every chord down a semitone", [move] { move(-1); });
    m.addItem("Remove every chord", [this] { pads.change(chords::Set {}, "Chord Pads: Empty set"); });
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(sets));
}
void PadEditor::saveSet() {
    const auto folder = pads.host.setsFolder();
    prompt.words = { "Save chord set", "The chords on every key of set " + String(pads.set() + 1) + ".", "You can load it in any project.", "A saved set has this name. Saving replaces it.", ".chords" };
    prompt.open(pads.setName(pads.set()), folder, [this, folder](const String& name) {
        const bool good = folder.createDirectory() && folder.getChildFile(name + ".chords").replaceWithText(PadProcessor::toText(pads.pads()) + "\n");
        say(good ? "Saved " + name : "Couldn't write " + folder.getChildFile(name + ".chords").getFullPathName(), good);
    });
}

void PadEditor::paint(Graphics& g) {
    g.fillAll(workspace);
    g.setColour(panel); g.fillRect(0, 0, getWidth(), 56); g.setColour(border); g.fillRect(0, 55, getWidth(), 1);
    const Rectangle<float> badge(16, 11, 34, 34);
    g.setColour(accentDark); g.fillRoundedRectangle(badge, 7); g.setColour(accent.withAlpha(.5f)); g.drawRoundedRectangle(badge.reduced(.5f), 7, 1);
    for (int i = 0; i < 3; ++i) { g.setColour(i == 1 ? solo : accent); g.fillRoundedRectangle(badge.getX() + 8, badge.getY() + 8 + float(i) * 7, 18, 4, 1.5f); }
    g.setColour(theme::text); g.setFont(font(19, true)); g.drawText("CHORD / PADS", 62, 9, 150, 22, Justification::centredLeft);
    g.setColour(muted); g.setFont(font(12.5f)); g.drawText("Any chord on any key", 62, 30, 150, 16, Justification::centredLeft);
    for (auto r : { keysPanel(), chordArea(), nextArea(), bottom() }) { g.setColour(panel); g.fillRoundedRectangle(r.toFloat(), 8); g.setColour(border); g.drawRoundedRectangle(r.toFloat().reduced(.5f), 8, 1); }
    g.setColour(muted); g.setFont(font(13)); g.drawText(keyName(pads.first) + " to " + keyName(jmin(127, pads.first + PadKeys::shown - 1)), down.getRight(), down.getY(), up.getX() - down.getRight(), down.getHeight(), Justification::centred);
    if (message.isNotEmpty()) { g.setColour(messageGood ? accent : warning); g.drawText(message, Rectangle<int>::leftTopRightBottom(up.getRight() + 14, up.getY(), source.getX() - 10, up.getBottom()), Justification::centredLeft); }
}
void PadEditor::resized() {
    prompt.setBounds(getLocalBounds());
    auto top = getLocalBounds().withHeight(55).withTrimmedRight(14).withTrimmedLeft(222).withSizeKeepingCentre(getWidth() - 236, 30);
    on.setBounds(top.removeFromRight(100)); top.removeFromRight(12); write.setBounds(top.removeFromRight(70)); top.removeFromRight(8); sets.setBounds(top.removeFromRight(104)); top.removeFromRight(16);
    tabs.setBounds(top.removeFromRight(jmin(296, top.getWidth())));
    auto r = keysPanel().reduced(14, 12), line = r.removeFromTop(26); r.removeFromTop(10);
    down.setBounds(line.removeFromLeft(28)); line.removeFromLeft(88); up.setBounds(line.removeFromLeft(28));
    scaleName.setBounds(line.removeFromRight(150)); line.removeFromRight(6); root.setBounds(line.removeFromRight(66)); line.removeFromRight(6); source.setBounds(line.removeFromRight(112));
    keys.setBounds(r);
    chord.setBounds(chordArea().reduced(14, 12)); next.setBounds(nextArea().reduced(14, 12));
    r = bottom().reduced(14, 11); line = r.removeFromTop(26); r.removeFromTop(8);
    still.setBounds(line.removeFromLeft(158)); line.removeFromLeft(4);
    const int w = (line.getWidth() - 24) / 4;
    centre.setBounds(line.removeFromLeft(w - 20)); line.removeFromLeft(8); transpose.setBounds(line.removeFromLeft(w - 20)); line.removeFromLeft(8); lasts.setBounds(line.removeFromLeft(w + 20)); line.removeFromLeft(8); others.setBounds(line);
    small.setBounds(r);
}
