# Rhythm Patterns v0.3.2

A VST3 for REAPER that turns what you hold into a rhythm. It has two modes, chosen at the top:

- **One note** is for bass lines, plucks, pulses and sequences: anything that repeats.
- **Chord** is for strumming, picking and keyboard parts.

Each mode has its own eight patterns and its own library, so you can switch without losing anything. Put it before the instrument. If you use [Chord Pads](../ChordPads/README.md), put it after that: one finger then plays a whole accompaniment, or the bass line that goes with it.

## Install

Copy `Rhythm Patterns.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

## Start here

1. Choose **One note** or **Chord**, and hold one. Pattern 1 plays, in time with the project.
2. Click another of the eight patterns at the top, or one in the library on the right. **Try it** holds the last thing you played, to leave your hands free.
3. To change the pattern, draw in the grid.

## Playing by itself

**Follows what you play** can be changed to **Follows the Chords track**. The plugin then plays the song's own [chords](../../docs/ChordsAndScales.md), with nothing to hold and no MIDI on its track. One note plays the root of each chord, or its bass note in a chord such as G/B. Chord plays all of it. Where there is no chord, it is silent.

While the song is stopped, what you play is heard as usual. While it plays, held notes are left out, but pattern keys still work.

## One note

Each row is a distance from the note you hold. The names on the left show which note that is now.

- **Note** is the one you hold. **Octave up**, **Octave below** and **5th below** are around it.
- **2nd to 7th** are steps up the scale. **Steps in the project's key** uses the key you set in Note FX or Chord Pads, or the [Scales track](../../docs/ChordsAndScales.md) if there is one, so a line stays in key as you move it. Without a key they are the steps of a minor scale. **Steps of a major scale** and **a minor scale** always count from your note.

Hold a second note and the line moves to it. Let go, and it goes back to the first, as on a mono synth. Hold a chord and it plays from the root, with the chord's own third, fifth and seventh.

**Note length** is how much of its length each note is held: low for plucks, 100% for a smooth line. Over 100%, notes run into the next step, so a mono synth with glide slides between them. **Octave** moves the whole line.

## Chord

Each row plays one part of the chord.

- **All notes** plays the whole chord. The arrow below it is the stroke: down, up, or all notes together.
- **6 to 1** are single notes, for picking and broken chords. 1 is the lowest. A chord of three carries on an octave up.
- **Octave, Fifth and Root** are the bass. They follow the chord's root, even when the chord is upside down.

**Strum** is how long a stroke takes. For a guitar sound, choose **Notes as on a guitar**.

## Drawing a pattern

Click to add a note, and drag to make it longer. Drag a note to move it, or its right edge to change its length. Click it to remove it. Right-click for **Muted**, which makes it short and quiet, like a damped string.

**Level**, at the bottom, is how hard each step is played, as a part of how hard you play. Drag across to draw.

**...** shifts, doubles or empties the pattern. Patterns have up to 32 steps, from quarter notes to 1/32, with triplets.

## The library

52 patterns for one note: bass, electronic, plucks, pulses and sequences. 46 for chords: strumming, picking, bass, keys, electronic and world. A click puts one in the pattern you're working on, and Undo brings back what was there. **Save...** keeps your own for other projects, in `Data/Grayman_RhythmPatterns` in REAPER's resource folder.

## Guitar notes

In Chord mode, the chord is fingered as a guitarist might: open shapes where they fit, or barre chords. A downstroke plays every string, and an upstroke the four thinnest. Rows 1 to 6 are the strings. A string that isn't in the shape gives its part to the string below it, so the thumb always has a bass note.

## How it plays

- **Swing** plays every second step late; 66% is a triplet feel.
- **Human** adds small differences in time and level. They are the same each time, so a render sounds like what you heard.
- **Plays until the next note**, or chord, carries on after you let go, until the song stops.
- **Starts with the bar** keeps the pattern in time with the song whenever you play. A note that is a little late still gets its beat. **Starts with each note**, or chord, begins the pattern again every time.
- **Fill every 4 bars** plays another pattern in the last bar of every four. 2, 8 and 16 work the same way.
- **Pattern keys** are eight keys that choose the pattern as you play, from the C you pick.
- **All channels** can be set to one channel. Others pass through, such as a melody.

Every setting can be automated, including the mode and which **Pattern** plays, such as one for the verse and one for the chorus. The pattern that is playing has a yellow outline when it isn't the one you're looking at.

## Writing it to the track

Your item keeps what you played, so you can still change the pattern. To have the notes themselves, select the item and click **Write**. This switches **Patterns** off, so that the notes don't set off more patterns. Undo brings back both.

Write reads the notes in the item, not what other plugins make of them. To write several plugins together, such as Chord Pads and this one, or to keep your own notes, use [MIDI Writer](../MidiWriter/README.md). It uses the settings as they are now, and doesn't follow automation.

If it follows the Chords track, select any item on its track, even an empty one, and Write fills it with the part.

**Write replaces the notes in the item:**

- Following what you play, it turns the notes that are there into the pattern. Writing twice puts a pattern on top of a pattern, so undo first.
- Following the Chords track, the notes that are there are not used. They are replaced by the part.
- Muted notes, controllers, pitch bend and text stay. Every selected MIDI item on the track is written, and one undo brings them all back.

## Limits

- Nothing outside the scale can be drawn, such as a chromatic step between two notes.
- A sixth chord is taken for the minor seventh with the same notes: C6 gives the bass, or a one-note line, an A. Hold a low C well below the chord to keep it a C6.
- A pattern that doesn't fit the bar, such as four beats in 3/4, runs on across the bars.
- Fills count bars from the start of the song, by the time signature where you are. After a change of time signature they may come in another bar.
- Inside a container, Write needs all the selected items to be on one track.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build
```

This downloads JUCE 8.0.8. Use `-DJUCE_DIR=/path/to/JUCE` for a copy you already have. Add `-DRHYTHM_BUILD_SMOKE=ON` for the plugin and editor test, and `-DRHYTHM_BUILD_PLUGIN=OFF` for the engine's tests alone.
