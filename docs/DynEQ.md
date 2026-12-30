# DynEQ v0.3

> This is the older version, made of a JSFX and scripts. [DynEQ 2](../compiled/DynEQ/README.md) replaces it with a single VST3. Projects that use this one keep working, and the two can be used side by side, but settings don't carry over.

DynEQ is a 4-band dynamic EQ for REAPER. Each band is a peaking filter whose gain moves with a detector, so a band can cut or boost only when a frequency range gets loud (or quiet). The detector can listen to the track itself or to another track through a sidechain. A kick can duck the bass at 60 Hz, a vocal can carve space in a guitar bus at 3 kHz, and so on.

The **DynEQ** JSFX does the processing. Three Lua actions handle the routing that sidechaining needs in REAPER:

- **DynEQ Manager**: a ReaImGui window to create, edit, meter and remove sidechain connections across the project.
- **DynEQ_Connect**: quick action that connects two selected tracks without opening the Manager.
- **DynEQ_Disconnect**: removes the sidechain between two selected tracks.

## Install

1. In REAPER, choose **Options → Show REAPER resource path**.
2. Copy [DynEQ.jsfx](../Effects/Grayman/DynEQ.jsfx) into `Effects/Grayman/` under that resource path.
3. Copy all four Lua files into `Scripts/Grayman/`. `DynEQ_lib.lua` must sit next to the others:
   - [DynEQ_Manager.lua](../Scripts/Grayman/DynEQ_Manager.lua)
   - [DynEQ_Connect.lua](../Scripts/Grayman/DynEQ_Connect.lua)
   - [DynEQ_Disconnect.lua](../Scripts/Grayman/DynEQ_Disconnect.lua)
   - [DynEQ_lib.lua](../Scripts/Grayman/DynEQ_lib.lua)
4. Choose **Actions → Show action list**, use **New action → Load ReaScript…** and load `DynEQ_Manager.lua`, `DynEQ_Connect.lua` and `DynEQ_Disconnect.lua`. Don't load `DynEQ_lib.lua` as an action. Assign shortcuts or toolbar buttons if you like.
5. The Manager needs **ReaImGui 0.9 or newer**. Install it through ReaPack: **Extensions → ReaPack → Browse packages → "ReaImGui"**. The Connect and Disconnect actions work without it.
6. Press F5 in the FX browser to rescan so the JSFX shows up.

Running `./sync-to-reaper.sh` from the repository root copies everything in `Effects/` and `Scripts/` into your REAPER resource folder, which covers steps 2 and 3.

## First connection: kick ducks bass at 100 Hz

1. Select the kick and bass tracks and run **DynEQ_Connect**.
2. Choose which track is the trigger, then the band (0 = first free band), frequency, Q, range, threshold and detector (1 = band-filtered, 2 = wideband).
3. The script then:
   - creates a pre-fader send from the trigger to the next free sidechain pair on the target (or reuses the trigger's existing pair)
   - raises the target's channel count as needed
   - sends only channels 1/2 on to the parent
   - inserts DynEQ on the target if it isn't there yet
   - configures the band

**DynEQ_Disconnect**, run with the same two tracks selected, removes the sidechain send and switches the bands on that pair back to Self and off.

## Sidechain pairs: one per trigger

Each trigger track gets its own channel pair on the target: 3/4, 5/6, 7/8 or 9/10, so a target can have up to four triggers. Each band's **SC pair** setting chooses which trigger it listens to. On a bass you can have kick → 60 Hz on 3/4 and snare → 200 Hz on 5/6, independently.

- Connecting a new trigger uses the target's next free pair. The target gets as many channels as it needs (up to 10). Only 1/2 continue to the parent.
- Connecting a trigger that's already connected reuses its pair, for example to drive a second band from the same kick.
- Disconnecting a trigger resets only the bands on its pair.

## DynEQ Manager

- **New connection:** pick a trigger and a target (or press *From selection*: first selected = trigger, second = target), then a band (*Auto* = first band that's off), frequency, Q, range, threshold and detector, and press *Connect*.
- **Connections tab:** one row per sidechained band in the project. From each row you can:
  - switch the band on or off
  - change detector, frequency, Q, threshold, range and link group
  - watch a live gain-reduction meter
  - open the plugin (*FX*) or *Remove* the band

  The **Trigger** column is a dropdown of the target's four pairs ("5/6: Snare"), so you can point a band at a different trigger. It turns orange if the pair has no trigger or several triggers share it. Clicking a track name selects the track.
- **Split:** projects made with v0.2 put every trigger on 3/4. When the Manager finds a shared pair it shows a warning with a *Split* button, which moves every trigger except the first onto its own free pair. Afterwards, point the bands at the right trigger in the Trigger column.
- **Matrix tab:** rows are triggers, columns are targets (by track number). It shows connected tracks plus the current selection, or every track if you tick the box.
  - `+` prefills the form for that pair.
  - A green cell is connected. Hover it for band details, click it to prefill the form, or right-click it to disconnect.
- Edits are undoable. Meters read `idle` when the plugin isn't processing.

## The plugin

Global controls are **Edit band** (which band's controls are shown; the others are hidden), **Output gain** and **Display range**. Each band has:

| Parameter | What it does |
| --- | --- |
| Enable | Turns the band on or off |
| Freq, Q | Centre frequency and width of the peaking filter |
| Gain | Static gain, applied all the time |
| Threshold, Ratio | Gain computer settings |
| Range | Maximum dynamic gain: negative values cut, positive values boost |
| Attack, Release | Envelope timing |
| Mode | Act when the detector is above or below the threshold |
| Detector | Self (band of the main input), Sidechain band-filtered, or Sidechain wideband |
| SC pair | Which sidechain pair (3/4, 5/6, 7/8, 9/10), and so which trigger, the band listens to |
| Link group | Bands with the same group number (1–16), on any track, share frequency and Q |

The display shows the static curve as a dim line and the live curve as a bright line.

- Drag a node to change frequency and gain.
- Use the mouse wheel to change the selected band's Q.
- Right-click a node to switch the band on or off.
- Right-click empty space to add the next free band at that spot.

A fresh insert has band 1 enabled at 100 Hz, detecting on itself, with −6 dB range. Bands 2–4 are off.

## Architecture notes

- Detection uses real audio sends, so it is sample-accurate. The detector is a peak envelope on a band-pass filter, with zero latency and no lookahead.
- Link groups exchange frequency and Q through JSFX `gmem` (`DynEQLink`) from `@block`. A band only picks up a change from another track while that track is processing (during playback, or with *Run FX when stopped* on). It is not sample-synchronised.
- Each DynEQ gets a hidden *Instance ID*, assigned automatically (including after you duplicate a track). It uses it to publish live gain to the Manager through `gmem`.
- The scripts treat any send arriving on channels 3–10 of a track that has DynEQ as a sidechain trigger.
- The scripts find the JSFX by trying the names in `FX_NAMES` at the top of `DynEQ_lib.lua`. Edit that list if you store `DynEQ.jsfx` somewhere other than `Effects/Grayman/`.

## Known limits

- v0.1 instances have no meters, and v0.1/v0.2 instances only have the 3/4 sidechain. Replace them with fresh instances to get both.
- After you update the JSFX file, REAPER may keep the old 4-pin routing for instances already in a project. If pairs 5/6 and above don't respond, check the plugin's pin connector (the "2 in 2 out" button), or insert a fresh instance.
- Ideas for v0.4: lookahead, per-band listen/solo of the detector, and mirrored "unmask" pairs.
