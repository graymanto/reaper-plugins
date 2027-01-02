# Device Strip v0.2

The selected track's effects side by side, each with its main controls, like the device view in Live or Bitwig. The controls come in pages of eight, and a hardware MIDI controller can turn them.

It needs ReaImGui 0.9 or newer, which you can install with ReaPack.

## Install

Copy `Device_Strip.lua`, `Device_lib.lua`, `Remote_lib.lua`, `Suite_ui.lua` and `Toggle_lib.lua` from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder. Load `Device_Strip.lua` in the Actions window and run it. Run it again to close it. A toolbar button or key is handy for this.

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

Each effect shows up to eight controls at a time. Drag up or down to turn one, with Shift for fine control. Click a switch to flip it. Right-click a control to show a different one, move it, remove it, modulate it or show its envelope.

A blue dot marks a control that something else is moving. Turning it sets where the movement starts from.

### Pages

The button beside a device's name shows its page. Click it to choose another, or scroll over it. The same menu adds, renames, moves and removes pages, up to 16.

Pages and the controls on them are kept for that plugin, on every track and in every project. *Show its usual controls* in the device's menu goes back to the original ones. Normally these are the plugin's parameters in order. Rack Manager shows its macros, and ModHub, Note FX, Envelope Follower and ReaComp have pages picked out.

## Using a MIDI controller

1. In REAPER's Preferences, under MIDI Inputs, enable the controller's input.
2. Click **Controller** in the strip, then **Learn eight knobs**.
3. Turn the eight knobs one after another, each a little way.

The knobs now turn the outlined device, on whichever track the strip shows. Click or turn something on another device to choose that one. You can also teach four buttons, to go to the next or previous page and device.

Knobs with end stops wait until they reach a control's current value, so nothing jumps when you change page or track. An amber mark shows where the knob is until then. You can switch this off in the same menu.

Endless knobs send steps instead of positions, in one of three ways. The strip works out which while it learns. If a knob goes the wrong way or jumps, choose another under *What the knobs send*.

The strip has to be running, but it can be behind another tab.

## Limits

- Nothing is sent back to the controller, so its lights and motors don't follow.
- The controller's messages still reach tracks that are armed for its input. Use a channel or port of its own if that matters.
- Notes, CCs with 128 steps and endless knobs work. Mackie Control and 14-bit CCs don't.
- Input effects and effects on items aren't shown.
- A big plugin collection can make the Add list pause for a second or two the first time.
- Controls hidden with the arrow are shown again when the strip is reopened.
