# Groove Pool v0.2

A VST3 for REAPER that gives MIDI a groove as it plays. Your items stay as they are: change the groove, or turn it down, whenever you like. Grooves can be taken from any item, notes or audio, and shared by every track in the project.

## Install

Copy `Groove Pool.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

Put it on a track before the instrument, and after Note FX if you use both.

## Choosing a groove

Click the name for a list, or use the arrows. *Built in* has swing at several strengths and a few feels. *In this project* has the grooves you've taken or shared.

- **Timing** is how far notes move towards the groove, and **Velocity** how much of its loud and quiet steps you hear. Both go past 100% to exaggerate it.
- **Quantize** pulls notes to the grid first. Use it when the part has a feel of its own that you want to replace.
- **Random** adds small differences, up to 20 ms. They are the same every time you play the song, so renders match.

All four can be automated.

## Only some notes

By default the groove applies to every note. To change only the hi-hats of a drum part, for example, click **All notes** beside the Groove switch and choose from the keyboard. Drag across it to choose several.

- **Learn** adds the notes you play, or that the track plays, until you click it again. Notes light up as they arrive, which helps you find the right one.
- **All channels** can be changed to a single MIDI channel.
- **All notes**, beside Learn, goes back to every note.

The other notes keep their timing and velocity, and stay in step even when the groove plays notes early. The button shows what's chosen, such as *F#2*. Notes are named as REAPER names them, so middle C is C4.

For a different feel on each drum, put several Groove Pools one after another and choose different notes in each. The choice belongs to each plugin, not to a shared groove.

## Taking a groove from an item

Select an item in the arrangement and click **Take from item**. The groove appears under the item's name, for every Groove Pool in the project.

- From MIDI it uses the notes. If you've chosen some, it listens only to those: switch off **Take only these** to use them all. From audio it finds the hits, so drums and other sharp sounds work best. It reads up to the first minute.
- The item has to be in time with the project, as the groove is measured against the project's grid.
- The groove is 1, 2 or 4 bars long. Longer items are averaged. It counts bars from the start of the project, so it lines up with the item it came from.
- If the steps look wrong, choose another grid. The groove is worked out again from the same item.
- Where nothing was played, a step is drawn as a dotted line and follows the steps on either side.

## Editing

Each bar is a step. It leans left or right of its line for early or late, and is as tall as it is loud.

Drag a step sideways to move it, or up and down to change how loud it is. Hold Shift for fine control and double-click to reset. Right-click for more, such as *Start on the beat*, which moves the whole groove so that its first step is on time.

An amber line shows where a step plays when Timing or Velocity isn't at 100%.

## Sharing

A built-in groove, and any change to it, belongs to its track. **Share** adds it to the project, and then a change on one track changes every track that uses it. Click **Shared** to go back to a copy of its own.

Shared grooves are saved in the project file. To use one in another project, save it as an FX preset: a preset keeps its own copy.

## Good to know

- **Early notes.** To play a note early the plugin has to know about it in advance, so it looks ahead when a groove needs it, and says by how much. REAPER makes up for this in playback and renders, but playing live through it is late by that amount. Swing only plays notes later, so it adds nothing.
- Notes move by up to half a step, and never past each other.
- Controllers and pitch bend stay where they were.
- When the song is stopped, notes pass straight through.
- It works on MIDI only. Audio on the track passes through unchanged.
- Undoing *Share* or *Take from item* leaves the groove in the project's list. *Remove from the project*, in the same list, takes it out.

## Building

```sh
cmake -S compiled/GroovePool -B compiled/GroovePool/build -DCMAKE_BUILD_TYPE=Release
cmake --build compiled/GroovePool/build --parallel
ctest --test-dir compiled/GroovePool/build
```

JUCE 8.0.8 is downloaded unless `-DJUCE_DIR=/path/to/JUCE` is given. `-DGROOVE_BUILD_SMOKE=ON` adds a test that runs the plugin and its window. The tests in `Tests/CoreTests.cpp` need neither JUCE nor REAPER.
