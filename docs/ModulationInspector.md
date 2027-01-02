# Modulation Inspector v0.1

One list of everything that moves a plugin parameter in the project, showing what drives what. You can switch each one off, change it or remove it without hunting through plugin windows.

It lists:

- REAPER's own parameter modulation: **LFO**, **audio control**, **parameter links** and **MIDI links**
- links made by **Rack Manager**, **ModHub**, **Envelope Follower** and **CurveShaper**
- **CurveShaper** targets on other tracks

It looks at effects on tracks, inputs, items, the master and monitoring, and inside containers. Envelopes and MIDI learn aren't listed.

## Install

1. In REAPER, choose **Options → Show REAPER resource path**.
2. Copy these three files into `Scripts/Grayman/` under that path, or run `./sync-to-reaper.sh` from the repository root:
   - [Modulation_Inspector.lua](../Scripts/Grayman/Modulation_Inspector.lua)
   - [Modulation_lib.lua](../Scripts/Grayman/Modulation_lib.lua)
   - [Suite_ui.lua](../Scripts/Grayman/Suite_ui.lua)
   - [Toggle_lib.lua](../Scripts/Grayman/Toggle_lib.lua)
3. Choose **Actions → Show action list**, then **New action → Load ReaScript…**, and load `Modulation_Inspector.lua`. The other two aren't actions, but must sit beside it.
4. It needs **ReaImGui 0.9 or newer**, from ReaPack.

## The list

Each row is one parameter. REAPER can drive a parameter from several sources at once, and those share a row.

| Control | What it does |
| --- | --- |
| Switch | Turns the modulation off and on. Off puts the parameter back on its baseline and keeps every setting. For a CurveShaper target on another track it bypasses that CurveShaper, with all its curves. |
| Left name | What drives the parameter. Click it to open that plugin. |
| Right name | The parameter, plugin and place. Click it to open the plugin. |
| Bar | The parameter as it moves. The amber mark is its baseline. |
| ⌄ | Shows the settings: baseline, and the main controls of each source. Drag to change, hold Shift for fine control, double-click to reset. **REAPER's window** opens the full set. |
| × | Removes the modulation and puts the parameter back on its baseline. With several sources, open the settings to remove just one. |

The buttons above the list show one kind at a time, and the search box looks at every name. **Modulate last touched** opens REAPER's modulation window for the control you moved last.

Every change can be undone.

A row turns amber when the modulation can't work: the plugin it follows is missing or offline, it follows itself, or a CurveShaper is held back by an envelope or REAPER's own modulation on the same parameter.

## Switching off

REAPER discards a parameter's modulation settings if you move the parameter while its modulation is off. The Inspector keeps its own copy in the track or item, saved with the project, so turning it on again restores everything. This covers modulation turned off here, not in REAPER's window. The copy belongs to that plugin, so a duplicated track won't show modulation that was off.

The parameter isn't put back on its baseline if it has an envelope, or if the track is in touch, latch or write mode, where the move would be recorded.

## Limits

- **Rack Manager, ModHub, Envelope Follower and CurveShaper links** can be switched and adjusted here, but are removed in their own windows, which also put the parameter back.
- **CurveShaper targets on other tracks** are changed in CurveShaper.
- **The audio curve and MIDI message** are set in REAPER's window.

## How it was checked

`tests/Modulation_test.lua` runs inside REAPER, in a project tab of its own that it closes afterwards. It covers each kind of modulation, every place effects can be, containers, switching, undo and removal. Reading 308 modulations on 104 tracks took about 6 ms.

During playback, an LFO's parameter stayed on its baseline while off, and moved over the same range once on again.
