# CurveShaper — v0.1.0

CurveShaper is a VST3 effect for drawing and playing back a single modulation curve in REAPER. In **Parameter only** mode it passes audio through and sends the curve to the mapped FX parameter. In **Volume shaping** mode it also applies the curve to the track's audio as gain.

## Install

1. Obtain a `CurveShaper.vst3` bundle for your operating system and CPU, or [build it from source](#build-from-source).
2. Copy the entire bundle into a folder that REAPER scans for VST3 effects.

   | Platform | Typical VST3 folder |
   | --- | --- |
   | macOS | `~/Library/Audio/Plug-Ins/VST3/` |
   | Windows | `C:\Program Files\Common Files\VST3\` |
   | Linux | `~/.vst3/` |

3. In REAPER, open **Preferences → Plug-ins → VST**. Add the folder to the scan paths if needed, then rescan.
4. In a track's FX window, choose **Add** and search for **CurveShaper**. Load it directly in REAPER for the built-in mapping controls. They use the REAPER 7 last-touched API.

## Build from source

Run these commands from `compiled/CurveShaper`.

Requires CMake 3.22+, C++20 compiler, git. The build fetches JUCE 8.0.8 automatically, or pass -DJUCE_DIR=/path/to/JUCE. JUCE has its own licensing terms; review them before publishing or distributing your own compiled plugin.

macOS (Xcode command-line tools and CMake)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

Debian / Ubuntu
```sh
sudo apt-get install build-essential cmake ninja-build git libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxext-dev libxinerama-dev libxrandr-dev libxcursor-dev libxcomposite-dev libgl1-mesa-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

Windows (Visual Studio 2022 with Desktop development with C++, CMake and git)
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure
```

The build produces `build/CurveShaper_artefacts/Release/VST3/CurveShaper.vst3`.

Core-only tests (no JUCE or system GUI dependencies):
```sh
cmake -S . -B build-core -DCS_BUILD_PLUGIN=OFF
cmake --build build-core
ctest --test-dir build-core --output-on-failure
# or directly:
g++ -std=c++20 -O2 -pthread Tests/CoreTests.cpp -o /tmp/curve-tests
/tmp/curve-tests
```

## Quick start

For parameter modulation, insert CurveShaper, keep **Parameter only**, select **Shapes → Sine** and press play. Open the target FX and move the knob you want to modulate. In CurveShaper choose **Target → Map last-touched parameter**. See [Map directly in REAPER](#map-directly-in-reaper) for Learn, cross-track mapping and range capture.

For volume shaping, try this setup.

1. Insert CurveShaper on a track. It defaults to a flat unity curve and parameter-only output, so the audio is unchanged.
2. Set Output mode to **Volume shaping**. Select **Ducking** under Shapes.
3. Start playback. With tempo sync and 4 beats selected, the curve repeats every four quarter-note beats.
4. Double-click anywhere on the graph to create a point. Drag a point vertically or horizontally. Drag near the curve between two points to bend the segment. Right-click a point to choose the outgoing interpolation; right-click a segment for its shape. Delete a selected interior point with Delete. Endpoints always remain at x=0 and x=1.
5. Enable Pencil to draw across grid divisions. With snap disabled it samples at 64 horizontal divisions, inserting or editing control points (not a destructive erase brush). Alt temporarily disables horizontal snapping; Shift-drag provides finer movement. Undo and Redo operate on completed gestures. Shapes are in-memory built-in presets, not an on-disk preset library yet.
6. Change length, trigger mode or depth. Offset adjusts the output range; Phase shifts the curve; Smooth applies a one-pole output filter (time constant in milliseconds, zero = no smoothing).
7. For MIDI: choose MIDI note or MIDI CC, set rate in Hz (1 Hz = 1 second per cycle), and send MIDI to the track. Any MIDI channel is accepted, any note-on with nonzero velocity retriggers, or the selected CC with nonzero value retriggers. One-shot holds its endpoint. Before a trigger, the output tends to unity. MIDI pass-through/routing behavior is host-dependent.
8. For sidechain: use a track with four channels, route source track audio to channels 3/4, enable the plugin's auxiliary input and map the pins to channels 3/4. Select Sidechain; threshold is linear peak amplitude (0..1), with 50% hysteresis. The detector is a basic threshold crossing, not a sophisticated transient detector. Main audio is unaffected in Parameter only mode.

**Timing:** the sync length is specified in quarter-note beats. Four beats equals a bar only in 4/4. Phase is anchored to project PPQ zero, so seeking and loop positions derive from the timeline. For transport sync without PPQ data or while stopped, output returns to unity. The playback engine estimates PPQ within a block using the reported BPM. Triggered/free modes use elapsed samples, not tempo-synced duration yet.

**Range:** raw curve c is 0..1. Depth d is 0..1, offset o is -1..1. Output = clamp(1-d+d*c+o, 0, 1), followed by smoothing. Thus 100% depth / 0% offset maps directly to c; 0% depth yields unity at zero offset. For 20–80% range, depth 60%, offset -20%. Destination parameter interpretation is up to the target plugin.

## Curve editing and waveform

- Choose **Shapes → Sine** for one smooth cycle from minimum to maximum and back. In Loop playback, the selected sync length or free-running rate sets the cycle duration. Use Phase to change where the cycle starts.

- Choose **Bézier** from a segment's context menu. Select the segment or its left point to show both handles, then drag the handles to shape it.
- Command-click on macOS, or Ctrl-click on Windows/Linux, to add or remove points from the selection. Drag a selected point to move the group. Delete removes selected interior points.
- Scroll over the graph to zoom around the pointer. Shift-scroll pans the zoomed view.
- Choose **Line**, then drag across the part of the curve to replace with a straight segment. It uses the grid when Snap is on and supports Undo.
- Enable **Waveform** and play audio through CurveShaper. The overlay shows the main input peak envelope before gain shaping, aligned to the active curve's phase. It fills in as audio passes through each part of the cycle.

## Map directly in REAPER

In a locally hosted VST3 instance, click **Learn**, then move a target FX parameter within 15 seconds. For a quicker workflow, touch the destination first and choose **Target → Map last-touched parameter**. The target can be on the same track or another track in the current project. **Target → Clear target** removes the mapping.

To set the modulation range, open the target menu and choose **Set target range**. This pauses the mapping so you can turn the destination knob. Set the knob where you want it at 0% curve output and choose **Capture range → Capture at 0%**. Repeat for **Capture at 100%**, then choose **Apply range and resume**. Capturing the higher value first reverses the mapping. The range is saved with the target.

Each instance stores one target in its project state. The built-in mapping applies normalized values at control rate during real-time processing. It supports top-level track FX and skips parameters with an existing FX envelope or active parameter modulation. It requires the REAPER VST3 host extension and the REAPER 7 last-touched API.

## Native REAPER parameter linking — proof of concept

The important unresolved host interaction is whether REAPER treats changes emitted by a VST3 output parameter as a dependable modulation source. This release does not pretend that native linking provides sample-accurate arbitrary plugin modulation.

### Manual route (recommended initial test)

1. Create a new test project and insert CurveShaper before ReaEQ or another plugin on the same track. Use a noncritical target, e.g. ReaEQ cutoff at moderate listening level.
2. CurveShaper: choose Parameter only, choose Ramp up, set 4 beats, set Smooth 0. Turn automation writing off (read/trim-read mode); the experimental output is host-notified.
3. In the target plugin, touch the parameter. Open REAPER's Param > Parameter modulation/MIDI link. Enable parameter link, choose CurveShaper > Modulation Output. Set baseline/scale/offset appropriately for full travel.
4. Start playback. Verify both the source parameter (using REAPER's generic FX UI if needed) and the destination move. Stop, seek, resume, save/reopen, and test two instances.
5. If destination does not move, bypass CurveShaper in REAPER and repeat using the JSFX Link Probe below. This isolates whether the failure is native parameter linking itself or VST3 host notifications.

### Optional setup action

Copy `Reaper/Link last touched parameter.lua` to your REAPER Scripts directory and load it from the Action List (New action > Load ReaScript). Touch a target parameter, then run the action. It enumerates upstream CurveShaper instances on the same ordinary top-level track FX chain, asks which source to use if multiple, refuses to overwrite active modulation, confirms the change and sets the native link. The native host owns the link and persistence. Existing LFO/ACS/link settings are deliberately not overwritten. The action does not support take FX, input FX, containers, or cross-track targets in v0.1.

To remove any native link use the destination's Parameter modulation dialog, or Undo after creating it. There is no persistent background script.

### Native JSFX diagnostic

Copy `Reaper/CurveShaper_LinkProbe.jsfx` into REAPER's Effects directory. Insert it before the target. In its manual mode move Manual value; in transport mode it generates a one-bar ramp. Link the probe's Modulation Output as above. It is intentionally just a diagnostic, not an alternative curve editor.

Compare the following:
- Source value visible in generic FX UI.
- Destination value visible and audible.
- Behavior with no editor open.
- Behavior at buffer sizes 64, 256 and 1024, during normal playback, seeking, and save/reopen.
- Native JSFX and VST3 paths. Optionally observe native automation in a temporary project; do not write automation on existing work.

The VST3 output changes are message-thread control-rate only; not suitable for fast modulation, deterministic offline rendering or exact per-sample automation. Native volume shaping and internal trigger engine are independent of that experimental path. The built-in mapping uses the REAPER VST3 host extension on the message thread.

## Source organization

| Path | Responsibility |
|---|---|
| Core/Curve.h | Fixed points, segment evaluation, validation, non-blocking audio-side exchange |
| Core/Engine.h | Phase, retrigger, playback, normalization and smoothing |
| Source/Processor.* | JUCE parameters, playhead, MIDI/sidechain, DSP, persistence and host output |
| Source/Editor.* | Curve rendering and interaction, controls, local undo history |
| Source/ReaperMapping.* | REAPER host extension, target lookup, control-rate mapping and range capture |
| Reaper/ | Diagnostic JSFX and one-shot native parameter link action |
| Tests/ | Headless C++ checks for curve invariants, playback, trigger and smoothing |

The audio callback reads cached atomic control values and uses its most recent valid fixed-size curve snapshot. The writer uses an atomic flag to protect snapshot publication; audio tries once per block and never waits. No direct REAPER API calls, heap allocation or host parameter notifications are performed by the curve engine. Host parameter publishing uses a JUCE timer separate from DSP. The GUI and DSP use the same evaluator so the drawn curve and processed shape agree, except for depth/offset/smoothing applied after evaluation.

## Verification and limitations

Run `ctest --test-dir build --output-on-failure` for the core checks. The optional smoke test covers DSP, the host output parameter, waveform capture, curve and target state restoration, and editor creation. Configure and run it from `compiled/CurveShaper`.

```sh
cmake -S . -B build -DCS_BUILD_SMOKE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
./build/curve_processor_smoke
```

The macOS VST3 build and smoke test passed. The smoke test runs outside REAPER and does not exercise live Learn, cross-track mapping or range capture. Built-in target modulation runs at control rate during real-time processing. Use **Volume shaping** for audio-rate gain changes.

## References

- JUCE source: https://github.com/juce-framework/JUCE/tree/8.0.8
- JUCE host timing and AudioProcessor APIs: https://docs.juce.com/master/classjuce_1_1AudioPlayHead_1_1PositionInfo.html
- REAPER ReaScript API (TrackFX_SetNamedConfigParm, GetTouchedOrFocusedFX): https://www.reaper.fm/sdk/reascript/reascripthelp.html
- JSFX slider functions: https://www.reaper.fm/sdk/js/advfunc.php
