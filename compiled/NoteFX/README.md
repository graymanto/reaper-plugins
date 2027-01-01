# Note FX v0.3.2

A VST3 for REAPER that works on MIDI. It has six modules: chance, chord, arpeggio, scale, strum and echo. Every Note FX in a project can share one key, or follow scales that change through the song. Put it before the instrument on a track.

## Install

Copy `Note FX.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

## Modules

Notes go through the modules in this order: chance, chord, arpeggio, scale, strum, echo. So a chord made from one key can be arpeggiated, and echoes stay in the scale.

The buttons at the top choose which module you see. The dot on each one switches it on or off. Scale is always at the bottom.

## Chance

Lets only some notes through, before anything else happens to them.

- **Notes that play** is how many get through. *Whole chords* keeps notes played together in step with each other. *Each note* gives every note its own chance.
- **Vary velocity** makes some notes louder and some quieter.
- **Pattern of bars** repeats over 1 to 8 bars. Click a bar to skip it, so a part can play only in every fourth bar, for example. Bars count from the start of the project.

## Chord

Adds up to five notes to every key you play. Pick a common chord from the list, or drag the columns to make your own.

- **Steps of the scale** changes the chord's shape to stay in the key: a triad is major on C and minor on D. It follows the key at the bottom even when Scale is off, and C major if no key is set.
- **Semitones** plays the same shape on every key.
- **Inversion** moves the lowest notes up an octave. **Added notes** sets how loud they are against the key you play.

## Arpeggio

Hold a chord and the notes play one after another.

- **Order**: up, down, up and down, down and up, as played, random, or the whole chord on every step.
- **Rate**: a bar to 1/32, with triplets and dotted notes.
- **Start**: *With the song* keeps every step in the same place in the bar, wherever you start playing. *With the first note* starts the pattern when you play.
- **Latch** keeps playing after you let go, until the next chord. The sustain pedal does the same while it's down.
- **Steps**, **Octaves**, **Swing** and **Length** can be automated, like every control except the step values.

The grid shows one lane at a time. Drag across it to draw, double-click a step to reset it, and right-click for rhythms and ways to change every step. The numbered row switches steps on and off.

| Lane | What it does |
| --- | --- |
| Velocity | How loud the step is, against the velocity you play |
| Length | How long it lasts. Above 100% it runs into the next step |
| Shift | Moves it along the scale, or in semitones when Scale is off |
| Repeats | Plays it up to 8 times, faster |
| Chance | How often it plays |
| Turns | Plays it only on some turns of the pattern, such as the 2nd of every 4 |

Random order and chance depend only on the place in the song, so playback and renders always match, even from a different bar. It also means a loop makes the same choices each time round.

A note played slightly late, up to a quarter of a step, still gets the step it was meant for.

## Scale

Keeps every note in a key. **Other notes** go to the nearest note of the scale, down, up, or are left out. It works with the arpeggio on or off.

- **Project** uses one key for the whole project. Change it in any Note FX and the others follow. It is saved in the project file.
- **Own** uses a key for this Note FX alone, which can be automated.

For a scale that changes every few bars, use the [Scales track](../../docs/ChordsAndScales.md). **Project** then becomes **Scales track** wherever it has a scale, and choosing another one here changes the one at the cursor.

**Keep notes to** is the scale, or **the chord** from the Chords track. With the chord, any key you press gives a note that fits. Where there is no chord, notes go to the scale.

With **Project** chosen and no key set yet, notes aren't changed. Changing the project's key isn't an undo step, but changing a scale on the track is.

The keyboard shows the scale, with a dot on each root, and lights the notes being played.

### In the MIDI editor

To keep REAPER's own key snap in the project's key, load `Scripts/Grayman/Key_Sync.lua` as an action (keep `Key_lib.lua`, `Song_lib.lua` and `Harmony_lib.lua` beside it) and run it. It works in the background until you run it again. The MIDI editor follows the project key, and choosing a key in the MIDI editor, with key snap on, changes it for every Note FX.

REAPER can only use the scales in the editor's list. Modes missing from it, such as D Dorian, use a scale with the same notes, such as A minor. Whole tone and diminished have no match unless you load a scale file that has them, and then the editor is left alone.

Scripts can read or set the project key:

```lua
reaper.SetProjExtState(0, "GraymanProjectKey", "key", "9 1453") -- A minor: root, then a mask of semitones
```

## Strum

Spreads the notes of a chord out in time, low to high or high to low. *Up on the beat, down off it* follows the 1/8 notes, like a guitarist's hand. **Fade** makes the later notes quieter. Each note lasts as long as you held it.

Notes played within 50 ms of each other count as one chord. The first one sounds at once and the rest follow in order, so playing live has no added delay. The arpeggio plays one note at a time, which leaves nothing to strum: switch it off, or set its order to Chord.

## Echo

Repeats every note, each time quieter. **Shift** moves each echo along the scale, or in semitones when Scale is off. Echoes stop when playback stops, and carry on over a loop.

## Limits

- Bars are counted from the time signature at that place, so a pattern of bars can jump where the time signature changes.
- Inside a container, the plugin uses the key of the project tab in front.
- REAPER lists about 2,000 extra parameters after the real ones. They carry MIDI controllers through the VST3 format.

## Writing it to the track

Put [MIDI Writer](../MidiWriter/README.md) after Note FX to turn what it plays into notes in the item.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build
```

This downloads JUCE 8.0.8. Use `-DJUCE_DIR=/path/to/JUCE` for a copy you already have. Add `-DNOTE_BUILD_SMOKE=ON` for the plugin and editor test, and `-DNOTE_BUILD_PLUGIN=OFF` for the note engine's tests alone.
