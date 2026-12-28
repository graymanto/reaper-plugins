# Rack Manager

A REAPER plugin that switches the effects in its FX chain on and off in time with your project, blends between parallel effect chains, and gives you eight macro knobs that each control many parameters. Draw blocks on a looping grid: an effect is on inside its blocks and off between them.

This is version 0.7. The [design](../../docs/RackManager.md) covers how it works, the test results and what comes next.

## Use it

1. Add **Rack Manager** to a track, **above** the effects you want to switch. An effect above it still works, but switches one audio block late.
2. Click **+ Add FX** and tick the effects. Each lane starts out matching its effect: full if it was on, empty if it was bypassed.
3. Set the **Loop** length and **Grid**, then draw.

| To | Do this |
| --- | --- |
| Draw | Drag across empty space |
| Erase | Right-drag, or click a block to clear one grid step |
| Move or resize | Drag a block, or drag its edge. Hold Alt to ignore the grid |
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

## Patterns

The tabs above the lanes are patterns: up to 16 sets of blocks to switch between. Each has its own loop length and lane lengths. Effects, mute, solo and macros are shared.

| To | Do this |
| --- | --- |
| Add a pattern | **+** copies the open one. For a blank one, right-click a tab |
| Play a pattern | Click its tab |
| Rename | Double-click the tab |
| Duplicate or delete | Right-click the tab |

The bright tab is open for editing and the triangle marks the one playing. A tab with a pulsing outline is waiting for its turn.

- **When it switches:** at the next bar line, or straight away if you choose **Switch at once**. A change up to a 1/16 note after the bar line still counts for that bar.
- **Position:** patterns stay locked to the project, so a 4-bar pattern that comes in at bar 3 plays from its third bar.
- **Follow:** when on, the editor shows whichever pattern plays. Turn it off to edit one pattern while another plays; clicking a tab then only opens it.
- **Automation:** automate the **Pattern** parameter in REAPER, with square envelope points.
- **MIDI:** in the ⋯ menu, turn on **Choose by MIDI program change**. Program 1 picks pattern 1, on any channel; some gear counts programs from 0. The MIDI must reach this FX chain. While this is on, only MIDI chooses what plays.
- **Deleting a pattern** never renumbers the others, so automation stays right. Choosing a number with no pattern leaves every effect as it was.

## Song timeline

For the few songs where patterns aren't enough, such as one delay throw in the last chorus. It stays out of sight until you ask for it.

1. In the ⋯ menu, choose **Open timeline**. It shows the whole project, with REAPER's regions along the top.
2. Draw blocks as usual. Zoomed out, they snap to whole bars. Zoom in for the finer grid.
3. Click the **Timeline** tab to go back to the patterns. The tab only stays if you drew something.

- **Only the lanes you draw on change.** Those lanes follow the timeline all the way through, so they're off outside its blocks. Every other lane keeps playing its pattern.
- **On the pattern view**, a lane that follows the timeline says "On the timeline" and its pattern blocks are dimmed.
- **To hand a lane back to its patterns**, clear it on the timeline, from the lane menu (⋮).
- **Play timeline** and **Clear timeline** are in the ⋯ menu once there's something on it.
- Blocks stay where you drew them. Moving a region in REAPER doesn't move them.

## Chains

Chains are alternative sets of effects that run side by side. You can switch between them or blend them. **Chains** in the toolbar shows or hides them.

1. Click **+ Add chain**, choose **From effects in this chain...** and tick the effects. They move into a REAPER container of their own. The first time, you also get **Clean**, a chain with no effects.
2. Add up to eight chains, from existing effects or empty. Double-click a chain to open it in REAPER and add effects to it.
3. Click a chain to hear it alone, or drag the slider under the chains to blend from one to the next.

The first list on the right sets what moves the blend:

- **Chain control:** the slider, which is also a **Chain** parameter you can automate in REAPER. Chain 1 is at 1, chain 2 at 2, and 1.5 is an even mix of the two.
- **A macro:** 0% is the first chain and 100% the last. The same macro can still control its mapped parameters.
- **Pattern:** each pattern remembers its own chain or blend.

Good to know:

- **Crossfade** sets how long a jump between chains takes, from 5 ms to 2 s.
- Only neighbouring chains blend, and their shares always add up to 100%. If the sound dips halfway between two very different chains, turn on **Keep loudness even between unrelated sounds** in the ⋯ menu.
- A chain's menu (⋮) has rename, level and remove. Removing a chain keeps its container, bypassed and placed after the others. The other chains keep their numbers, so automation stays right.
- The chains must stay next to each other in REAPER. If something gets between them, **Put side by side** appears and fixes it.
- An effect used by a lane or macro can't move into a chain, because Rack Manager only controls effects beside it. To sequence effects inside a chain, add another Rack Manager in there. A whole chain can also be a lane.
- Every chain keeps running, even when silent, so its tails carry on and its CPU use doesn't drop.
- Chains work while stopped, and with **Sequencer off**.
- To undo adding or removing a chain, use REAPER's undo. It clears Rack Manager's own undo history.

## Macros

The eight knobs above the lanes are macros. **Macros** in the toolbar shows or hides them.

1. Click a knob to open it.
2. Click **+ Map parameters** and tick parameters from any effect in the chain. Or turn on **Learn** and move the controls you want.
3. Set each parameter's range by dragging its two handles. The hollow handle is the value at 0%, and the solid one is the value at 100%. Swap them over to make a parameter fall as the macro rises.
4. Drag up or down in the curve box to bend the response.

| To | Do this |
| --- | --- |
| Turn a macro | Drag the knob up or down. Hold Shift for fine control, double-click for 0 |
| Rename a macro | Double-click its title in the open panel. The name also appears in REAPER |
| Return to the lanes | **Done** |

- Mapping a parameter doesn't move it unless it sits at one end of its travel with the macro partway up. The range then starts as the full travel.
- Macros can be automated, and REAPER records only the macro, not the parameters it moves.
- A mapped parameter follows its macro, so its own knob does nothing until you release it.
- A parameter can belong to one macro only. All eight macros share 64 mappings.
- Macros work while stopped or playing, and with **Sequencer off**. Turning a macro **while paused** has no effect until you play or stop.

## Build a rack

**Build rack** moves Rack Manager and the effects you tick into one REAPER container, so you can move, bypass or save them as a unit. Your blocks, macros and links carry over, and one REAPER undo reverses it.

- Effects used by a lane or macro are ticked and locked, because Rack Manager can only control effects beside it.
- Rack Manager goes first and the rest keep their order. An effect you leave out from between ticked ones ends up after the rack.
- The container gets the track's channel count, so sidechain inputs still arrive. If you add track channels later, raise the container's count too.
- Building during playback can cause a short glitch.
- Once Rack Manager is in a container, the button becomes **Save rack**.

## Save and reuse a rack

1. Click **Save rack**, name it and click **Save**. The rack takes that name too.
2. To use it again, find it in REAPER's FX browser under **FX Chains**, listed as `Racks/` and its name. Or choose **Add a saved rack** in the ⋯ menu, which puts it after the current rack.

- A saved rack has everything: its effects and their settings, blocks, patterns, the timeline, macros and their mappings, and chains. Every copy is independent.
- Automation drawn in the project isn't saved with it. Macros start where they were when you saved.
- Saving under an existing name replaces that rack. The button then says **Replace**.
- Racks are ordinary REAPER FX chain files, in `FXChains/Racks` in REAPER's resource folder. **Show saved racks** in the ⋯ menu opens it. Whoever you give one to needs Rack Manager and the same plugins. Samples and other files that a plugin loads aren't included.

## Good to know

- When playback stops, or you switch to **Sequencer off**, every sequenced effect goes back to how it was when you added it. While paused, effects stay as they are.
- **Before removing Rack Manager during playback**, choose **Release all effects** in the ⋯ menu. Otherwise an effect that is off at that moment stays off. Mapped parameters keep their current values either way. Removing it while stopped is safe.
- Switching happens at the start of an audio block, so an edge can be up to one block late (about 11 ms at 512 samples and 48 kHz).
- It controls effects in its own chain only, not inside a nested container. The container itself can be a lane. To switch the effects inside one, put Rack Manager in there with them.
- It leaves alone any control that already has automation or modulation, and says so on the lane or in the macro.
- Track and container FX chains only: not take, input or monitoring FX.

## Build

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRACK_BUILD_SMOKE=ON
    cmake --build build --parallel
    ctest --test-dir build

CMake downloads JUCE 8.0.8 unless you pass `-DJUCE_DIR=/path/to/JUCE`. Copy `build/RackManager_artefacts/Release/VST3/Rack Manager.vst3` to `~/Library/Audio/Plug-Ins/VST3`, then restart REAPER.

`rack_plugin_smoke <folder>` also saves pictures of the editor there.
