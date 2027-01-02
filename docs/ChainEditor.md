# Chain Editor v0.2.1

A plugin browser, and the selected track's effects drawn as connected nodes. Find a plugin in a few letters, drag it where the sound should pass through it, and see parallel paths the way they run. Split the sound into bands, and give each band effects of its own.

## Install

Copy `Chain_Editor.lua`, `Chain_lib.lua`, `Browser_lib.lua`, `Device_lib.lua`, `Suite_ui.lua` and `Toggle_lib.lua` from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder, and `Level_Tap.jsfx` and `Band_Joiner.jsfx` from `Effects/Grayman` into `Effects/Grayman`. For multiband, also install the [Band Splitter](../compiled/BandSplitter/README.md) plugin. Load `Chain_Editor.lua` in the Actions window. It needs ReaImGui 0.9 or newer, which you can install with ReaPack. Give it a key: the same key closes it again.

## Finding plugins

Start typing. It searches names, makers, types, your tags, and what is inside saved chains. Part of a word is enough, words can come in any order (`fab eq`), and small mistakes are fine.

- **Every plugin is listed once**, however many formats you have of it. VST3 is used first, then CLAP, VST, AU and LV2. Right-click and choose **Add as** for another one.
- **Without a search** you see your favourites, the newest plugins, the ones you used lately and most, your saved chains, and then everything.
- **Filters:** instruments, effects or chains, favourites only, type, maker and tag.
- **The star** makes a favourite. Point at a plugin and click it. The first time, it takes over REAPER's own Favorites folder. Later changes stay in this window.
- **Tags** are your own words, such as `drum bus` or `dirty`. Right-click a plugin to set them.

Types come from REAPER's own list where it has one, and from the name where it doesn't.

## Building the chain

| To | Do this |
| --- | --- |
| Add after the chosen effect, or at the end | Double-click a plugin, or press Enter |
| Add it anywhere | Drag it onto a connection |
| Run it beside another, in parallel | Drop it on the edge of that effect |
| Replace an effect | Drop it on the middle of that effect. The place, on or off, and mix stay |
| Move an effect | Drag it: onto a connection to run in turn, or onto an effect to run beside it |
| Put effects in a container | Cmd-click them (Ctrl on Windows), then right-click |
| Switch an effect on or off | Click its dot |
| Open its window | Double-click it |
| Remove | Delete key |

Right-click an effect for the rest: rename, duplicate, take offline, and **Add a clean path beside it**, which mixes the untouched sound back in.

**Across** and **Down** in the toolbar turn the chain. Running down, effects connect at the top and bottom and take much less room, and a long chain continues in a next column. Dragging works the same way; parallel paths are then side by side. The window remembers which you use.

A saved chain works like a plugin: drag it in whole, or on an effect to replace it. **Save chain** saves the track's chain. To save one container, right-click it. Type `folder/name` to sort them into folders.

**To read a large chain**, zoom in with **+** in its bottom right corner, the mouse wheel, or Cmd and **+** (Ctrl on Windows). Drag the background to move around. Click the percentage for full size, and **Fit** or Cmd and **0** to see the whole chain again.

Click an effect to see its main controls below. They are the same pages as in the [Device Strip](DeviceStrip.md), and you choose them there.

## Multiband

Use different effects for the low, middle and high parts of the sound, with any plugins you have.

1. Type `multiband` and drag **Multiband** into the chain, or double-click it. It arrives as a splitter, three bands and a joiner, all connected.
2. Drag effects into the bands. A band works like any chain: several in a row, or beside each other.
3. Click the splitter or a band to see the panel below. Drag the lines to move the splits, choose 2, 3 or 4 bands, and set each band's level.

| To | Do this |
| --- | --- |
| Hear one band, or silence it | **S** or **M** on the band |
| Add to a band from the keyboard | Click the band, find the plugin, press Enter |
| See the sound, or choose linear phase | Double-click the splitter |
| Use an effect you have, such as a compressor, on each band | Right-click it, **Split it into bands**. Then adjust each one |
| Copy an effect to the other bands | Right-click it in its band |
| Switch it all on or off | The splitter's dot |
| Go back to an ordinary chain | Right-click the splitter, **Take the bands away, keep the effects** |

- With nothing in the bands the sound keeps its level. With **Linear phase** it is exactly the original.
- Effects in a band you take away are kept, and work again when it comes back.
- A multiband moves, copies and saves as one thing. Use **Save as a chain** to keep one you like.
- Level, mute, solo and the splits can be automated, like any plugin's controls.
- In REAPER's own effects list it is a container. Leave the order inside it as it is, and add effects to the containers called Band 1 to Band 4.

## Trying things out

**Try** on a plugin, or Cmd and Enter, adds it for now. Then:

- **Instead of ...** bypasses the effect that was chosen, to compare the two. **Keep** then removes the old one.
- **Try next** swaps in the next plugin in the list.
- **Keep** leaves it in, and **Drop it** puts everything back.

## Levels

**Levels** shows the peak between steps while the song plays, so you can see where it gets too loud. Amber is close to 0 dB, and red is over it.

It works by putting small meters in the chain. They don't change the sound, and they go when you turn Levels off, choose another track or close the window. Until then, other effect lists show them as Level Tap. If REAPER closes while they are in, open the window on that track and turn Levels off.

## Limits

- A band is stereo. An effect in it can't hear another track through its sidechain.
- It shows track effects. Input effects and effects on items are not included.
- Parallel paths are added together, so two of them are usually louder than one. Levels shows by how much.
- Levels are shown between the main steps, not inside containers.
- Automation of an effect goes when you replace it. Chains are saved without automation.
- "Used most" counts what you add in this window. "Used lately" includes REAPER's own list.
- If a saved chain needs a file or plugin that is missing, REAPER asks about it as usual.

## For developers

`lua tests/Browser_test.lua` tests the search. Run it as an action in REAPER to test your real plugin list too. `tests/Chain_test.lua` tests changes to the chain, and needs REAPER. It works in a project tab of its own.
