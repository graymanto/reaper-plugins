# Capture MIDI v0.1

Gets back what you just played, even though nothing was recording, and turns it into a loop. It works out the tempo, where the bar starts and how many bars to keep.

REAPER 7 quietly remembers the MIDI that comes in. Capture MIDI reads that memory, so it doesn't have to be running while you play.

## Install

Copy `Capture_MIDI.lua`, `Capture_MIDI_Quick.lua`, `Capture_lib.lua`, `Suite_ui.lua` and `Toggle_lib.lua` from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder, and load the first two in the Actions window. The window needs ReaImGui 0.9 or newer, which you can install with ReaPack. The quick action doesn't.

## Two ways to use it

- **Capture_MIDI_Quick** puts the last thing you played on the selected track at once. Give it a key.
- **Capture_MIDI** opens a window where you can see the notes and change what was worked out before you insert them. It shows new playing by itself, about a second and a half after you stop.

Both put a looping item at the start of the bar the edit cursor is in. With no track selected they use an armed track, or make a new one. If the track has a MIDI input, only what came in on that input is used. One undo takes it all back, the tempo too.

## Tempo

| Choice | What it does |
| --- | --- |
| **Set project to** | Changes the project's tempo to match your playing. The usual choice in an empty project. Not offered once the project has tempo markers |
| **Fit to project's** | Keeps the project's tempo and stretches your playing to match. The usual choice once the project has items in it |
| **Leave as played** | Keeps the exact timing, as if it had been recorded |

If you played along while the project was running, there is nothing to work out. The notes go back exactly where you played them.

The tempo can come out at half or double what you had in mind, because both often fit. **/2** and **x2** put that right.

## The loop

- **Click a bar** to start the loop there.
- **Loop** sets how many bars it has. A part you played several times is cut to one round, and the last full one is chosen.
- **Move bar start** moves the first beat of the bar. Use it if you began with a pick-up: the notes before the bar then lead back into the loop from its end.
- **Tighten** moves the notes towards the grid. At 0% your timing is kept.
- **Phrase** steps back to what you played earlier. Four seconds of silence start a new phrase.

Pedal, pitch bend and other controllers come along with the notes.

## Limits

- It needs at least three notes or chords at different times to find a tempo. With fewer, they are left as played.
- It expects one fairly steady tempo. Playing with a lot of rubato is better left as played.
- It assumes that you start on the first beat of a bar.
- In a loop that REAPER is playing, only the last time round keeps its place in the song.
- Looking at what was played clears REAPER's redo history. If there is something to redo, the window waits for you to click **Look again**.
- It can't look while REAPER is recording.
