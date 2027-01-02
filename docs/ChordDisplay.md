# Chord Display v0.1

Shows the chord and scale of the moment in large type while the song plays, with the chord that comes next. Below it, a keyboard or a fretboard lights up the notes. Put it beside your instrument and improvise.

It follows the tracks of [Chords and Scales](ChordsAndScales.md), so it works with songs from the [Song Library](SongLibrary.md) and with chords of your own.

## Install

Copy these from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder: `Chord_Display.lua`, `Song_lib.lua`, `Harmony_lib.lua`, `Key_lib.lua`, `Suite_ui.lua` and `Toggle_lib.lua`. Load `Chord_Display.lua` in the Actions window. It needs ReaImGui 0.9 or newer, from ReaPack.

**Display** in the Song Library opens it too.

## Reading it

- **The large name** is the chord. Under it are its notes, and the scale. Notes of the chord that aren't in the scale are named in amber.
- **The bar** below them fills up over the beats of the chord.
- **Next** is the following chord, and how long it takes to get there. When you repeat a part of the song, it knows that the first chord comes round again.
- **On the instrument**, the bright mark is the root, the green ones are the chord, and the small blue ones are the rest of the scale.

When nothing plays, it shows the chord at the edit cursor. Space plays and stops.

## Options

- **Keyboard, Guitar, Bass guitar** or only the names. The guitar and bass are in standard tuning, with the highest string at the top.
- The notes of the chord, of the scale, or both.
- Names of the notes, or steps of the chord, such as `b7`.
- **B flat, E flat and F instruments** see everything in the key that they read.
- Stay in front of other windows.

Make the window as large as you like, and the type grows with it. It can be docked.

If there is no Scales track, the project's key is used.
