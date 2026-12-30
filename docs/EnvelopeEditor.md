# Envelope Editor v0.1

One window for drawing any envelope of the selected track: volume, pan, mute, sends and every effect parameter. It shows the envelope large, over the track's notes or sound, with the song's regions above.

## Install

Copy `Envelope_Editor.lua`, `Envelope_curve.lua`, `Envelope_lib.lua` and `Suite_ui.lua` from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder, and load `Envelope_Editor.lua` in the Actions window. It needs ReaImGui 0.9 or newer, which you can install with ReaPack. Give it a key: the same key closes it again.

## Choosing an envelope

The list on the left has every envelope of the selected track, hidden ones too, with its value at the cursor.

- **+ Add** makes a new one: volume, pan, mute, the control you touched last, or any control of any effect.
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
| Bend a line | Hold Alt and drag it |
| Type an exact value or position | Click the point and type below, such as `-6`, `30L`, `1.2k` or `5.1.00` |
| Change the shape of a line | Click a point and choose below, or right-click |
| Select several points | Cmd and click, or drag across them |
| Nudge the selected points | Up and down arrows. Hold Shift for smaller steps |
| Delete | Delete key |
| Draw freehand, or a straight line | **Draw** or **Line** (keys 1, 2 and 3 choose the tool) |

## Sections

Drag across an empty part of the graph or along the ruler, click a region's name, or make a time selection in REAPER. The panel below then works on that section, and nothing outside it changes.

- **Set level** takes the whole section to one value: silence, 0 dB, or anything you drag or type.
- **Fill** draws a repeating shape: sine, triangle, ramps, square, random steps or random drift. **Rate** follows the tempo, even where it changes. **Depth**, **Centre** and **Phase** set the size and place, and **Fade** makes the movement grow or fade away across the section. Click a random shape again for a different one. On a volume, shapes reach 0 dB at most until you raise them.
- **My shapes** saves the section as a shape of your own, to use as a fill in any project.
- **Adjust** scales, offsets, inverts or reverses what is there, stretches it in time, smooths it, or removes points that hardly matter from recorded automation. You can go back and forth with these until you choose another section.
- **Ramps** is how long a jump takes at the edges, 10 ms unless you change it, so that it doesn't click.
- **Copy**, **Paste** and **Paste to fit** work between sections and between envelopes. With no section, Paste puts it at the edit cursor.
- **Automation item** puts the section in an item you can loop, move and reuse in the arrange view. Click the strip at the bottom of an item to edit inside it, and Esc to come back out.

Every change is one step in REAPER's undo.

## Limits

- It edits track, send and effect envelopes. Envelopes of single takes aren't in the list.
- Envelopes that are only on or off, such as mute and bypass, get square shapes and no ramps.
- Cutting through a bent line can add a few points to keep its look. It stays within half a percent of where it was.
- Stretching a section to be longer covers what comes after it.
- An automation item shows all the points of one round. Its copies and repeats change with it.

## For developers

`Envelope_curve.lua` holds all the curve maths and needs neither REAPER nor ReaImGui. Its bezier formula was measured from REAPER 7.86 and gives the same values. `lua tests/Envelope_test.lua` tests it; run the same file as an action in REAPER to test `Envelope_lib.lua` as well, in a project tab of its own.
