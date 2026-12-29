# ModHub v1.2

> This is the older version, made of a JSFX and a script. [ModHub 2](../compiled/ModHub/README.md) replaces it with a single VST3. Projects that use this one keep working, and the two can be used side by side, but settings don't carry over.

ModHub runs eight modulation lanes on a REAPER track. Use LFOs, drawn curves, steps, random values, an envelope follower or XY controls to drive downstream FX parameters. The modulation and FX grids can gate modulation or switch effects independently. Sixteen scenes let you save different modulation settings and recall them from the timeline or MIDI.

The **ModHub Hub** JSFX generates the modulation. **ModHub Manager** is the Lua editor that configures the hub and creates native REAPER parameter links. Once configured, the links and scene engine keep running with the manager window closed. ModHub supports ordinary top-level FX on the same track as the hub, including the master track.

## Install

1. In REAPER, choose **Options → Show REAPER resource path**.
2. Copy [ModHub_Hub.jsfx](../Effects/Grayman/ModHub_Hub.jsfx) into `Effects/Grayman/` and [ModHub_Manager.lua](../Scripts/Grayman/ModHub_Manager.lua) into `Scripts/Grayman/` under that resource path. Create the `Grayman` folders if needed.
3. Choose **Actions → Show action list**, use **ReaScript → Load** to register `ModHub_Manager.lua`, then run the action.
4. Select the track you want to modulate and click **Add Hub** if it has no ModHub FX. Restart REAPER if it is still using an older JSFX definition.

ModHub requires no SWS or ReaImGui. Version 1.2 changes the scene state format. Start in a fresh test project or replace older ModHub instances before using it. See [test status](#test-status) for the current host verification coverage.

## First modulation link

1. Place ModHub before the destination effect on the same track. ReaEQ works for a first test.
2. Open **Routing matrix** in ModHub Manager. Pick an active source such as **LFO 1** for lane 1.
3. Use **Browse** on that lane to choose the FX and parameter. In **Patchbay / Targets**, you can also turn a destination knob first, then click **Touched** for the selected lane.
4. Play the project and watch the destination parameter move. Use the lane controls to adjust how much modulation reaches the target.

## Scenes

1. Open **Scenes** using the new header button, or `Tabs… → Scenes / Song timeline`.
2. Choose one of 16 scenes. The first time a new instance is loaded, all scenes start from the same settings.
3. Visit **LFOs**, **Curve / Steps**, **Routing matrix**, **Mod Matrix**, **Gate Grid**, **FX Grid**, etc. and edit the active scene.
4. Choose another scene and edit it differently. The previous scene is captured automatically on switching. The current scene is also captured whenever REAPER serializes the JSFX (project save/preset).
5. Use **Rename selected** for descriptive names (e.g. Verse, Build, Chorus). Names live in REAPER project extstate keyed by the FX GUID.
6. **Duplicate active** copies the active modulation settings to another of the 16 slots, then selects the destination.

A scene snapshots the *modulation generator / matrix / lane configuration* and the two rhythmic grids, including custom curve/step contents. **Destination plugin assignments, modulation range links and FX switch assignments remain global per track**, not per scene. This avoids rewiring native REAPER FX links during playback. Scenes therefore vary what those existing destinations receive rather than which plugins are connected.

Scene selection is immediate; **morphing/crossfade between scenes is not implemented yet**.

## Covering a whole song

The Scenes page manages REAPER's own **Scene select** FX automation envelope (JSFX slider 248, zero-based REAPER param 247).

- Click **Add change at bar...** and enter, for example, `33,4` to select Scene 4 at the start of bar 33.
- Click **Change at edit cursor** to create a point on the current bar for the active scene.
- Create as many events as needed across the arrangement. **Remove** only removes the selected point.
- Click **Open scene envelope** to reveal the native REAPER envelope for more advanced editing.
- Points use **square/stepped transitions**. Values in the envelope are normalized from 0 to 1 (0=scene 1, 1=scene 16).
- Bar positions are converted using REAPER's project tempo map, including time signature/tempo changes.

Once created, these points are saved by REAPER. The Lua manager does not need to remain open, and normal rendering should follow the same automation. Test renders before relying on this experimentally.

**Important:** As with other automatable parameters, a REAPER envelope in Read mode can overwrite a scene changed by MIDI or manually. Use native automation when arranging a complete song; for live MIDI scene selection, bypass/disarm the scene-select envelope (or avoid creating one) so the two controllers do not compete.

## MIDI scene changes

Put ModHub before the downstream instrument/effects on the track. Supply MIDI to the track normally:

- **MIDI channel 16, note-on numbers 36–51** select Scene 1–16 respectively (velocity > 0).
- **MIDI channel 16, CC20** maps 0–127 across the 16 scenes (`floor(CC value / 8)`).
- All MIDI messages are passed on to downstream plugins, unchanged.
- MIDI changes are applied at JSFX processing block boundaries, **not sample-accurate**.

If your downstream instrument responds to those same notes/CC, it will also receive them. Prefer using a dedicated MIDI channel (as above) that the instrument ignores.

This release implements **MIDI scene selection** only. MIDI velocity/aftertouch/CC modulation sources and note-triggered multi-stage envelopes are planned for later.

## Precision Curve Editor

Open **Curve / Steps → Precision editor...**, or `Tabs… → Precision curve`.

- Select 8, 16, 32 or 64 visible points, with Prev/Next page navigation.
- Click a node to select it, then drag vertically to adjust its level. The horizontal coordinate of each point is fixed to one of the curve's 64 uniform phase samples.
- Right-click a node or click **Exact value...** to enter a 0–1 value.
- Use **±0.010** and **±0.001** for precise adjustments.
- The original full-cycle view and waveform presets remain available in Curve / Steps.

This is a zoomable precision editor for the existing 64-point cyclic shape, **not yet a movable-breakpoint/bezier editor**. Future improvements could add non-uniform breakpoint placement, segment tangents and per-point tensions.

## Architecture notes

- The 16 scene banks are stored in **JSFX-local memory with `@serialize`**, not in 16 copies of 256 exposed parameters.
- Current scene is selected through one normal automatable JSFX slider, suitable for REAPER's native timeline and MIDI control.
- Non-output configuration params 1–247 are banked, except the original live modulation output sliders 77–84. FX bypass/wet link outputs 249–256 are also never banked.
- Packed 32/40-bit grid masks are split into three exact **16-bit** words in the serialized data so JSFX `file_mem`'s 32-bit representation cannot round them and corrupt steps.
- No per-frame Lua polling, global gmem instance collision, or external files are needed during playback.
- The architecture is now prepared for additional scene data beyond sliders. Full migration of legacy packed controls out of the original 256 parameters is still a separate refactoring step.

## Suggested host test

1. On a fresh test track, map lane 1 to ReaEQ gain and verify playback works.
2. Scene 1: LFO 1, a short mod grid and no FX switches. Scene 2: change lane sources, draw a curve and activate an FX pattern.
3. Switch between 1 and 2 repeatedly and verify **all** modulation settings, especially both grids, return accurately.
4. **Save project, close REAPER, reopen**, then confirm settings in all scenes. This is the most important new test, as offline checks cannot run REAPER's JSFX serializer.
5. Insert `1,1`, `9,2`, `17,1` song events. Play across these bars, then seek and render.
6. Disable the Scene select envelope. Send ch16 note 36 / 37, then CC20 with values 0 / 8 / 120, confirming scene changes. Other MIDI should pass through.
7. In Precision Curve, zoom to 8 points; right-click point 3 and type `0.12345`, then try the 0.001 nudge buttons.

## Test status

- [test_contract.py](../test_contract.py) static EEL2 structure, outputs, scene contract, mask precision reference.
- [test_manager_mock.lua](../test_manager_mock.lua) existing v0.4–v1.1 UI/routing mock tests plus scene selection, renaming, duplicate, song-event automation and precision editor.
- From the repository root, run `python3 test_contract.py`; `lua test_manager_mock.lua` or `texlua test_manager_mock.lua`.
- **Not run in the actual REAPER host.** The JSFX serializer ordering, FX envelope evaluation, MIDI response, and rendering still need end-to-end confirmation.
