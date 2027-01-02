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

- [x] **Envelope editor**. One window for drawing any envelope of any track, over its notes or sound: points, bezier handles, freehand, shapes that follow the tempo, moving, copying and changing a whole section, saved shapes, and automation items. Version 0.2. See the [guide](docs/EnvelopeEditor.md).
  - [x] Improvements after trying 0.1: every track in the list, box select, moving and copying sections, a rate slider, bezier handles, and showing each line's shape.
- [x] **Plugin browser and chain editor**. Fuzzy search over plugins and saved chains, with favourites, tags, newest and most used. The chain as connected nodes with its parallel paths, quick controls, trying a plugin before keeping it, replacing in place, and levels between steps. Version 0.1. See the [guide](docs/ChainEditor.md).
- [x] **MIDI library**. Search by name, tag, key or chords. Plays in the project's tempo and key, drags into the song, tags several files at a time, saves the selected MIDI, splits files into parts, and lists the same part in other keys once. Comes with a starter library of 304 files. Version 0.1. See the [guide](docs/MIDILibrary.md).
- [x] **Chord pads**. One VST3: a chord on any key, with 50 kinds, voicings and bass notes, or learned by playing it. Suggests what could come next, keeps the hands still between chords, holds eight sets for each song, and writes the chords into the item. Shares the project's key with Note FX. Version 0.3. See the [guide](compiled/ChordPads/README.md).
- [x] **Rhythm patterns**. One VST3 with two modes. One note: hold a note for bass lines, plucks, pulses and sequences, in the project's key. Chord: strumming, picking, bass and keyboard parts, which can be fingered as on a guitar. A library of 98 patterns, or your own, with swing, fills, switching by key or automation, and writing the notes into the item. Version 0.2. See the [guide](compiled/RhythmPatterns/README.md).
- [x] **Scales over time**. One chord track and one scale track for the song, as ordinary REAPER items. Note FX keeps to the scale or the chord, Rhythm Patterns can play the chords by itself, and Chord Pads, `Key_Sync.lua` and the MIDI library follow too. A window edits them by bars, finds the chords in MIDI and suggests the scales. Version 0.2. See the [guide](docs/ChordsAndScales.md).

Chord pads, Rhythm patterns and Scales over time belong together: chords, then strum, then rhythm, all following the same chord and scale track.

## Next ideas

From working with the finished plugins. In this order, unless we change it. "Also" marks suggestions added while writing these down.

- [x] **MIDI Writer**. Writes out the MIDI that any chain of effects makes, not only Rhythm Patterns. A small effect to put after the MIDI effects. Writes into the item as a take or onto another track, previews, writes again from the original notes after a change, and clears. Can also write what was played live. Version 0.1. See the [guide](compiled/MidiWriter/README.md).
- [x] **Chain Editor: vertical layout and multiband**. The chain runs across or down, and a long one continues in columns so that it fits on the screen. Multiband adds a splitter, 2 to 4 bands and a joiner, already connected. Effects are dragged into each band, which has solo, mute and level. An effect can be split over the bands in one step. Linear phase leaves the sound exactly as it was when the bands are empty. Chain Editor 0.2 and Band Splitter 0.1. See the [guide](docs/ChainEditor.md#multiband).
- [x] **Song library**. Loads the chords of existing songs, such as jazz standards, from iReal Pro links, files or web pages. Search by title, composer, style and key; any key, tempo and number of choruses; sections as regions; scales for each key or chord; and a band that plays along, with the user's own instruments for each style, in the right octave, with drum notes to suit the kit and balanced levels. Songs are imported by the user, and not kept in this repository. Version 0.3. See the [guide](docs/SongLibrary.md).
- [x] **Chord Display**. The chord and scale of the moment in large type while the song plays, with the next chord, on a keyboard, guitar or bass guitar. Shows notes or steps, and can transpose for B flat, E flat and F instruments. Version 0.1. See the [guide](docs/ChordDisplay.md).
- [ ] **Song structure builder**. Lays out a song's sections from a template, such as intro, build, drop, breakdown, build, drop and outro for EDM, or intro, head, solo, head and outro for jazz. Each section has a length in bars and becomes a region in its own colour. A window adds, lengthens, shortens, moves and removes sections.
  - Also: moving a section can take its contents along, and a user's own songs can be saved as templates. It shares sections with the song library.
- [ ] **Project manager**. Keeps projects in categories, such as scratchpad, backing tracks, in progress and finished. Creates, moves and deletes them, with tags, favourites, and fuzzy search over names and tags. Most important: the most recently used projects, filtered by category.
  - Also: notes and a next step for each project, its tempo, key and length, hearing its last render, starting from a template, and finding projects that are already on the disk. Deleting goes to the Trash.

## Not planned

- A separate macro controller. Rack Manager's macros cover it, with or without a rack.
- Session/clip launching (Playtime 2 covers it).
- Bitwig Grid-style modular.
- Polyphonic per-voice modulation.
