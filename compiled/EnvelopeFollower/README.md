# Envelope Follower v0.1

A VST3 for REAPER that moves controls with sound. It follows how loud a track is, shows you the envelope it finds, and uses it to turn up to 16 parameters of the effects beside it. For example, a pad can get darker on every kick drum, or a delay can come up only when the singing stops.

## Install

Copy `Envelope Follower.vst3` to `~/Library/Audio/Plug-Ins/VST3` on macOS, or to a VST path set in REAPER, then rescan or restart REAPER. To build it, see below.

## Start here

1. Add it to the track whose effects you want to move, **before** those effects.
2. Under **Listening to**, keep *This track* or choose another one. The send is made for you.
3. Turn on **Learn** and move a control in an effect, or choose from **+ Map parameters**.
4. Play, and click **Fit**.

Sound passes through unchanged. You hear only what the other effects do.

## The picture

The last six seconds, newest on the right. Grey is the sound, green is the envelope.

- At the lower line and below, the output is 0%. At the upper line and above, it's 100%. Drag either one, or double-click to reset it.
- **Fit** sets both lines to suit what you just heard.
- The bar on the right is what comes out.

## Shaping the envelope

- **Peak** follows every hit. Click it for **RMS**, which follows loudness and moves more smoothly.
- **Attack** is how fast the envelope rises. **Hold** is how long it waits before falling. **Release** is how long it takes to fall by 20 dB.
- **Low cut** and **High cut** limit what it listens to. Turn High cut down to follow only the kick in a drum loop. They don't change the sound of the track.

All of these can be automated. **On** switches the whole thing off, and the parameters go back to where they are when it's quiet.

## What it moves

Each parameter has its own range and curve.

- The hollow circle is the value when it's quiet, and the solid one the value when it's loud. Put the solid one on the left to turn something down.
- Drag the small graph up or down to bend the curve. Double-click for a straight line.
- Double-click the name to open the effect. The dots have the rest, such as *Swap ends* and *Remove*.

A new parameter rests where it was, and sound moves it a quarter of the way up. Anything that could make the track louder, such as gain, wet or feedback, starts by going **down** instead. Turn it round if you want it louder.

A parameter that already has an envelope or other modulation is left alone, and marked *Already automated*. Remove that first, then choose *Connect again* from the dots.

## Listening to another track

Choosing a track makes a send from it to a spare pair of channels, connects those to the plugin, and stops them from reaching the parent track. This works inside containers too. Going back to *This track* removes the send again, unless you made it yourself or something else uses it.

Tracks that already hear this one can't be chosen, because the sound would go round in a circle.

It can only move effects in its own chain: the same track, or the same container. To move something on another track, add an Envelope Follower there and let it listen to this one.

## Good to know

- Put it before the effects it moves. After them, it's late by one audio block.
- Parameters move once per audio block, so very fast changes come in small steps. Renders follow the envelope too.
- **Delete the mappings before you delete the plugin.** Otherwise the parameters stay wherever they were at that moment. Bypassing is fine: they return to the quiet value.
- The links are REAPER's own parameter modulation, so they show in the [Modulation Inspector](../../docs/ModulationInspector.md). Remove them here, which also puts the parameter back.
- A copied track keeps its links and its send.

## Building

```sh
cmake -S compiled/EnvelopeFollower -B compiled/EnvelopeFollower/build -DCMAKE_BUILD_TYPE=Release
cmake --build compiled/EnvelopeFollower/build --parallel
ctest --test-dir compiled/EnvelopeFollower/build
```

JUCE 8.0.8 is downloaded unless `-DJUCE_DIR=/path/to/JUCE` is given. `-DENVELOPE_BUILD_SMOKE=ON` adds a test that runs the plugin and its window. The tests in `Tests/CoreTests.cpp` need neither JUCE nor REAPER.

The REAPER side is in [`compiled/Shared/`](../Shared/README.md), with the other plugins' shared code.
