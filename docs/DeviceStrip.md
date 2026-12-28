# Device Strip v0.1

The selected track's effects side by side, each with its main controls, like the device view in Live or Bitwig.

It needs ReaImGui 0.9 or newer, which you can install with ReaPack.

## Install

Copy `Device_Strip.lua`, `Device_lib.lua` and `Suite_ui.lua` from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder. Load `Device_Strip.lua` in the Actions window and run it. Run it again to close it. A toolbar button or key is handy for this.

**Dock** puts it in the docker at the bottom of REAPER, and it stays there next time. Make the docker about 240 pixels high or more for two full rows of controls.

## The strip

It follows the selected track, the master included. **Follow selection** changes to **Locked here** when clicked, and then the strip stays on that track. **Effects on** switches the track's whole chain off and on.

Scroll with the mouse wheel. The plus at the end adds an effect.

## Devices

| Do this | To |
| --- | --- |
| Click the dot | Bypass the effect, or switch it on |
| Click the name | Open or close its window |
| Drag the name | Move it. A line shows where it will go. Hold Cmd (Ctrl on Windows) to copy, press Esc to cancel |
| Drag the percentage | Set how much of the effect is mixed in |
| Click the arrow | Show or hide its controls |
| Right-click the name | Hear only what it changes, take it offline, rename, duplicate or remove it |

A container is a frame around the effects inside it, and you can drag effects in and out. Two bars between effects, in place of an arrow, mean they run in parallel.

## Controls

Each effect shows up to eight controls. Drag up or down to turn one, with Shift for fine control. Click a switch to flip it. Right-click a control to show a different one, move it, remove it, modulate it or show its envelope.

Your choice is kept for that plugin, on every track and in every project. *Show its usual controls* in the device's menu goes back to the original ones. These are normally the plugin's first eight parameters. Rack Manager shows its macros, and ModHub, Note FX and ReaComp also have their most useful controls picked out.

A blue dot marks a control that something else is moving. Turning it sets where the movement starts from.

## Limits

- Input effects and effects on items aren't shown.
- A big plugin collection can make the Add list pause for a second or two the first time.
- Controls hidden with the arrow are shown again when the strip is reopened.
