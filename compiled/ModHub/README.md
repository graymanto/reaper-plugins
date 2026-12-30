# ModHub v2.1

A VST3 for REAPER that moves the controls of other effects. A rack of up to eight modulators, such as LFOs, drawn curves, steps, envelopes and notes, can move up to 32 parameters of the effects beside it. Scenes keep different setups for different parts of a song, and you can blend between them.

It replaces the [JSFX version](../../docs/ModHub.md), which keeps working in old projects. Settings don't carry over.

## Install

Copy `ModHub.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

## Start here

1. Add ModHub to the track whose effects you want to move, **before** those effects.
2. Click **Add modulator** and choose one. Point at a tile to see it move.
3. Turn on **Learn** and move a control in an effect, or choose from **+ Map parameters**.
4. Set how far it goes in the list on the right.

*Map parameters* lists everything ModHub can move. Its other modulators come first, then the effects in order. Click one on the left to look inside just that, or search across everything. You can tick parameters in several of them before you press *Map*.

Sound and MIDI pass through unchanged.

## The rack

Each card shows its modulator working. Click one to edit it below. The power button switches it off, which puts what it moves back to rest. Double-click the name to rename it. Several of a kind are numbered until you do. The dots have *Duplicate*, *Copy to scene* and *Remove*.

| | |
|---|---|
| **LFO, Curve, Steps** | One kind of modulator with three ways to start. Switch between a curve and steps at any time. |
| **Random** | New values in time, jumping or gliding. The same pattern always plays the same. |
| **Envelope** | Attack, decay, sustain and release, started by notes. |
| **Hit envelope** | The same, started when a track gets loud. |
| **Follower** | How loud this track or another one is. |
| **Note, Velocity, Pressure, Controller, Pitch bend** | What arrives by MIDI. *Learn* chooses a controller by moving it. |
| **Knob, XY pad** | Moved by hand, or automated as *Knob 1* and so on. |

## Drawing a shape

- Pick a starting shape from the button that shows the current one, and change it as you like.
- Drag points to move them. Double-click to add or remove one.
- Drag a line up or down to bend it. Right-click for steps, S-curves and bezier handles.
- **Pencil** draws freehand. The grid sets how fine it is, and Alt leaves the grid while dragging.
- For steps, drag across to set them. *Glide* slides from each to the next.

**With the song** locks it to the bars, so a render always matches. **Free** keeps its own time. **From notes** starts again with each note, and *Once* stops it at the end.

## What it moves

The list on the right belongs to the chosen modulator. Each row has its own range and curve.

- The hollow circle is the value at 0%, and the solid one the value at 100%. Put the solid one on the left to go down.
- Drag the small graph to bend the curve. Double-click for a straight line.
- Several modulators can move the same parameter. Their movements add up.
- A row's menu has **Scale the others**, once something else moves the same parameter. Instead of adding its own movement, it then sets how much of theirs gets through.
- A modulator can also move another one: its **Rate**, **Depth** or **Phase**, or the **Amount** that reaches just one of the things it moves.

Anything that could make the track louder starts by going down instead. A parameter that already has an envelope or other modulation is left alone, and marked *Already automated*.

## Routing

The **Routing** tab shows what moves what, from left to right. It lays itself out, and shows the same connections as the lists.

- **Connect:** drag from a modulator to a parameter, or to another modulator and choose *Rate*, *Depth* or *Phase*. Drop it on an effect's name, or on an empty spot, to choose from the list.
- **Move how much gets through:** drop a modulator on a wire. A slow envelope can fade in what an LFO does to a filter, without changing what else the LFO moves.
- **Set a range:** click a wire, and its range and curve appear below. *Add* and *Scale* are there too, when several modulators move the same thing. Wires that scale are dashed.
- **Remove:** click a wire and press Delete, or use *Remove*.

Modulators can run in a chain: one moves a second, which moves a third. Each step arrives one audio block later. They can also run in a circle, which is drawn underneath.

Double-click a modulator to edit it, or an effect to open it.

## Gates

The **Gates** tab decides when each modulator gets through. Drag to draw blocks, right-drag to erase, and drag a block or its edges to move it. Click a block to clear one step. Alt leaves the grid. Outside the blocks, what it moves goes back to rest, softened by *Fade*.

Right-click a name for *Fill*, *Invert* and ready-made patterns. When the song is stopped, gates are open.

## Scenes

A scene holds the whole rack: modulators, gates and ranges. **+** copies the present one. There can be 16.

- Click a scene to play and edit it.
- Slide the dot below them to play some of two scenes at once.
- **Glide** sets how long a change takes.
- In a song, automate the **Scene** parameter. Values between two scenes blend them.
- Notes C2 to D#3 on MIDI channel 16 choose scenes, and so does controller 20. This can be switched off in the Glide menu.

## Listening to another track

Choosing a track under *Listening to* makes the send for you, and stops it from reaching the parent track. All followers in one ModHub that listen elsewhere hear the same track.

## Good to know

- It can only move effects in its own chain: the same track, or the same container.
- Put it before the effects it moves. After them, it's late by one audio block.
- Parameters move once per audio block, so very fast changes come in small steps.
- **Remove the mappings before you delete the plugin.** Otherwise the parameters stay wherever they were at that moment. Bypassing is fine: they go back to rest.
- The old version's grid for switching effects on and off is now [Rack Manager](../../docs/RackManager.md)'s job.
- The links are REAPER's own parameter modulation, so they show in the [Modulation Inspector](../../docs/ModulationInspector.md). Remove them here, which also puts the parameter back.

## Building

```sh
cmake -S compiled/ModHub -B compiled/ModHub/build -DCMAKE_BUILD_TYPE=Release
cmake --build compiled/ModHub/build --parallel
ctest --test-dir compiled/ModHub/build
```

JUCE 8.0.8 is downloaded unless `-DJUCE_DIR=/path/to/JUCE` is given. `-DHUB_BUILD_SMOKE=ON` adds a test that runs the plugin and its window. The tests in `Tests/CoreTests.cpp` need neither JUCE nor REAPER.
