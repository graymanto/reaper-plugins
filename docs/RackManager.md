# Rack Manager design

**Status:** version 0.7 is a working VST3 with everything planned here: the loop sequencer, patterns, a song timeline, macros, parallel chains and racks you can build, save and reuse. See the [guide](../compiled/RackManager/README.md).

Rack Manager is the REAPER equivalent of an Ableton Rack or a Bitwig container. It sits in a REAPER 7 FX container and gives you macros for the effects inside, plus a step sequencer that switches those effects on and off in the style of Infiltrator 2. Turning effects on and off in REAPER is fiddly, and the sequencer is the main reason for building this first.

Items marked **agreed** were chosen on 12 December 2026. The rest are proposals that can still change. Ideas marked **handoff** come from an earlier FX Sequencer brief and its mockups. They are reference material, not a spec to follow, and are kept outside the repo.

## Scope

| Feature | Version | Status |
| --- | --- | --- |
| FX on/off sequencer, loop mode | 1 | Agreed, with block editing |
| Macros with per-target range and curve | 1 | Agreed |
| "Build rack" button | 1 | Built |
| Several patterns, switchable by automation or MIDI | 1 | Built |
| Song timeline | 1 | Built |
| Switching and blending parallel chains | 1 | Built |
| Choosing chains by key or velocity | Not assigned | Left out unless needed |
| Rack presets that keep their mappings | 1 | Built |

## Where it can sit

Rack Manager sequences the other effects in the same chain as itself. That can be a REAPER 7 container or a normal track FX chain. The timing test passed in both, so you can use the sequencer without building a rack first (**handoff**).

It never controls itself or another Rack Manager. Version 1 leaves out take, input and monitoring FX, effects on other tracks, and effects in a container nested inside its own chain.

## Interface

- **Agreed:** the interface is a compiled plugin that looks as polished as CurveShaper.
- **Decided by the timing test:** one JUCE VST3 handles both the timing and the interface. A CLAP build could be added later with `clap-juce-extensions`.
- **Handoff:** the grid is the main element, not a small widget beside panels of controls. The handoff's loop editor, song timeline and FX picker mockups are the layout reference.

### Look

Layout comes from the mockups. Colours and type come from the suite: `palette.json` in the `reaperthemes` repo, whose README maps palette keys to plugin roles. Where they differ, the suite wins.

| Element | Use | Mockup value it replaces |
| --- | --- | --- |
| Window, panel | `workspace` #15171E, `panel` #1C2029 | #181B20, #20242A |
| Buttons, outlines | `control` #252B36, `border` #394351 | #252A31, #343941 |
| Accent, playhead time, Enabled | `accent` #62E6CF | #6BD2BA |
| Selected segment | `accent_dark` #254748 with accent text | #354C47 |
| Text, secondary, faint | `text`, `muted`, `dim` | Similar greys |
| Mute on, solo on | `mute` #F0855A, `solo` #E8BD69, as on REAPER's own buttons | Not specified |
| Missing effect, conflict | `record`, `solo`, always with text or an icon as well | Not specified |
| Font | Funnel Sans at about 1.09 scale, SemiBold for headings, system font as fallback | Inter |

Lane colours start from the mockup's softer set (#6AC8B2, #D9A26D, #82A9DE, #B39CDB, #D391AE), so they stay distinct from the mute, solo and record colours. Check the orange lane against mute and solo on screen.

The default size is about 1100 × 600, resizable down to 800 × 420. A taller window shows more lanes, not taller blocks.

## FX sequencer

### Lanes

- **Add FX** opens a searchable picker of the effects in this chain, in chain order. You can tick several and add them together. Effects that can't be used are greyed out with the reason (**handoff**).
- Each lane shows a colour, a name you can edit, the effect's real name, a dot for its actual on/off state, mute and solo.
- Mute forces the effect off. Solo forces the other lanes off. Mute wins over solo.
- A lane's menu can open the effect, rename, recolour, clear, invert, copy, paste, reassign or remove it.
- Dragging a lane reorders the display only, never the FX chain.
- Adding a lane doesn't change the sound: it starts fully on if the effect is on, or empty if it's bypassed.

### Drawing

This changes our earlier plan of up to 32 fixed steps per row. Lanes hold **blocks of any length** (agreed, from the handoff), which can still be drawn one step at a time:

- A block means the effect is on. A gap means it's off.
- Click to toggle one grid unit, drag to paint, right-drag to erase, drag an edge to resize.
- The grid only sets where edits snap. Changing it never alters blocks already drawn.
- One drag is one undo step. Escape can't be used as a shortcut, because REAPER takes it to close the FX window.
- Edits work in musical time, stored as whole ticks at 960 per quarter note.

### Loop mode (version 1)

- The loop is 1, 2, 4, 8, 16 or 32 bars. The default is 4 bars with a 1/8 grid, starting from bar 1.
- **Kept from our design:** a lane can have its own shorter length, so lanes loop against each other. The handoff left this out of its first version.
- **Kept from our design:** each lane switches by **hard bypass** (`:bypass`) or **wet fade** (`:wet` over a set number of milliseconds). A wet fade avoids clicks and lets a reverb tail ring on. It returns to the effect's own wet level, not always 100%.
- The position comes straight from the project position on every audio block, never from a running counter, so seeking and looping can't drift.

### Song timeline

A second view over the whole project, showing REAPER's regions above the lanes (**handoff**).

- **Hidden by default** (agreed): few songs need it, because patterns cover most of the same ground. It opens from the ⋯ menu, and its tab only shows while it's open or in use.
- **It overrides lane by lane.** This replaces the handoff's switch between Loop and Timeline. A lane with blocks on the timeline follows it for the whole song, and the others keep playing their patterns. One delay throw then doesn't mean redrawing everything.
- It's stored as one more pattern that never loops, so drawing, undo and saving work the same way.
- Its bars come from REAPER, so grid lines and snapping follow time-signature changes.
- Moving a region doesn't move the blocks under it.

### Patterns

Up to 16 named patterns, chosen by an automatable Pattern parameter. The count is fixed because automation stores the parameter as a fraction of its range.

- A pattern holds a loop length and each lane's length and blocks. Everything else is shared, so switching never changes a link.
- **Agreed:** a change waits for the next bar by default, with an option to switch at once.
- Automation drawn on a bar line reaches the plugin up to a block late. A strict next-bar rule would hold it for a whole bar, so a change within a 1/16 note after the line counts as on time. With very large audio blocks the allowance grows to two blocks.
- Starting playback, or jumping to another bar, uses the chosen pattern immediately.
- Pattern numbers never change, so deleting one can't redirect automation. An unused number leaves every effect as it was.
- MIDI uses REAPER's own link from program changes to the Pattern parameter, scaled by 127/15 so that 16 programs cover the range. The plugin needs no MIDI input.

## Switching the effects

The handoff left this open. It considered calling REAPER's API directly, or writing bypass envelopes into the project. RackProbe proved a third way that needs neither: **read-only outputs with REAPER parameter links**. Nothing is written to the project's automation, and offline renders work.

- The plugin has a fixed set of outputs, one per lane (16 proposed). One output drives either `:bypass` or `:wet`.
- Switches land on audio block boundaries, up to one block after the grid. We should call this block-accurate, never sample-accurate.

### Being a safe guest

Rules taken from the handoff, adapted to links:

- **Stopped or disabled:** each effect goes back to the state it had before Rack Manager took over. The Enabled button releases every effect.
- **Identify effects by GUID,** never by name or position. If an effect goes missing, the lane keeps its blocks, shows "Missing" and offers to reassign. It never picks a similar effect by itself.
- **Respect existing automation and links.** If an effect's bypass or wet already has an envelope or a link, show a conflict and leave it alone.
- **Two Rack Managers can't control the same effect.**
- **Audio and MIDI pass through unchanged,** with no added latency.
- **Playback doesn't depend on the editor being open.**

## Macros

- **Agreed:** each macro drives many parameters, and each target has its own range and curve.
- **Built:** 8 macros sharing 64 targets. A parameter can belong to one macro only.

Each target has its own read-only output, which carries the finished value after range and curve. REAPER's links have a scale and offset but no curve. They also take the baseline in the parameter's own units but add the source in normalised units, and the two don't always line up (ReaEQ's gain, for example). So every link uses the parameter's minimum as its baseline and a scale of 1, and changing a range or curve never touches the link.

The cost is that taking Rack Manager offline sends every mapped parameter to its minimum until it's back online.

## Build rack

The button creates the container, puts Rack Manager first inside it and moves the chosen effects in after it, in chain order. This avoids a separate setup script.

REAPER keeps effect IDs, links and values through the move, and undo and redo restore them. Three things need handling:

- **Channels:** a new container takes two input channels whatever the track has, which would cut off sidechain inputs. Rack Manager sets its channel counts to the track's.
- **Wet level:** during playback, the move resets a wet link's `mod.baseline` to the value at that moment, which is 0 if the effect is faded out. After an effect or Rack Manager changes place, Rack Manager restores the baseline it had saved. Dragging effects into a container by hand goes through the same code.
- **Windows:** REAPER opens windows for what it adds and moves. Only those that were already open stay open.

The move runs from the plugin's timer, not the button, because REAPER closes and reopens the plugin window during it.

Effects inside a container use REAPER 7's container addresses. A link between two effects in the same container uses the source's index **inside the container**. The timing test confirmed this.

## Saved racks

A saved rack is an ordinary REAPER FX chain file, not a format of our own. REAPER already restores links, ranges and values from one, so its FX browser can load a rack with no help from the plugin. Files go in `FXChains/Racks`, because REAPER only loads chains from inside its own folder.

- **Saving** cuts the container out of the track's saved text. It leaves out envelopes, which belong to the song, and keeps parameter links.
- **Effect IDs** stay the same unless they're already in use in the project, when REAPER gives the copy new ones. Rack Manager follows its links to the new IDs, as it does for a duplicated track.
- **Released lanes have no link to follow.** Rack Manager therefore saves the ID and name of every effect beside it. If a loaded chain has none of those IDs but the same names in the same order, it's a copy, and each lane moves to the effect in the same place. Anything less than a full match changes nothing.

## Chain selector

Up to 8 parallel chains to switch or blend. The original idea also chose chains by key and velocity. That's left out, because the main use is switching and blending (**agreed**).

Each chain is a REAPER container, with every one after the first set to run in parallel. Rack Manager drives each container's Wet through its own read-only output. Measured in REAPER with a constant signal:

- Wet on a parallel container is a plain level. At 0 it's silent, with no dry signal leaking through, and the chains' outputs add up.
- A linked Wet moves smoothly, without steps.
- An empty container passes the clean signal.
- If every parallel chain is bypassed, the dry signal passes.

Design choices:

- **One blend position** from 1 to 8. Whole numbers are single chains, and fractions mix the two neighbours. Numbers never change, so removing a chain can't redirect automation.
- **Three things can move it:** the Chain parameter, a macro or the pattern.
- **Shares add up to 1** by default, which suits chains that share a source. A constant-power option suits unrelated sounds. A jump is a crossfade, 20 ms by default.
- **Chain 1's link is inverted.** An offline plugin sends 0, so chain 1 then plays alone, rather than all chains or none.
- **The first chain made from effects gets an empty Clean chain beside it**, and the new chain is selected, so the sound doesn't change.
- **Removing a chain deletes nothing.** Its container is bypassed and moved after the others.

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

## Host checks

Run with RackProbe on 27 December 2026, on the same setup as the timing test. RackProbe Check, a small JSFX, compared the sound with the beat position inside the audio engine.

| Check | Result |
| --- | --- |
| Playback, seeking, a loop that starts and ends off the grid | Every block right |
| Rack Manager placed **after** the effect it controls | Every switch one block late |
| Insert, delete or reorder effects | REAPER keeps the links pointing at the right plugin |
| Duplicate the track | The copy's links point at the copy's own plugin |
| Save while playing, then reopen | Links work. The effect opens in the state it was saved in, then corrects itself within a second |
| Stop | The effect returns to the plugin's stopped output |
| Pause | The plugin isn't run while paused, so the effect stays as it was |
| Bypass the plugin | The effect stays as it was. Setting the output from the main thread still moves it |
| Take the plugin offline | The output reads 0 |
| Remove the plugin | REAPER switches the link off, and **the effect stays as it was, even if that was off** |
| Switch a link off | The effect keeps the last linked value, for both bypass and wet |
| Offline render at 64, 256 and 1024 samples, starting mid-loop | All switches present, each less than one block after the grid |

What this means for the plugin:

- **An output of 0 must mean "leave the effect as it was"**, because that's what an offline or newly loaded plugin sends.
- **Put Rack Manager before the effects it controls.** Show a hint on any lane whose effect comes first.
- **Restore effects from the main thread** when paused, disabled or bypassed, because the audio thread may not be running.
- **Releasing a lane has two steps:** switch the link off, then set the effect's bypass or wet back to its own value.
- **Removing the plugin can leave an effect off.** Cleaning up during removal hasn't been tested. Until it has, the menu needs a "Release all effects" action to use first.

Not tested: live playback at other buffer sizes, undoing a removal, and effects that add latency.

## Plugin tests

Run on 27 December 2026 in REAPER 7.86 (macOS arm64), 48 kHz with 512-sample blocks. The container and removal checks used the final 0.1 build; the others used builds from the same day, before the container and undo fixes. "Wrong" means an audio block whose sound didn't match the drawn pattern.

| Check | Result |
| --- | --- |
| Playback, three seeks, an off-grid time loop | 0 of 1,561 blocks wrong |
| Duplicated track, undone deletion, reopened project | 0 of 563 blocks wrong |
| Inside a container, live | 0 of 469 blocks wrong |
| Inside a container, offline render | 32 of 32 edges, 1 to 448 samples late |
| Playing in Latch mode | None of Rack Manager's outputs were recorded |
| Rack Manager bypassed, or playback stopped | Effects return to their original state |
| Release all effects | Links removed; bypass and a 50% wet level restored |
| REAPER undo and redo | One named step per edit |
| Rack Manager removed while stopped, then undone | Effects restored, then links restored |
| Rack Manager removed while playing | Effects keep their state at that moment, so release them first |
| Target deleted, already automated, or above Rack Manager | The lane says so; deleting the target keeps its blocks |

Two REAPER behaviours shaped the code:

- `getReaperParent` gives a plugin inside a container no track. Rack Manager then searches the open projects for its own Instance tag.
- Setting the wet parameter of a linked effect does nothing, because REAPER keeps `mod.baseline`. Wet level is therefore set through the baseline, from the lane menu.

Not tested yet: other live buffer sizes, effects with latency, Windows, the fades by ear, and these controls in REAPER: right-drag, Alt, Escape, rename and the keyboard undo shortcuts.

## Macro tests

Run on 28 December 2026 with 0.2 builds, on the same setup. The targets were ReaEQ's gain, whose scale isn't linear, and a JSFX volume in dB.

| Check | Result |
| --- | --- |
| Map by picker and by Learn | Neither moved the parameter |
| Five macro positions, stopped and playing | Parameters matched the outputs to within 0.0002 of their travel |
| Macro moved while paused | Parameters don't follow until playback resumes or stops |
| Sequencer while a macro moves | 0 of 375 blocks wrong on a track, 0 of 584 in a container |
| Playing in Latch mode | Only the macro was recorded |
| Save and reopen | Same values at once, and the project isn't marked as changed |
| Duplicated track | The copy's macro moves only the copy |
| Mapped effect deleted then restored by undo, or moved above Rack Manager | The macro still works |
| Rack Manager bypassed | Macros still work |
| Parameter that already has an LFO | Left alone, and the macro says so |
| Release all, then Connect all | Links removed then restored, with no value change |
| Mapping undone and redone in a container, with Learn on | Links and values correct |
| Offline render of an automated macro | Level within 0.05 dB on a ramp. Steps 13 to 16 ms late, through a JSFX that isn't sample accurate |
| Vital, with 2,858 parameters | No interface stall over 80 ms while listing, searching and mapping |

In a container, REAPER's undo restores Rack Manager's state but not the links on the other effects. Rack Manager therefore repairs the links itself after any state change.

Not tested: right-click and other macro menus, renaming, Shift-drag, other buffer sizes and Windows.

## Build rack tests

Run on 28 December 2026 with 0.3 builds, on a 4-channel track with three lanes and two macro targets.

| Check | Result |
| --- | --- |
| Built while playing, with an effect faded out | 3 of 238 blocks wrong around the move, 0 of 283 after it. Wet level kept |
| Built while playing, with an effect above Rack Manager | Links, order and resting states correct |
| Stop after building | Every effect returns to its original state |
| Undo | Original chain, links, values and windows restored; 0 of 188 blocks wrong |
| Save and reopen | Everything correct, and the project isn't marked as changed |
| Container channels | 4 in and 4 out, matching the track |

REAPER's redo was tested on a scripted version of the same move, not on the button. Not tested: listening to a real sidechain through the rack, saving the rack as an FX chain, and Windows.

## Pattern tests

Run on 28 December 2026 with 0.4 builds.

| Check | Result |
| --- | --- |
| Offline render, Pattern automated on five bar lines and once mid-bar | 16 of 16 edges right, 1 to 192 samples late. The mid-bar change waited for the next bar |
| Changed mid-bar during playback | Waited for the bar line |
| Program changes on channels 1, 3 and 10 | Right pattern each time |
| Project saved by an earlier build | Opens as pattern 1, with links intact |
| Save and reopen | Patterns and links correct, and the project isn't marked as changed |
| Undo after leaving the edited pattern | Returns to that pattern and undoes the edit |
| Follow under automation | The editor shows the playing pattern |

Not tested in REAPER: Switch at once, the tab's right-click menu, time-signature changes, recording pattern changes as automation, and a MIDI controller played live. Switch at once is covered by the engine tests.

## Song timeline tests

Run on 28 December 2026 with 0.5 builds, in a song with three regions and a change to 3/4 at bar 9.

| Check | Result |
| --- | --- |
| Offline render, one block in 4/4 and one in 3/4 | 4 of 4 edges right, 0 to 448 samples late with 512-sample blocks. The lane's pattern stayed silent |
| Live playback | The effect switched at both ends of the block |
| Bar lines and snapping | Followed the change to 3/4 |
| Save and reopen | Blocks and links kept, and the project isn't marked as changed. The editor opens on the patterns |
| Draw, clear and undo | Correct. Undo reopens the timeline |
| Playing past the right edge | The view moves on to the next page |

Not tested in REAPER: Play timeline (covered by the engine tests), songs with tempo changes, and very long projects.

## Chain tests

Run on 28 December 2026 with 0.6 builds. The test signal was constant, and one chain multiplied it by 4, so each blend has a known level.

| Check | Result |
| --- | --- |
| Offline render with Chain automated: each chain alone, halfway, and a two-second sweep | Levels within 0.2% |
| Jump between chains | A 20 ms crossfade with no step above 0.1% of full level |
| Driven by pattern, in a rack | 3 of 3 changes right, starting within 6 ms of the bar line |
| Driven by a macro across three chains, in a rack | Levels within 1% |
| 20 ms of latency in one chain, blended with Clean | REAPER lined them up: one edge at the right place, not two |
| Add chains from one effect, from two, and empty, on a track and in a rack | Structure, order and links correct |
| Remove a chain | Bypassed and moved after the others |
| REAPER undo and redo of adding and removing | Structure, links and levels correct |
| Undo and redo in a rack of removing a chain that was blended (1 January 2027) | Levels right, no step of its own, and the redo steps stay. Before this fix, a redo added the step "Edit FX parameter" |
| The same for a lane that switches by wet fade, stopped and while it is faded out | Correct |
| Build rack with chains | Chains stay parallel and linked |
| An effect moved between the chains | Rack Manager offers the repair, and it works |
| Save and reopen, on a track and in a rack | Everything correct, and the project isn't marked as changed |
| Projects saved by earlier builds | Open unchanged, with links intact |

Not tested in REAPER: blending by ear on real music, renaming a chain, chain levels and the even-loudness option (both covered by the engine tests), using an existing container as a chain, removing Rack Manager while chains are in use, and Windows.

## Saved rack tests

Run on 28 December 2026 with 0.7 builds. One rack had three lanes, one of them released, and two macro targets. The other had three chains blended by a macro.

| Check | Result |
| --- | --- |
| Load into a blank project | All links, ranges and values correct |
| Two copies on one track | Each copy controls only its own effects, including the released lane |
| Chains rack saved during playback, then loaded and rendered | Levels exact at three macro positions |
| Rack with automation | No envelopes in the file |
| Saved rack in REAPER's FX browser | Listed at once, without a restart |
| Replace a saved rack | Asks through the button's label, then overwrites the file |
| Add a saved rack, then undo | One step, and the rack is gone |

Not tested: racks inside racks, plugins with very large states, loading a multichannel rack on a stereo track, moving a rack to another computer, and Windows.

## Next steps

Nothing planned is left to build. What remains is use on real songs, and the items each section lists as not tested.
