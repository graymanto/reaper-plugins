# Rack Manager

A REAPER plugin that switches the effects in its FX chain on and off in time with your project. Draw blocks on a looping grid: an effect is on inside its blocks and off between them.

Version 0.1 has the loop sequencer. Macros come next; see the [design](../../docs/RackManager.md).

## Use it

1. Add **Rack Manager** to a track, **above** the effects you want to switch. An effect above it still works, but switches one audio block late.
2. Click **+ Add FX** and tick the effects. Each lane starts out matching its effect: full if it was on, empty if it was bypassed.
3. Set the **Loop** length and **Grid**, then draw.

| To | Do this |
| --- | --- |
| Draw | Drag across empty space |
| Erase | Right-drag, or click a block to clear one grid step |
| Move or resize | Drag a block, or drag its edge. Hold Alt to ignore the grid |
| Cancel a drag | Escape |
| Zoom | Cmd-scroll, pinch, or the − / + / Fit buttons |
| Scroll through time | Shift-scroll, or drag the bar at the bottom |
| Open an effect | Double-click its lane name |
| Reorder lanes | Drag the dots at the left. The FX chain doesn't change |
| Undo and redo | Cmd-Z and Shift-Cmd-Z, or REAPER's own undo |

**M** keeps an effect off. **S** keeps the other lanes' effects off. The dot shows whether the effect is on right now.

The lane menu (⋮) has:

- **Switch by:** bypass, or a wet fade of 5 to 500 ms. A fade avoids clicks and lets the effect keep running. Its **Wet level** is set in this menu, because the effect's own wet knob does nothing while linked.
- **Loop length:** give a lane its own length, such as 3 beats against a 4-bar loop.
- Fill, clear, invert, copy and paste, use another effect, release and remove.

## Good to know

- When playback stops, or you turn **Enabled** off, every effect goes back to how it was when you added it. While paused, effects stay as they are.
- **Before removing Rack Manager during playback**, choose **Release all effects** in the ⋯ menu. Otherwise an effect that is off at that moment stays off. Removing it while stopped is safe.
- Switching happens at the start of an audio block, so an edge can be up to one block late (about 11 ms at 512 samples and 48 kHz).
- It controls effects in its own chain only, not inside a nested container. The container itself can be a lane. To switch the effects inside one, put Rack Manager in there with them.
- It leaves alone any effect whose bypass or wet control already has automation or modulation, and says so on the lane.
- Track and container FX chains only: not take, input or monitoring FX.

## Build

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRACK_BUILD_SMOKE=ON
    cmake --build build --parallel
    ctest --test-dir build

CMake downloads JUCE 8.0.8 unless you pass `-DJUCE_DIR=/path/to/JUCE`. Copy `build/RackManager_artefacts/Release/VST3/Rack Manager.vst3` to `~/Library/Audio/Plug-Ins/VST3`, then restart REAPER.

`rack_plugin_smoke <folder>` also saves pictures of the editor there.
