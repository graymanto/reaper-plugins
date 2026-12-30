# DynEQ v2.0

A VST3 equaliser for REAPER whose bands can move with sound. A band can turn a range down only when it gets loud, or make a dip in the guitars only while the singer sings. It has eight bands, a live spectrum, and it can listen to up to four other tracks.

It replaces the older [DynEQ JSFX](../../docs/DynEQ.md) and its scripts. The two can be used side by side. Projects made with the old one keep it, and its settings don't carry over.

## Install

Copy `DynEQ.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

## Start here

1. Double-click the graph to add a band. Near the left or right edge you get a cut.
2. Drag its circle for frequency and gain. Scroll for its width.
3. Play, and pull the small ring up or down. That is how far sound moves the band. The first time, the threshold is set to suit what is playing.

## The graph

- The shaded shape is the sound before the EQ, and the thin line on it is the sound after. If the selected band hears another track, that track is shown in amber.
- The bright line is what the EQ does right now. The thin line is where it rests, and the dashed one is as far as the selected band can go.
- A white dot shows where each moving band is. An amber dot on a circle means the band hears another track.
- Double-click a circle to switch the band off and on. Right-click for its type, a copy and more. **Delete** removes it.
- Hold **Shift** for fine control. Click **±12 dB** to change the scale. That doesn't change the sound.

## The selected band

Bells and shelves have a frequency, gain and Q. Cuts have a slope of 12, 24 or 48 dB per octave, and don't move with sound.

| Setting | What it does |
| --- | --- |
| Hears | This track, or another one |
| Its range / Everything | Whether only the band's own frequencies move it, or all of the sound |
| Listen | Plays only what the band hears, to find the right spot. Never in a render, and it stops when you close the window |
| The meter | How loud that is. Drag the line to set the threshold |
| Fit | Sets the threshold 8 dB below the loudest it heard lately |
| Louder / Quieter | Whether it moves above the threshold or below it |
| Range | The most it moves. Below 0 turns down |
| Ratio | How strongly it moves past the threshold |
| Attack, Release | How fast it moves, and how long it takes to go back for a fall of 20 dB |

The threshold is soft: a band starts to move gently 3 dB before it.

## Hearing another track

Choose a track under **Hears** and the send is made for you, on spare channels that don't reach the parent track. Every band can hear a different one, up to four in all. When no band needs a track any more, its send is removed, unless you made it yourself or another effect uses it. This works inside containers too.

Tracks that already hear this one can't be chosen, because the sound would go round in a circle. For sends you made by hand, choose *A sidechain input*.

For example, for a kick that ducks the bass: put DynEQ on the bass, add a band at 60 Hz, let it hear the kick, and pull the ring down.

## Make room

For two tracks that get in each other's way, such as guitars and a vocal:

1. Put DynEQ on the one that should give way, and choose the other one under **Make room**.
2. Play a part where both sound. It collects about seven seconds of that.
3. It adds up to three bands where both are strong. They dip 4 or 5 dB, only while the other track sounds there.

They are ordinary bands, so adjust them as you like. Undo removes them.

## Look-ahead

With **Look-ahead** at 2, 5 or 10 ms, bands react just before the sound arrives, so they catch the start of a hit. It delays the track by that much. REAPER makes up for it on playback, but leave it off while you record through the plugin.

## Groups

Bands in the same group share their frequency and Q, on any track of the project. One that joins a group takes over what the others have. After that, moving any of them moves them all. For example, cut the guitars and lift the vocal at the same spot.

## Good to know

- Everything can be automated or mapped, for example from [ModHub](../ModHub/README.md).
- It works in stereo, and both sides move together. More channels of the track pass it by.
- **On** fades the whole EQ out, and keeps the latency, so nothing jumps.

## Building

```sh
cmake -S compiled/DynEQ -B compiled/DynEQ/build -DCMAKE_BUILD_TYPE=Release
cmake --build compiled/DynEQ/build --parallel
ctest --test-dir compiled/DynEQ/build
```

JUCE 8.0.8 is downloaded unless `-DJUCE_DIR=/path/to/JUCE` is given. `-DDYNEQ_BUILD_SMOKE=ON` adds a test that runs the plugin and its window. The tests in `Tests/CoreTests.cpp` need neither JUCE nor REAPER.
