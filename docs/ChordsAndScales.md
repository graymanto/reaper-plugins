# Chords and Scales v0.1

One chord track and one scale track for the whole song. [Note FX](../compiled/NoteFX/README.md), [Chord Pads](../compiled/ChordPads/README.md), [Rhythm Patterns](../compiled/RhythmPatterns/README.md) and `Key_Sync.lua` all follow them, so when the song changes key, every part goes with it.

## Install

Copy these from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder: `Chords_and_Scales.lua`, `Song_lib.lua`, `Harmony_lib.lua`, `Key_lib.lua`, `MIDI_lib.lua` and `Suite_ui.lua`. Load `Chords_and_Scales.lua` in the Actions window. It needs ReaImGui 0.9 or newer, from ReaPack.

The plugins need to be at least Note FX 0.3, Chord Pads 0.2 and Rhythm Patterns 0.3.

## Start here

1. Run the script. Click an empty place beside **Chords** to add a chord, and choose which below.
2. Do that until you have a progression. Or type several into the box, such as `Am F C G`, and they go one after another.
3. Click **Scales from chords**. It finds the key of each part of the song.
4. Put Note FX on a track and switch **Scale** on. Its notes now follow the scales.
5. Put Rhythm Patterns on another and choose **Follows the Chords track**. It plays the chords by itself.

If you already have the chords as MIDI, select the items and click **Chords from items** instead of the first two steps.

## The window

| To | Do |
| --- | --- |
| Add | Click an empty place in either row |
| Move, or make longer or shorter | Drag it, or drag an edge. What is in the way makes room |
| Change a chord | Choose its root, kind and bass note, type a name, or click one of the suggestions |
| Play from there, mute or remove | Right-click |
| Move the edit cursor | Click the bar numbers |
| Move along, or zoom | Scroll, or hold Cmd (Ctrl on Windows) and scroll |
| Next or previous | Left and Right |
| Type a chord | Enter |
| Remove | Delete |
| Play or stop | Space |

Everything can be undone.

An **amber** chord has notes outside its scale. Point at it to see which. That isn't a mistake: an E7 in A minor is meant to.

With a chord chosen, the list on the right shows what could follow the one before it. With a scale chosen, it shows the scales that suit the chords under it, and which notes don't fit.

**More** moves the whole song up or down a semitone.

## Two ordinary tracks

The chords and scales are empty items on two REAPER tracks, *Chords* and *Scales*, and the text of each item is its name. So they move with ripple editing, copy with the rest of a verse, and can be edited in REAPER: double-click an item and change the first line, such as `Bbmaj7` or `D dorian`. Anything you write under it is left alone.

**Hide tracks** takes them out of the way. They work the same.

You can rename the tracks. A muted item or track doesn't count.

## The project's key

**Key** at the top is one key for the whole project, as before. It counts wherever there is no scale, so a song in one key doesn't need the Scales track at all.

While the song is stopped, the scale at the edit cursor is the one on show, and the one you change in Note FX, Chord Pads or the MIDI editor.

## What follows it

- **Note FX:** the scale, or only the notes of the chord. Also the chord module, echoes and strum that count in steps of the scale.
- **Rhythm Patterns:** plays the Chords track, or follows what you hold with steps from the scale.
- **Chord Pads:** names and suggests chords for the scale at the edit cursor.
- **Key_Sync.lua:** REAPER's own key snap in the MIDI editor.
- **MIDI Library:** fits files to the scale at the edit cursor.

The plugins keep a copy of the tracks, so renders come out the same.

## Limits

- A scale changes a twentieth of a beat early, so that a note played slightly ahead of the change gets the new one.
- A note that is already sounding keeps its pitch when the scale changes.
- **Chords from items** needs the chords to be played as chords. It can't tell them from a melody alone.
- **Scales from chords** treats one or two borrowed chords as part of the key, not as a change. If you hear it otherwise, add the scale yourself.
- Plugins inside a container follow the project tab in front.

## Tests

`lua tests/Harmony_test.lua` checks names, suggestions and finding keys. Run `tests/Key_test.lua` as an action in REAPER to check the MIDI editor's key. The plugins' side is checked by `ctest` in Note FX's build folder.
