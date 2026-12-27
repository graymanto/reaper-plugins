# RackProbe: timing test for Rack Manager

Rack Manager's step sequencer switches effects on and off through REAPER parameter links to each effect's `:bypass` or `:wet` parameter. ModHub already does this from JSFX sliders. Rack Manager should be a JUCE VST3 so it can look like CurveShaper, but nobody has confirmed that a VST3's output parameter drives REAPER links reliably. RackProbe was built to answer that first.

**Result:** it works, provided the outputs are marked read-only or not automatable. See the [design and test results](../../../docs/RackManager.md#timing-test).

The test answers four questions:

1. Do links follow a VST3 parameter changed on the audio thread, and how far off the grid do the switches land compared with the JSFX baseline?
2. Is there a one-block delay that a lookahead removes?
3. Does REAPER record those changes as automation when the track is in Latch or Write mode? (It must not.)
4. Do links between two FX inside a REAPER 7 container work the same way?

## What is here

| File | Purpose |
| --- | --- |
| `Source/RackProbe.cpp` | VST3 that emits a tempo-synced on/off gate through **Gate Out** (parameter 0) and, by default, replaces its input with a quiet 1 kHz tone. **Active output** selects which gate output moves: ordinary, not automatable or read-only. **Emit mode** selects audio thread, audio thread with one-block lookahead, or a 60 Hz message-thread timer (the CurveShaper path) |
| `Reaper/RackProbe_Gate.jsfx` | JSFX baseline with the same gate and tone, set the way ModHub sets its switch outputs |
| `Reaper/RackProbe_Mute.jsfx` | Silences audio while enabled. Its bypass is linked to Gate Out, so the tone is heard on even steps |
| `Reaper/RackProbe_Setup.lua` | Builds the nine test tracks and their links in an empty project |
| `Reaper/RackProbe_Check.jsfx` | Goes after RackProbe Mute and counts audio blocks that don't match the expected gate during live playback |
| `analyze_render.py` | Measures every on/off edge in the rendered stems against the grid |

## Build

From `compiled/RackManager/Probe`, reusing CurveShaper's JUCE checkout:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR=$PWD/../../CurveShaper/build/_deps/juce-src
cmake --build build --parallel 4
```

Leave out `-DJUCE_DIR` to download JUCE 8.0.8. The bundle is `build/RackProbe_artefacts/Release/VST3/RackProbe.vst3`.

## Install (macOS)

```sh
cp -R build/RackProbe_artefacts/Release/VST3/RackProbe.vst3 ~/Library/Audio/Plug-Ins/VST3/
mkdir -p ~/Library/Application\ Support/REAPER/Effects/RackProbe ~/Library/Application\ Support/REAPER/Scripts/RackProbe
cp Reaper/*.jsfx ~/Library/Application\ Support/REAPER/Effects/RackProbe/
cp Reaper/RackProbe_Setup.lua ~/Library/Application\ Support/REAPER/Scripts/RackProbe/
```

In REAPER, rescan VST plug-ins (**Preferences → Plug-ins → VST → Re-scan**) and press F5 in the FX browser. Then load `RackProbe_Setup.lua` with **Actions → Show action list → New action → Load ReaScript**.

## Run the test

Turn your monitoring level down first. Each track plays a -18 dBFS tone.

1. **Build.** Open a new, empty project and run **RackProbe_Setup**. The console should list nine tracks, A to I, each "linked". Copy that text for the results.
2. **Listen.** Press play and solo each track in turn. You should hear a steady 1/16 pulse on every track. Note any track that is silent, constantly on, or stutters irregularly.
3. **Check the container link.** On track E, open the container, then open the Mute FX's bypass **Parameter modulation** window. The link source should be RackProbe / Gate Out. If it's wrong, set it there by hand and say so in the results.
4. **Render.** Choose **File → Render** with these settings:
   - Source: **Selected tracks (stems)**, with all nine tracks selected
   - Bounds: **Time selection** (the script set 8 bars)
   - Format: WAV, 24-bit PCM, with no tail
   - Render speed: **Full-speed offline**
   - Output: a folder such as `~/Desktop/rackprobe/offline`
5. **Render again in real time.** Repeat step 4 with **Online render (1x)** into `~/Desktop/rackprobe/online`. This shows live block-size behaviour.
6. **Analyse:**

   ```sh
   python3 analyze_render.py --bpm 120 --step 0.25 ~/Desktop/rackprobe/*/*.wav
   ```

7. **Check automation recording.** Set track A's automation mode to **Latch** and play two bars. Stop and open the track's envelope list. Is there a **Gate Out** envelope, or any new points? Repeat on tracks C (message thread), D (JSFX), F (not automatable) and G (read-only). Afterwards, set the tracks back to **Trim/Read** and undo any recorded points.
8. **Save and reopen.** Save the project, reopen it and play. Confirm the pulses still sound.

## Results to report

- The setup console text and anything odd from steps 2, 3 and 8.
- The full output of `analyze_render.py` for both renders.
- For tracks A, C, D, F and G, whether Latch mode recorded automation.
- Your audio device buffer size (**Preferences → Audio → Device**).

## How the results decide the design

- **A or B within one block of D, and no automation recorded:** Rack Manager is a single VST3. A constant offset of one block means B's lookahead goes into the sequencer.
- **A fails, or records automation, but C works:** VST3 output changes are only usable at control rate. Rack Manager uses a small JSFX timing engine with the VST3 as its interface.
- **E fails while A works:** links inside containers need different addressing. That changes the build-rack code, not the overall design.
