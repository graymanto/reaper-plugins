# Development guide

How the suite is put together, and what we learned the hard way. Add to it when REAPER surprises you. Facts were measured on REAPER 7.86 for Apple silicon, unless noted.

## Where things are

| Path | What's there |
| --- | --- |
| `compiled/<Name>/Core` | The logic: plain C++ headers, without JUCE or REAPER |
| `compiled/<Name>/Source` | The plugin and its editor |
| `compiled/<Name>/Tests` | `CoreTests.cpp` for the logic, and a smoke test that loads the plugin, drives the editor and saves pictures of it |
| `compiled/Shared` | The look, controls and everything that talks to REAPER. See [its guide](../compiled/Shared/README.md) |
| `Scripts/Grayman/X.lua` | A window |
| `Scripts/Grayman/X_lib.lua` | Its logic, without a window, so it can be tested |
| `Scripts/Grayman/Suite_ui.lua` | The look shared by the windows |
| `Scripts/Grayman/Toggle_lib.lua` | Makes an action open and close its window. `Suite_ui.lua` uses it |
| `tests/tools/menu.txt` | What is in the User menu and on the User toolbars |
| `tests/X_test.lua` | Tests for the logic |
| `tests/tools` | Tools for building, installing and testing in REAPER |

`DynEQ.jsfx`, `ModHub_Hub.jsfx` and their managers are the old versions, kept for projects that use them.

Good models to start from: **Envelope Follower** for a plugin that moves parameters, **Note FX** for MIDI, **Chord Pads** for one that writes MIDI, and **Envelope Editor** or **Chords and Scales** for a window.

## The look

The colours come from our CurveSuite Dark REAPER theme. `compiled/Shared/Theme.h` and `Suite_ui.lua` both hold them, so change them together.

- Text is Funnel Sans, with SemiBold for bold. Both fall back to another font where it isn't installed.
- Teal is for what is active or chosen, and only that. Amber is for warnings and solo, red for errors, orange for mute. Muted greys carry the rest.
- A header with a small icon, the name in capitals and one line of status. Panels with rounded corners and thin borders.
- Draw controls with the shared helpers. If a new kind is useful twice, add it there.
- Look at pictures, not only at code. Most layout faults were found that way: cut-off labels, a name with no room, overlapping tags, an empty bar row.

## Testing

`tests/tools` is for macOS. It works from any folder, and keeps its files in `$TMPDIR/grayman-tests`.

- `test.sh` runs each Lua test by itself where it can, then in REAPER in a project tab of its own, which it closes.
- `run.sh` runs any Lua in REAPER. Use it to probe how REAPER behaves. Without `--tab`, it acts on the project that is open.
- `window.sh` opens a test copy of a ReaImGui window and clicks, drags and types in it. The list of what it can do is at the top of `window.lua`. The window uses the same saved settings as the real one, so put back what you change.
- `build.sh` also leaves the smoke test's pictures in `compiled/<Name>/build`. Float comparison, sign and shadow warnings in `Curve.h`, `RangeList.cpp` and a few tests are old and harmless. New ones aren't welcome.

What to know:

- **ReaImGui reads the real mouse**, so clicks sent to a window in the background never arrive. That is why `window.sh` exists. JUCE windows do take background clicks, but some get lost or arrive twice. Press buttons by their accessibility element where you can. Menus open as separate windows called "menu". Test drags in the smoke test, with synthetic `MouseEvent`s.
- **A covered window isn't repainted**, so a picture of it can be old. `shot()` renames the window, which forces a new one.
- **An open dialog blocks every later script.** If nothing answers, look for "ReaScript Error" or "Render Warning". Delete old render files before rendering.
- **A plain script adds the undo step "ReaScript: Run"** to the open project, unless it calls `defer`. `run.sh` does.
- **The same script file run twice is the same action**, so the second run closes a window that the first one opened. The tools give each script a name of its own.
- **To hear what a player plays**, render its track and look for the lowest strong pitch in each beat. That checks the whole chain.
- **REAPER measures loudness without a file**: `GetSetProjectInfo_String(p, "RENDER_STATS", "42439", false)` renders the selected tracks over the time selection as a trial, and returns LUFS and peaks for each. 15 seconds of three instruments take under 2 seconds, and it adds no undo step. `Bands_lib.lua` balances levels with it.
- **Which notes an instrument can play** can be measured the same way, one note at a time, in under 0.1 seconds each. MODO BASS 2 is silent below note 40, while a real bass's low E is 28. `N.fit` in `Bands_lib.lua` finds the octave.
- Instruments rarely tell REAPER the names of their notes: `GetTrackMIDINoteNameEx` gave nothing for MODO DRUM.
- **A script can play a note inside an effects chain** through a JSFX that reads `gmem`, as `Note_Map.jsfx` does. With "close audio device when inactive" no effect runs while another app is in front, so a test needs `Audio_Init()` first.
- `window.sh` counts from below the title bar, and pictures from the top of it: take 22 off a picture's y. It opens only scripts under `Scripts/Grayman`, by relative path.
- **If REAPER freezes**, run `sample REAPER 3 -file out.txt` in a terminal before quitting it. macOS also keeps reports of heavy use in `/Library/Logs/DiagnosticReports`. Both show the function it is stuck in.
- **Start the audio** before judging anything that follows the song. Links on an idle track may not move until playback has run once.
- **Don't measure timing from a script.** REAPER processes effects ahead of what you hear. Render, or measure in a JSFX.
- **What a MIDI plugin puts out:** action 40436 applies the track's effects as a new take, and shows each note.
- Don't keep track pointers after an undo. Get them again.
- Stop SWS previews before closing their project tab. REAPER crashed once after a broken test left one playing.
- Your local `lua` may be newer than REAPER's 5.4. In 5.5, loop variables are constant.
- `compiled/CurveShaper/build` holds the JUCE checkout that every build uses. Don't delete it.

`gmem` is one shared memory at a time. `Chain_lib.lua` attaches its own, so attach yours after loading it.

## Undo in REAPER

Most of the hard faults were here. Test undo and redo of every action, on a track and in a container, stopped and playing, and check that the redo steps are still there.

- REAPER reads a VST3's state for undo only after the plugin calls `updateHostDisplay` with `withNonParameterStateChanged(true)`. Do it inside the undo block. `ReaperLink` has this as `tellHost`.
- On a track, undo restores a plugin's state and its parameter links. **Inside a container it restores only the state.** The plugin has to notice, and repair its links.
- Writing any parameter after an undo adds the step "Edit FX parameter" and throws away the redo steps, **even if the value is the same**. An undo block doesn't prevent it. Let the link that is still active carry the parameter to where it should be, then release it, as `LinkSet.h` does. Otherwise compare first, and write only when it differs.
- Loading a state quietly, with `setValue`, doesn't tell JUCE's parameter attachments. Call `sendInitialUpdate()` on them from the editor's timer, or switches show the wrong position after an undo.
- Project ext state isn't part of undo, but `P_EXT` on a track or item is. The Song Library keeps what it loaded on the Chords track. Groove Pool keeps its own history of shared edits for that reason.
- Adding an effect and opening its window should be one step.
- Moving a parameter on **another** track always adds a step about half a second after it stops. We found no way round it.

## Moving other effects' parameters

A plugin has read-only output parameters (the `outputMeter` category), and REAPER's own parameter links connect them to the targets. REAPER saves the links, renders them offline, never records them as automation, and keeps them through reordering and copying. `ReaperChain`, `ReaperLink` and `LinkSet` do all this.

- Links reach only effects in the same chain, or the same container. `plink.effect` is the index within it.
- A plugin placed after its target moves it one block late.
- `mod.baseline` is in the parameter's own units, but the link's value is added in 0 to 1. So use the parameter's minimum as the baseline and a scale of 1, and work out ranges and curves yourself.
- If a parameter is moved while its modulation is switched off, REAPER forgets the modulation. Modulation Inspector keeps a copy.
- A wet link's baseline can change when an effect moves into a container during playback. Restore your own.
- Parameters don't follow while REAPER is paused.
- An instance finds itself through a unique tag, shown as the text of its "Instance" parameter.
- Inside a container, `getReaperParent(1)` gives no track. Search the open projects for the tag.
- Start loud parameters by going down. A first mapping once swept a volume to +150 dB.

## Containers, pins and sidechains

- A new container has two channels. Set `container_nch`, `_in` and `_out` to match the track.
- A container can have more channels inside than outside. Multiband uses 16 inside and 2 outside. Each band is a container with pins on its own pair, and they run in turn. REAPER delays the channels that pass an effect by, so bands with different latency stay lined up.
- Extra channels can also carry numbers. The Band Splitter sends each band's level to the joiner that way, so it stays right in renders, copies and saved chains, without links between plugins.
- An unused channel isn't exactly silent in a JSFX: REAPER adds a trace against denormals. `spl8 > 0` was true, so compare with something larger.
- `TrackFX_GetParam` gives a JUCE choice from 0 to 1, not its number. Use the normalised value times the number of steps.
- Chains in parallel add up. A Wet of 0 is silent, and so is a bypassed chain.
- Keep a plugin's main input stereo only. Otherwise REAPER widens it with the track, and the sidechain moves to other pins.
- Remove a send only if the plugin made it, and nothing else uses it.
- ReaComp and ReaGate choose their detector with the parameter "SignIn": 2/1084.4 is the sidechain.

## MIDI and the song

- The song's chords and scales are empty items on two tracks, marked with `P_EXT:GraymanSong`. The first line of an item's text is the name. Where there's no scale, the project's key counts: ext state `GraymanProjectKey`, `key`, as "root mask". Start MIDI plugins from `ProjectSong`, and scripts from `Song_lib.lua`.
- Ext state names come back in capitals.
- Make what a step plays depend only on the position in the song, with a hash for chance. Then a render matches from any bar and with any block size. Test several block sizes and tempos.
- Notes of a played chord arrive up to 50 ms apart. Never rely on them being on the same sample.
- REAPER keeps recent MIDI by itself. Only actions reach it: 40686 inserts the recent notes on armed tracks. Never run 42378 on a user's REAPER, which clears them.

- **Action 40436 runs a track's effects over the selected items offline**, in about a quarter of a second for one item or twenty. A plugin anywhere in the chain hears it all at the exact beat, with the delay of effects before it already taken off, while `isNonRealtime()` is true. MIDI Writer is built on this. It stops playback, adds an undo step, and doesn't include MIDI sent from other tracks. Muted tracks and items give nothing.
- Nothing else makes a new MIDI take: `PCM_Source_CreateFromType("MIDI")` gives one that takes no notes. Action 40129 removes the active take.
- From C++, `TimeMap_QNToMeasures` counts bars from 1 only if it's given room for the bar's start and end. Otherwise it counts from 0.
- `tests/Writer_live.lua` tests MIDI Writer with real effects. Run it with `run.sh --test`.

## Plugin code

- **Every loop must end, whatever comes in.** Audio threads round very small numbers to 0, and plugins sometimes leave that switched on for the whole of REAPER. Stepping on from a beat with `std::nextafter` then never leaves beat 0. That froze REAPER in Rhythm Patterns. Use `song::justAfter` and `song::sane` from `Shared/Beat.h`, and put `RoundsToZero` (`Shared/Denormals.h`) at the start of each engine's tests.
- Change a take's notes all at once, with `MIDI_SetAllEvts`. 5,000 notes take 1 ms, and about 600 ms one by one. `MidiItems` does it, and keeps everything that isn't a note.
- Nothing locks, allocates or calls REAPER on the audio thread. Hand over new data with a pointer swap or a try-lock.
- The order of parameters is saved in projects. Add only at the end. The same goes for lists saved by number, such as the scales. CurveShaper keeps its own company name and codes.
- `getSampleRate()` is 0 when a test calls `prepareToPlay` directly, so store the rate.
- `String(v, 0)` prints every decimal. Use `roundToInt`. `Path::isEmpty()` is true after only `startNewSubPath`.
- REAPER takes Escape for itself in plugin windows, so don't offer it there.

## Window code

- A script in both the main and the MIDI editor's action list is two actions to REAPER, and would open twice. `Toggle_lib.lua` prevents that, and lights both buttons.
- REAPER reads `reaper-menu.ini` only when it starts, and scripts can't change menus. `menu.sh` edits the file while REAPER is closed. Ids in the MIDI editor's list begin with `RS7d3c_`.
- Of two ReaImGui items in one place, the first gets the click. Make a cross in a text field before the field (`U.search` does).
- While an item is held down, the row under it no longer counts as hovered. A star that only shows on hover then vanishes before the click lands. Use `U.row_hovered`. The simulated mouse follows both rules.
- We use ReaImGui's 0.9 interface. `Mod_Shortcut` is Cmd on a Mac and Ctrl elsewhere. `Mod_Ctrl` is the Ctrl key itself, also on a Mac, so don't use it.
- Decide whether a drag copies while it moves, and keep that decision if the key is let go before the mouse button.
- Change the project after the window is drawn (`later`), because a change makes its lists out of date.
- `InvisibleButton` needs a real size. A width of 0 stops the script, and a negative one covers its neighbours. `window.sh` reports both as "NO SIZE".
- A script run again closes its first copy: `set_action_options(1 | 4)`, and 8 at exit to clear the toggle.
- `%d` with a fraction is an error in Lua. Use `%.0f`.
- To open a macOS folder chooser, run `osascript` from a file. `ExecProcess` loses quotes.
- An error between `Begin` and `End` also leaves a second window, "ImGui programming error". Close both.
- To save a track's sounds, keep its chunk without items, envelopes and ids. To load them, set the chunk on a new track and move its effects over, so that heavy instruments start only once.
- Files in iCloud may not be on the disk. List them by name, and download only what the user clicks.
