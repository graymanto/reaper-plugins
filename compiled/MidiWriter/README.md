# MIDI Writer v0.1

A VST3 for REAPER that writes out the MIDI your effects make. Any effects: [Note FX](../NoteFX/README.md), [Rhythm Patterns](../RhythmPatterns/README.md), [Chord Pads](../ChordPads/README.md), Groove Pool, or those of other makers. There is no need to record or to set up routing.

## Install

Copy `MIDI Writer.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

## Start here

1. Put MIDI Writer **after the MIDI effects and before the instrument**. The top of its window shows the effects whose MIDI it gets.
2. Select a MIDI item on the track.
3. Click **Preview** to see what the effects make of it. Green is what comes out, and grey is what goes in.
4. Click **Write**.

The item now holds the finished notes as ordinary MIDI, and the effects are switched off so they don't play twice.

## Your notes are kept

The written notes go into the item as a new take. Your own notes stay in the take before it.

- **Write again** starts from your own notes and replaces what was written. So change a setting in an effect, click Write again, and repeat until it's right. You don't need to switch the effects on for that.
- **Clear** takes the written notes out, brings yours back, and switches the effects on again.
- **Notes you changed by hand after writing are never lost.** Write again and Clear leave them in the item, as a take.
- To keep only the written notes, use REAPER's *Crop to active take*. MIDI Writer then treats them as your own.

Each is one step in REAPER's undo.

## What it writes

It uses the first of these that there is:

1. the selected MIDI items on this track
2. the MIDI items in the time selection
3. the time selection itself, as a new item. This is for effects that play by themselves, such as Rhythm Patterns following the Chords track
4. all MIDI items on this track

The window always shows which it will be. Notes, pitch bend, controllers, pressure and program changes are written. System exclusive messages aren't.

If you write only some of a track's items, the others play without the effects from then on, because the effects are off. The window warns you. Write those too, or write to another track.

## Choices

- **From the items** runs the effects over the items by itself, which takes a moment.
- **As it was played** writes what was heard the last time the song played there. Use it for what you play live through the effects, and for MIDI that other tracks send to this one. Parts that haven't been played yet are hatched. Live playing can land a few milliseconds late, so for exact timing, record it in REAPER.
- **In the item** adds the take, as above.
- **On another track** puts plain MIDI items on a track below, and changes nothing here. That track has no instrument, so send it to one. Writing again replaces them, unless you changed them.
- **Let it ring** also writes what sounds after the end of the item, such as echoes, up to four bars. The item grows, but never into the next one. Items that repeat don't grow.

Click an effect at the top to open it. An orange ring means that MIDI Writer switched it off.

## From a key or a toolbar

The action `Write_MIDI.lua`, in `Scripts/Grayman`, writes the selected MIDI items without opening a window. With no items selected, it uses the selected tracks. If a track has no MIDI Writer yet, it adds one before the instrument.

## Good to know

- REAPER shows its progress window for a moment, and stops the song while it works. MIDI Writer starts it again where it was. It doesn't work while REAPER is recording.
- A preview changes nothing, but it can leave a step in REAPER's undo list.
- Each item starts with fresh effects. What an effect still held from before the item isn't in it.
- An effect that plays at random may play something else the next time. If you write straight after a preview, you get exactly what it showed.
- Effects after an instrument stay on, because they work on sound.
- It works in containers. Effects in parallel chains all count, in the order of the list.
- Rhythm Patterns and Chord Pads still have their own Write button, which needs no other plugin. It replaces the notes in the item.

## Build

Needs CMake 3.22 and a C++20 compiler. JUCE 8.0.8 is downloaded, unless you set `JUCE_DIR`.

```sh
cmake -S compiled/MidiWriter -B compiled/MidiWriter/build -DCMAKE_BUILD_TYPE=Release
cmake --build compiled/MidiWriter/build
```

Tests: `tests/tools/build.sh MidiWriter`, and in REAPER `tests/tools/run.sh --test tests/Writer_live.lua 85`.
