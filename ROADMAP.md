# Roadmap

Ideas for further plugins, aimed at the gaps between REAPER and DAWs such as Bitwig and Ableton. We work through them in turn. Tick an item when it ships and link its guide.

The plugins share one pattern: a processing piece (JSFX, VST3 or CLAP) paired with a manager that does the routing, pin and parameter-link plumbing REAPER makes awkward. Every plugin should look as polished as CurveShaper; building as VST3/CLAP for a better interface is fine.

## New plugins

- [x] **Rack Manager**. Ableton Rack / Bitwig container equivalent on REAPER 7 FX containers: an Infiltrator-style sequencer that switches effects on and off, 16 patterns, an optional song timeline, 8 macros with per-target range and curve, up to 8 parallel chains to switch or blend, and saved racks that keep their mappings. Version 0.7. Choosing chains by key or velocity is left out unless it's needed. See the [guide](compiled/RackManager/README.md) and the [design and test results](docs/RackManager.md).
- [x] **Sidechain Manager for any plugin**. Finds sidechain inputs on any plugin, containers included, makes the send, sets channel counts and pin mappings, switches the plugin to its sidechain where it can, and lists, meters and repairs every sidechain in the project. Version 0.1. See the [guide](docs/SidechainManager.md).
- [x] **Modulation Inspector**. A project-wide list of every parameter modulation and link (source → target), CurveShaper targets included, with switches that keep their settings, editing and removal. Version 0.1. See the [guide](docs/ModulationInspector.md).
- [x] **Note FX suite**. One VST3: chance, chord, arpeggio, scale, strum and echo. See the [guide](compiled/NoteFX/README.md).
- [x] **Project scale / key awareness**. Note FX keeps the project's key in the project file and shares it between instances. `Key_Sync.lua` keeps the MIDI editor's key snap in step with it, both ways.
- [x] **Non-destructive Groove Pool**. Live timing and velocity grooves with amounts, quantize and random; taken from MIDI items or audio hits, edited step by step, and shared by every track in the project. Can apply to chosen notes or one channel, such as only the hi-hats. Version 0.2. See the [guide](compiled/GroovePool/README.md).
- [x] **Capture MIDI**. Gets back what was just played from REAPER 7's own memory of incoming MIDI, and works out the tempo, the downbeat and the loop. Sets the project's tempo, fits to it, or puts notes back where they were played. Version 0.1. See the [guide](docs/CaptureMIDI.md).
- [x] **Envelope Follower**. Moves up to 16 parameters of the effects beside it with the sound of its own track or any other, making the send itself. Shows the sound and its envelope with a floor and ceiling to drag, and gives each parameter a range and curve. Version 0.1. See the [guide](compiled/EnvelopeFollower/README.md).

## Interface improvements

- [x] **Device strip**. A docked horizontal view of the selected track's FX chain, containers included, with bypass, wet, chosen controls and drag reordering. Shows Rack Manager's macros and ModHub's main controls. Version 0.2. See the [guide](docs/DeviceStrip.md).
- [x] **Remote Controls pages**. Named pages of 8 controls per plugin in the Device Strip, with sensible defaults, and a hardware controller that follows the selected track. See the [guide](docs/DeviceStrip.md). Sending values back to the controller is still to come.

## Reworking existing plugins

In this order.

- [x] **ModHub 2**. Rebuilt as one VST3 window in the suite's look, in place of a JSFX with a separate editor. Routing is a picture you can draw connections on, and modulators can move, scale or fade each other. Version 2.1. See the [guide](compiled/ModHub/README.md).
  - One rack of modulators, each a card with a live preview, added from a picker that shows what every type does (modelled on the rack in `filtered`).
  - LFO, drawn curve and steps become one kind of modulator with one editor, so there are no separate drawing screens.
  - The routing matrix and patch bay become a list of what the selected modulator moves, always in view, with a range and curve for each. Modulators can also move each other.
  - The gate grid uses blocks, like Rack Manager.
  - New: MIDI sources (keytrack, velocity, aftertouch, controllers), envelopes started by notes, a follower that hears another track, and morphing between scenes.
  - The effect on/off grid is left to Rack Manager.
- [x] **DynEQ 2**. Rebuilt as a VST3 with a large graph, live spectrum and eight bands to drag, with bells, shelves and cuts. Each band chooses what it hears inside the plugin, so there is no separate manager. Has look-ahead, listening to what a band hears, groups that share a frequency, and **Make room**, which finds where two tracks clash. Version 2.0. See the [guide](compiled/DynEQ/README.md).
- [x] **CurveShaper**. Rebuilt window in the suite's look, with four curves and up to 16 targets in each instance, and starts from MIDI notes that stay in tempo. Targets on the same track now use REAPER's own links, so they render offline. Version 0.2. See the [guide](compiled/CurveShaper/README.md).
- [x] **Shared library** for the routing and parameter-link code. Every VST3 now talks to REAPER through `compiled/Shared/`, Rack Manager included. See what is [in it](compiled/Shared/README.md).

## New ideas

Not in a fixed order yet. "Also" marks suggestions added while writing these down.

- [ ] **Envelope editor**. One window for drawing any envelope of the selected track.
  - Opens on the track's first envelope, or empty, with a list of all of them to choose from.
  - Scrolls and zooms like the arrange view. Shows the track's MIDI or audio behind the curve, and the song's regions above it.
  - Add, drag and delete points, type exact values, choose linear, bezier and the other shapes, and draw freehand.
  - Copy and paste between envelopes and between sections.
  - Select a section and scale, offset or invert it, or fill it with a sine, triangle or other shape.
  - Set a section to zero, or any level, with short ramps added at the edges so it doesn't click.
  - Also: shapes that follow the tempo grid, with rate, depth, phase, and depth that grows or fades across the section; thinning and smoothing of recorded automation; stretching a section in time; saved shapes; other envelopes shown faintly behind for reference; writing a shape as an automation item so it can be looped and reused.
- [ ] **Plugin browser and chain editor**.
  - One search box with fuzzy matching and filters by type, instrument and maker. Opens on favourites and the most recently added plugins.
  - Finds saved effect chains too, drags them in whole, and saves the current chain in one step.
  - The chain as connected nodes, to add, reorder and route by dragging, with parallel paths drawn as they run.
  - A click shows a quick view with the Device Strip's controls. The plugin's own window opens only on a double-click or from the right-click menu.
  - Also: your own tags; most used and recently used; replacing a plugin in place; auditioning a plugin or chain without keeping it; levels on the connections, to see where the gain goes wrong.
- [ ] **MIDI library**. The sample library's idea for MIDI files.
  - Fuzzy search by name, filters by tag and genre, and browsing by disk folder.
  - Tagging and sorting inside the editor, several files at a time.
  - Plays files through an instrument of your choice, and drags them into the project.
  - An action that saves the selected MIDI to the library, with a small prompt for its name and tags.
  - Also: a small piano-roll picture of each file; key, tempo, length and drums or chords or melody worked out from the notes and offered as tags; playing in the project's tempo and key while the project runs; splitting a multi-track file into parts; finding duplicates.
- [ ] **Chord pads**. Any chord on any key, so one finger plays a whole progression.
  - A chord for each key, with type, inversion, voicing and octave.
  - Also: learning a chord by playing it, suggestions that fit the key or lead on from the last chord, voice leading that keeps the hands still, chord sets saved per song, and writing the result to the track.
- [ ] **Rhythm patterns**. While a note or chord is held, plays a pattern with it, so one note a bar becomes a strummed guitar part or a bass line.
  - Works after chords and strum in Note FX.
  - Also: steps that choose which notes of the chord sound (root, fifth, top, all), up and down strokes, accents, mutes and note lengths; a library by style; patterns chosen by key or by song section; fills at the end of a phrase.
- [ ] **Scales over time**. The Note FX scale module follows a different scale every few bars.
  - Also: one chord and scale track for the project, shared by Chord pads, Rhythm patterns, the scale module and `Key_Sync.lua`; scales suggested from the chords.

Chord pads, Rhythm patterns and Scales over time belong together: chords, then strum, then rhythm, all following the same chord and scale track. They are best built as Note FX modules, or as plugins that share its key.

## Not planned

- A separate macro controller. Rack Manager's macros cover it, with or without a rack.
- Session/clip launching (Playtime 2 covers it).
- Bitwig Grid-style modular.
- Polyphonic per-voice modulation.

Next: Shared library.
