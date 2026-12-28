# Note FX v0.1

A VST3 for REAPER that works on MIDI. This version has an arpeggiator and a scale, and lets every Note FX in a project share one key. Put it before the instrument on a track.

## Install

Copy `Note FX.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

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

Random order and chance depend only on the place in the song, so playback and renders always match, even from a different bar.

A note played slightly late, up to a quarter of a step, still gets the step it was meant for.

## Scale

Keeps every note in a key. **Other notes** go to the nearest note of the scale, down, up, or are left out. It works with the arpeggio on or off.

- **Project** uses one key for the whole project. Change it in any Note FX and the others follow. It is saved in the project file.
- **Own** uses a key for this Note FX alone, which can be automated.

With **Project** chosen and no key set yet, notes aren't changed. Changing the project's key isn't an undo step.

The keyboard shows the scale, with a dot on each root, and lights the notes being played.

Scripts can read or set the project key:

```lua
reaper.SetProjExtState(0, "GraymanProjectKey", "key", "9 1453") -- A minor: root, then a mask of semitones
```

## Limits

- The key is the same for the whole song. For a change of key, automate an **Own** key.
- REAPER's MIDI editor has its own key snap, which doesn't follow the project key yet.
- Inside a container, the plugin uses the key of the project tab in front.
- REAPER lists about 2,000 extra parameters after the real ones. They carry MIDI controllers through the VST3 format.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build
```

This downloads JUCE 8.0.8. Use `-DJUCE_DIR=/path/to/JUCE` for a copy you already have. Add `-DNOTE_BUILD_SMOKE=ON` for the plugin and editor test, and `-DNOTE_BUILD_PLUGIN=OFF` for the note engine's tests alone.
