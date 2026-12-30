# CurveShaper

Draw curves, and let them move controls or shape a track's volume. A VST3 effect for REAPER, version 0.2.

![CurveShaper](Preview.png)

- **Four curves**, each with its own shape, length, start and targets
- **Up to 16 targets**, on the same track or on others, each with its own range and response
- **Starts** with the song, right away, or on a MIDI note, a MIDI CC or a sound. All of them can follow the tempo.
- **Volume** shaping, sample by sample, for ducking, gating and tremolo

## Install

Copy `CurveShaper.vst3` to your VST3 folder (`~/Library/Audio/Plug-Ins/VST3/` on macOS), or [build it](#build), and rescan in REAPER. It needs REAPER 7 to move other effects' controls. Volume shaping works in any VST3 host.

Projects made with version 0.1 open as they were, with their curve, target, settings and automation.

## Quick start

**Move a control.** Choose **Shapes** and pick one. Turn on **Learn** and move a control in any effect: it's now mapped. Press play. Drag the two ends of the bar in the list to set how far it goes.

**Duck a track under the kick.** Add CurveShaper to the track to duck. Choose **Shapes → Pump** and switch on **Volume**. Set **Starts** to *On a sound*, and choose the kick under **Hears**. CurveShaper makes the send for you. Set the length to 1/4 and press play. The kick shows behind the curve, so you can shape the curve around it.

**Restart on a note.** Set **Starts** to *On a MIDI note*. **Tempo** keeps the length in time with the song, and **Note** can narrow it to one note, such as the hi-hat in a drum part.

## The curves

The four tabs show each curve, how long it lasts and what it moves. Click one to edit it. The others stay faintly visible behind it. Right-click a tab to copy or paste a shape, even to another CurveShaper, or to reset the curve.

| In the graph | |
| --- | --- |
| Double-click | Adds a point, or removes the one you click |
| Drag a point | Moves it. **Shift** moves it more finely, and **Alt** ignores the grid |
| Drag the line | Bends that part |
| Drag on empty space | Selects points. **Cmd-click** adds or takes away one |
| **Delete** | Removes the selected points |
| Right-click | Other shapes for that part: straight, bend, S-curve, sine, step and Bézier |
| Scroll | Zooms. **Shift**-scroll moves sideways. Double-click the edge to see everything |

- **Draw** is freehand, and **Line** replaces a part with a straight one. With **Snap** on, both follow the grid.
- **Invert** turns the curve upside down.
- **Waveform** shows the track's sound behind the curve, from before any volume shaping. When a sound starts the curve, that sound shows too, in a lighter shade and lined up with the curve.
- **Undo** and **Redo** are REAPER's own. The buttons only light up for steps made in CurveShaper.

## How it plays

| Control | |
| --- | --- |
| Starts | *With the song*: locked to the timeline. *Right away*: runs freely. *On a MIDI note*, *CC* or *sound*: starts again each time |
| Hz / Tempo | For all but *With the song*: whether the length is a rate or a note length |
| Length | From 1/64 to 32 beats, with triplets and dotted lengths |
| Loop, Once, Ping-pong | At the end: start again, stay there, or turn round. *With the song* it always repeats |
| Depth | How far below the top the curve can pull |
| Offset | Moves the whole curve up or down |
| Phase | Starts the curve further along |
| Smooth | Rounds off sudden changes |
| Above | For *On a sound*: how loud it has to be. The line shows how loud it is |

Choosing *On a sound* also sets **Once** and turns on **Waveform**. With **Loop**, the curve repeats until the next hit. Stopping the song ends whatever a note or sound started.

While nothing plays, and before the first trigger, a curve rests at the top. So its targets rest at the solid end of their range, and the volume is untouched.

## What it moves

**Learn** maps whatever control you move next, on any track. **Map parameters** lists every parameter of the effects on this track. New targets belong to the curve you're looking at. To move one to another curve, use its menu (⋮) → **Moved by**.

The bar shows the range in the effect's own units. The hollow end is the bottom of the curve and the solid end is the top. Swap them to turn the control the other way. The small graph on the right bends the response.

| | On the same track | On another track |
| --- | --- | --- |
| How | REAPER's own parameter link | CurveShaper sets the value while playing |
| Renders offline | Yes | No |
| Undo | Clean | REAPER adds an "Edit FX parameter" step when it stops moving, which clears Redo |

For an exact render, put CurveShaper on the target's own track. Curves that run with the song stay in step, wherever they are.

A target that already has an envelope or other modulation is left alone and marked in the list. Targets inside containers can be mapped only when CurveShaper is in the same container.

A target from version 0.1 is set directly, even on the same track. Choose **Use REAPER's own link** in its menu to have it render too.

You can also link by hand to **Modulation Output**, which is the first curve.

## Build

Needs CMake 3.22, a C++20 compiler and git. JUCE 8.0.8 is fetched, or pass `-DJUCE_DIR=/path/to/JUCE`. JUCE has its own licence.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCS_BUILD_SMOKE=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/curve_processor_smoke pictures   # also saves pictures of the window
```

On Linux, first install `build-essential cmake git libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxext-dev libxinerama-dev libxrandr-dev libxcursor-dev libxcomposite-dev libgl1-mesa-dev`. Only the macOS build has been tested.

| Path | |
| --- | --- |
| `Core/` | Curves, drawing tools, shapes and timing. Needs neither JUCE nor REAPER |
| `Source/Processor` | Parameters, audio, saved state and links |
| `Source/Distant` | Targets on other tracks |
| `Source/Graph`, `Source/Editor` | The window |
| `Reaper/` | From before mapping was built in: a script that links the last touched parameter, and a test plugin for links |
| `../Shared/` | The look, target list, picker and REAPER links, shared with the other plugins |

The parameters' order is saved in projects, so new ones only go at the end.
