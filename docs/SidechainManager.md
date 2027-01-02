# Sidechain Manager v0.1

A sidechain in REAPER takes up to five settings: a send to spare channels, enough channels on the target track, a parent send that leaves those channels out, the plugin's input pins, and often a switch in the plugin itself. Sidechain Manager does all of them from one choice: this track triggers that plugin.

It works with any plugin that names its sidechain inputs, such as ReaComp, ReaGate and most third-party compressors and gates, and with plugins inside containers and racks.

- **Sidechain Manager**: a window to connect, adjust, meter, repair and remove sidechains across the project.
- **Sidechain_Connect**: a quick action that offers every sidechain between two selected tracks in a menu.

## Install

1. In REAPER, choose **Options → Show REAPER resource path**.
2. Copy these four files into `Scripts/Grayman/` under that path, or run `./sync-to-reaper.sh` from the repository root:
   - [Sidechain_Manager.lua](../Scripts/Grayman/Sidechain_Manager.lua)
   - [Sidechain_Connect.lua](../Scripts/Grayman/Sidechain_Connect.lua)
   - [Sidechain_lib.lua](../Scripts/Grayman/Sidechain_lib.lua)
   - [Suite_ui.lua](../Scripts/Grayman/Suite_ui.lua)
   - [Toggle_lib.lua](../Scripts/Grayman/Toggle_lib.lua)
3. Choose **Actions → Show action list**, then **New action → Load ReaScript…**, and load the first two. The other two aren't actions, but must sit beside them.
4. The Manager needs **ReaImGui 0.9 or newer**, from ReaPack. The quick action works without it.

The window uses the Funnel Sans font if it is installed, and ImGui's own font otherwise.

## Connect

Choose a **trigger** and what it **ducks or controls**, then click **Connect**. If the target track has no plugin with a sidechain, the list offers to add ReaComp or ReaGate. Search for the track's name to add one beside plugins it already has.

**Use selection** fills both in. The first selected track is the trigger and the second is the target. If a plugin's window is in front, that plugin is the target.

Connecting then:

- sends the trigger to a pair of channels nothing else uses, before its fader, so mixing the trigger doesn't change the effect
- adds channels to the target track, and to any containers around the plugin
- keeps the trigger out of the parent track or master
- maps the plugin's sidechain pins to those channels
- switches the plugin to its sidechain, if its setting can be recognised

Each connection is one undo step. One trigger feeding several plugins on a track shares a single send. Several triggers into one plugin are mixed. A connection that would cause feedback is refused.

## The list

Each row is one trigger and one plugin. Click the plugin's name to open it.

| Control | What it does |
| --- | --- |
| Level | Trigger level. Drag, hold Shift for fine control, double-click for 0 dB. If several plugins on the track share the send, it changes for all of them. |
| Pre / Post | Takes the trigger before or after its fader. |
| M | Mutes the trigger. |
| Trigger | The level arriving. It shows `?` if the trigger's fader is all the way down, because REAPER's meter comes after it. The sidechain still works. |
| Ducking | Gain reduction in dB, for plugins that report it to REAPER. It can move slightly before the trigger meter, because REAPER processes effects ahead of playback. |
| × | Removes the sidechain. If nothing else triggers the plugin, it goes back to its own input. |

A row turns amber when something is wrong. **Fix** repairs the routing:

- the plugin is still listening to its own track
- the track has too few channels, so the trigger never arrives
- the trigger can also be heard on the parent or master

Sends to channels 3 and up on tracks with no sidechain plugin are left out, because they are usually surround or multi-output routing.

## Limits

- **The plugin's own switch.** The Manager sets it for ReaComp, ReaGate, TDR Nova, ZL Compressor and others whose setting is clearly named. Some plugins have several, or don't tell REAPER about it. The Manager then says so, and you switch it on in the plugin.
- **Stock JSFX compressors** with an "aux (use with caution!)" setting are routed but not switched on, because of that warning.
- **Unnamed inputs.** Plugins that call their inputs "Input 3" and "Input 4" aren't listed, because those are more often surround channels. ReaTune is one.
- **Plugins that always listen.** Some have no switch and use channels 3/4 as soon as anything arrives there. They appear in the list beside the plugin you connected, because they do hear the trigger.
- **Offline plugins** aren't listed.
- For DynEQ 2, choose the track inside [the plugin](../compiled/DynEQ/README.md). For the older DynEQ, use [DynEQ Manager](DynEQ.md), which also sets up its bands.

## How it was checked

`tests/Sidechain_test.lua` runs inside REAPER, in a project tab of its own that it closes afterwards. It covers routing, shared triggers, repairs, removal and nested containers, and connects TDR Nova, ZL Compressor, MCompressor, kHs Compressor and VoxDucker where installed. For those five it checks the routing and switch, not the sound.

Rendered audio confirmed the sound for ReaComp on a track and inside a container: the gain followed the trigger and not the track, no trigger leaked into the output, and removing the connection restored the original behaviour.
