# Chord Pads v0.3.0

A VST3 for REAPER that puts a chord on any key, so one finger can play a whole progression. Put it before the instrument on a track, and before [Note FX](../NoteFX/README.md) if you use both: Note FX can then strum or arpeggiate the chords.

## Install

Copy `Chord Pads.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

## Start here

A new Chord Pads has the chords of the project's key on the white keys from C2, and useful chords from outside the key on the black ones. Without a project key it starts in C major. Play C2 to B2 to hear them.

To make your own progression:

1. Click a key and choose its chord below.
2. Click **+** beside one of the suggestions. It goes on the next free white key.
3. Do that again, and play the keys from left to right.

Click a chord to hear it. Drag it to another key to move it, or hold Alt (Option) to copy it.

## Choosing a chord

- **The note and the kind of chord** are the buttons in the middle: 12 notes and 50 kinds, in rows from simple to altered. Point at one for its full name.
- **Close, Drop 2, Drop 3, Spread and Shell** arrange the notes. Shell leaves the fifth out of a seventh chord.
- **Root, 1st, 2nd, 3rd** choose the lowest note, when **Keep hands still** is off.
- **-2 to +2** moves the chord by octaves. The last list adds a bass note below it.
- **Learn** takes the chord you play next, exactly as you play it, and names it if it can. Let go of all the keys to finish.
- **The keyboard at the bottom** shows the notes. Click one to add it or take it out.

## Suggestions

The list on the right shows what could follow the chosen chord, best first, with a reason. Green ones are in the key. Orange ones are from outside it. They answer in kind: plain chords after a plain chord, sevenths after a seventh, and ninths, thirteenths and altered chords after a ninth or richer.

They use the key at the top. **Project** is the key that Note FX shares; **Own** is for this Chord Pads alone. If the song has a [Scales track](../../docs/ChordsAndScales.md), **Project** becomes **Scales track**, and follows the scale at the cursor. With no key set, they use the one your chords seem to be in.

Changing the key doesn't change chords you have already chosen. To move them, use **Transpose**, or **Chord sets > Move every chord up a semitone**.

## Keep hands still

Chooses the inversion of every chord so that its middle stays near one note, **Around**. The chords then flow into each other as a pianist would play them.

Each chord is worked out by itself, not from the one before. So a song sounds the same wherever you start it, and in a render.

Learned chords stay as you played them.

## Chord sets

The numbers at the top are eight sets of chords, such as one for each part of the song. Right-click one to name, copy or empty it. Automate **Set** to change them as the song plays.

**Chord sets** fills the keys for you, from the octave on show:

- the chords or seventh chords of the key
- 16 common progressions
- a set you saved. **Save this set...** keeps one for other projects, in `Data/Grayman_ChordSets` in REAPER's resource folder.

## Playing

- One chord sounds at a time. The next one stops the last.
- **Chords last until the next** keeps a chord going after you let go, until another one or until the song stops.
- **Other keys play as they are**, so you can add a melody above. Or make them silent.

## Writing the chords to the track

Recording keeps the single keys you played, so you can still change the chords afterwards. To have the chords themselves in the item, select it and click **Write**. This switches **Chords** off, so the written notes don't set off more chords. Undo brings back both.

Write uses the set that is chosen now, and doesn't follow automation of Set or Transpose.

## Limits

- Inside a container, Write needs all the selected items to be on one track.
- If you switch Chords back on over a written item, any of its notes on a key with a chord will play that chord.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build
```

This downloads JUCE 8.0.8. Use `-DJUCE_DIR=/path/to/JUCE` for a copy you already have. Add `-DCHORD_BUILD_SMOKE=ON` for the plugin and editor test, and `-DCHORD_BUILD_PLUGIN=OFF` for the chord engine's tests alone.
