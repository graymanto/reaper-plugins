# Envelope Editor v0.2

One window for drawing any envelope of any track: volume, pan, mute, sends and every effect parameter. It shows the envelope large, over the track's notes or sound, with the song's regions above.

## Install

Copy `Envelope_Editor.lua`, `Envelope_curve.lua`, `Envelope_lib.lua`, `Suite_ui.lua` and `Toggle_lib.lua` from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder, and load `Envelope_Editor.lua` in the Actions window. It needs ReaImGui 0.9 or newer, which you can install with ReaPack. Give it a key: the same key closes it again.

## Choosing an envelope

The list on the left has every envelope in the project under its track, hidden ones too, with its value at the cursor.

- **All tracks** lists them all. Selecting a track in REAPER scrolls to it and leaves the envelope you're editing open.
- **Selected track** lists only the track you have selected, and changes with it.
- **The search box** finds envelopes by track, control or effect.
- **A track's name** folds its envelopes away. Its **+** adds an envelope to that track.
- **+ Add** does the same for the selected track: volume, pan, mute, the control you touched last, or any control of any effect.
- **The eye** shows an envelope faintly behind the one you're editing.

## Moving around

| To | Do this |
| --- | --- |
| Zoom in time | Mouse wheel |
| Zoom in height | Cmd (Ctrl on Windows) and the wheel |
| Scroll | Swipe sideways, Alt and the wheel, or drag with the middle button |
| See the section, or the whole song | **Fit** |
| Keep it together with the arrange view | **Follow arrange** |
| Move the edit cursor | Click the ruler |

**Behind** chooses whose notes or sound to show: this track, another one such as the drums, or nothing.

## Points and lines

| To | Do this |
| --- | --- |
| Add a point | Double-click |
| Move a point, or a whole line | Drag it. Hold Shift to ignore the grid |
| Select several points | Drag a box around them. Hold Cmd or Shift to add to the selection |
| Add a point to the selection, or take it out | Cmd and click |
| Move the selected points | Drag any one of them |
| Bend a line | Select the point at either end and drag a yellow handle, or hold Alt and drag the line |
| Make a bent line straight | Double-click one of its handles |
| Type an exact value or position | Click the point and type below, such as `-6`, `30L`, `1.2k` or `5.1.00` |
| Change the shape of a line | Click a point and choose below, or right-click |
| Nudge the selected points | Up and down arrows. Hold Shift for smaller steps |
| Delete | Delete key |
| Draw freehand, or a straight line | **Draw** or **Line** (keys 1 to 4 choose the tool) |

Point at a line to see its shape. With points selected, the lines after them are highlighted, and those are the ones the shape buttons change. If the lines have different shapes, each shape in use shows how many have it. Hollow handles belong to lines that aren't beziers yet, and become beziers when you drag them. Handles show for up to eight selected points.

## Sections

Drag along the ruler, drag across the graph with the **Section** tool (key 4), click a region's name, or make a time selection in REAPER. **Use as section** takes the part that the selected points cover. The panel below then works on that section, and nothing outside it changes.

The points in a section light up, and it moves as one piece. Drag it in the graph or on the ruler to move it. Hold Cmd (Ctrl on Windows) to copy it instead; once the copy shows you can let go of the key. Drag it by one of its points to move it up and down as well. Esc cancels the drag, and clicking a point without dragging goes back to editing points. A section replaces what was where it lands, and keeps its length in beats if the tempo changes. Drag either end on the ruler to change the section's length.

- **Set level** takes the whole section to one value: silence, 0 dB, or anything you drag or type.
- **Fill** draws a repeating shape: sine, triangle, ramps, square, random steps or random drift. The **Rate** slider goes from the whole section to the fastest notes, in time with the tempo even where it changes. It stops at named lengths, which the arrow beside it lists. Hold Shift for lengths in between. **Depth**, **Centre** and **Phase** set the size and place, and **Fade** makes the movement grow or fade away across the section. Click a random shape again for a different one. On a volume, shapes reach 0 dB at most until you raise them.
- **Saved** keeps the section as a shape of your own, to use as a fill in any project.
- **Adjust** scales, offsets, inverts or reverses what is there, stretches it in time, smooths it, or removes points that hardly matter from recorded automation. You can go back and forth with these until you choose another section.
- **Ramps** is how long a jump takes at the edges, 10 ms unless you change it, so that it doesn't click.
- **Copy**, **Paste** and **Paste to fit** work between sections and between envelopes. With no section, Paste puts it at the edit cursor.
- **Automation item** puts the section in an item you can loop, move and reuse in the arrange view. Click the strip at the bottom of an item to edit inside it, and Esc to come back out.

Every change is one step in REAPER's undo.

## Limits

- It edits track, send and effect envelopes. Envelopes of single takes aren't in the list.
- Envelopes that are only on or off, such as mute and bypass, get square shapes and no ramps.
- REAPER stores one amount of bend for each line, so the two handles of a line move together.
- Cutting through a bent line can add a few points to keep its look. It stays within half a percent of where it was.
- Stretching a section to be longer covers what comes after it.
- An automation item shows all the points of one round. Its copies and repeats change with it.

## For developers

`Envelope_curve.lua` holds all the curve maths and needs neither REAPER nor ReaImGui. Its bezier formula was measured from REAPER 7.86 and gives the same values. `lua tests/Envelope_test.lua` tests it; run the same file as an action in REAPER to test `Envelope_lib.lua` as well, in a project tab of its own.
