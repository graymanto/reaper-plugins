# Rack Manager design

**Status:** the design and timing tests are done, and Rack Manager will be a single VST3. The plugin itself hasn't been started.

Rack Manager is the REAPER equivalent of an Ableton Rack or a Bitwig container. It sits in a REAPER 7 FX container and gives you macros for the effects inside, plus a step sequencer that switches those effects on and off in the style of Infiltrator 2. Turning effects on and off in REAPER is fiddly, and the sequencer is the main reason for building this first.

Items marked **agreed** were chosen on 12 December 2026. The rest are proposals that can still change.

## Scope

| Feature | Version | Status |
| --- | --- | --- |
| FX on/off step sequencer | 1 | Agreed |
| Macros with per-target range and curve | 1 | Agreed |
| "Build rack" button | 1 | Proposed |
| Chain selector for parallel chains | 2 | Agreed as a later step |
| Rack presets that keep their mappings | Not assigned | On the roadmap |

## Interface

- **Agreed:** the interface is a compiled plugin that looks as polished as CurveShaper.
- **Decided by the timing test:** one JUCE VST3 handles both the timing and the interface. It shares CurveShaper's editor style and code. A CLAP build could be added later with `clap-juce-extensions`.

## FX sequencer

Proposed details:

- One row per effect in the container, with up to 32 steps.
- Tempo-synced rate.
- A separate length for each row, so rows can loop against each other.
- A switching mode for each row, as in ModHub's FX Grid:
  - **Hard bypass** drives the effect's `:bypass` parameter.
  - **Wet fade** drives `:wet` over a set number of milliseconds. It avoids clicks and lets a reverb tail ring on.
- Several patterns, switchable from automation or MIDI, like ModHub scenes.

## Macros

- **Agreed:** each macro drives many parameters, and each target has its own range and curve.
- **Proposed:** 8 macros in version 1. The roadmap allows for 8 to 16.

REAPER's links offer a scale and offset but no curve. A target with a curve therefore needs its own read-only output parameter, carrying the value after the curve is applied. How many outputs to provide is still open.

## Build rack

The button creates the container, puts Rack Manager first inside it and creates the links. This avoids a separate setup script.

Effects inside a container use REAPER 7's container addresses. A link between two effects in the same container uses the source's index **inside the container**. The timing test confirmed this.

## Chain selector

Version 2. It switches or crossfades parallel chains by key, velocity or a selector value, by driving each chain's Wet parameter.

## Timing test

[RackProbe](../compiled/RackManager/Probe/README.md) checks whether a VST3 output parameter can drive REAPER's native parameter links well enough for a sequencer. It ran on 27 December 2026 in REAPER 7.86 on Apple silicon: 8 bars at 120 BPM and 48 kHz, switching every 1/16 note. The switch positions fell on 512-sample block boundaries.

Offsets from the grid, in samples (512 samples is 10.7 ms), with whether REAPER recorded the output as automation in Touch, Latch or Write mode:

| Track | Offline min / mean / max | Real-time min / mean / max | Recorded? |
| --- | --- | --- | --- |
| A: VST3, audio thread | +1 / +248 / +496 | 0 / +248 / +496 | **Yes** |
| B: VST3, one block early | -512 / -262 / +1 | -512 / -262 / 0 | **Yes** |
| C: VST3, 60 Hz timer | Almost no switching | -224 / +1077 / +2864 | **Yes** |
| D: JSFX baseline | 0 / +248 / +496 | 0 / +248 / +496 | No |
| E: as A, in a container | +1 / +248 / +496 | 0 / +248 / +496 | **Yes** |
| F: VST3, output not automatable | +1 / +248 / +496 | 0 / +248 / +496 | No |
| G: VST3, output read-only | +1 / +248 / +496 | 0 / +248 / +496 | No |
| H: as F, in a container | +1 / +248 / +496 | 0 / +248 / +496 | No |
| I: as G, in a container | +1 / +248 / +496 | 0 / +248 / +496 | No |

What this shows:

- **Audio-thread timing works.** A VST3 matches the JSFX baseline to within a sample, offline and in real time.
- **No lookahead is needed.** The change takes effect in the same block. Lookahead only makes switches early.
- **Containers work**, with the same timing.
- **Links survive a save and reopen.** The offline render from the reopened project gave the same offsets.
- **An ordinary output gets recorded as automation.** Outputs marked not automatable or read-only do not, and REAPER still links to them.
- **A 60 Hz timer is unusable for this.** It ran up to 60 ms late in real time and barely switched in a full-speed offline render.

One exception: in one of three real-time renders that included track H, a single switch landed one block late. It didn't happen again in the next two renders, and its cause is unknown.

Not tested: other buffer sizes, seeking and looping, Windows and Linux.

## Decision: a single VST3

Rack Manager must not write its own switching into the project, because the recorded envelope would compete with the sequencer. The tests show that a VST3 can avoid this, so no separate JSFX engine is needed.

- Change the switch and macro outputs on the audio thread, never from a timer.
- Expose those outputs as **read-only** parameters. In JUCE, give them the `outputMeter` category. Not-automatable outputs also passed, but read-only describes what these are: values the plugin sends out.
- Keep the macro knobs and pattern selector automatable, so they can be recorded and drawn as normal.

## Next steps

1. Build the sequencer.
2. Add the macros.
3. Add the "Build rack" button.
