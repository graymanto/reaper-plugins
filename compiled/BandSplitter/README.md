# Band Splitter v0.1

A VST3 for REAPER that splits the sound into 2 to 4 bands, each with effects of its own. The [Chain Editor](../../docs/ChainEditor.md#multiband) adds it, connects it and lets you drag effects into the bands, so start there. By itself it changes nothing.

## Install

Copy `Band Splitter.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, and `Band_Joiner.jsfx` from `Effects/Grayman` into `Effects/Grayman` in REAPER's resource folder. Then restart REAPER.

## The window

- **Drag a line** to move a split. Hold Shift for fine control, and double-click to reset it.
- **2, 3 or 4 bands.** Effects in a band you take away are kept, and work again when it comes back.
- **M** and **S** mute a band, or play only that one. **Level** is how loud a band is after its effects.
- **No delay** is for playing and mixing. The bands together keep their level, but their phase turns around each split, as in most multiband effects.
- **Linear phase** leaves the phase alone, so empty bands are exactly the original. It adds about 64 ms, which REAPER lines up with the other tracks. Hits can get a faint sound just before them at low splits.

The bands fall by 24 dB for each octave. Splits stay in order, and at least a tone apart.

## Limits

- It is stereo.
- An effect that turns the phase, or is mixed with its own dry sound, can change the level near a split when the bands come back together.
- Tested on macOS. It should build on Windows, but hasn't been tried there.

## For developers

`tests/tools/build.sh BandSplitter` builds it and runs the tests. `Core/Bands.h` does the splitting, and needs neither JUCE nor REAPER. Bands come out on channels 1 to 8, in pairs. Channels 9 to 12 carry the levels as (gain + 1) / 16, which Band Joiner applies.
