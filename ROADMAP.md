# Roadmap

Ideas for further plugins, aimed at the gaps between REAPER and DAWs such as Bitwig and Ableton. We work through them in turn. Tick an item when it ships and link its guide.

The plugins share one pattern: a processing piece (JSFX, VST3 or CLAP) paired with a manager that does the routing, pin and parameter-link plumbing REAPER makes awkward. Every plugin should look as polished as CurveShaper; building as VST3/CLAP for a better interface is fine.

## New plugins

- [x] **Rack Manager**. Ableton Rack / Bitwig container equivalent on REAPER 7 FX containers: an Infiltrator-style sequencer that switches effects on and off, 16 patterns, an optional song timeline, 8 macros with per-target range and curve, up to 8 parallel chains to switch or blend, and saved racks that keep their mappings. Version 0.7. Choosing chains by key or velocity is left out unless it's needed. See the [guide](compiled/RackManager/README.md) and the [design and test results](docs/RackManager.md).
- [x] **Sidechain Manager for any plugin**. Finds sidechain inputs on any plugin, containers included, makes the send, sets channel counts and pin mappings, switches the plugin to its sidechain where it can, and lists, meters and repairs every sidechain in the project. Version 0.1. See the [guide](docs/SidechainManager.md).
- [x] **Modulation Inspector**. A project-wide list of every parameter modulation and link (source → target), CurveShaper targets included, with switches that keep their settings, editing and removal. Version 0.1. See the [guide](docs/ModulationInspector.md).
- [ ] **Note FX suite** (in progress). One VST3 with a module for each job. Version 0.1 has the arpeggiator (step lanes, repeats, chance, turns) and scale. Still to come: chord, strum, note echo, and chance, turns and repeats for notes that don't go through the arpeggiator. See the [guide](compiled/NoteFX/README.md).
- [ ] **Project scale / key awareness** (in progress). Note FX keeps the project's key in the project file, shares it between instances and holds MIDI to it, so a separate JSFX isn't needed. Still to come: keep the MIDI editor's key snap in sync.
- [ ] **Non-destructive Groove Pool**. Live swing and timing/velocity templates with an amount control; extract grooves from audio transients or MIDI items.
- [ ] **Capture MIDI**. Ableton-style capture that infers tempo and loop length (check REAPER 7's retroactive record buffer first).
- [ ] **Envelope Follower**. Use the dynamics of incoming audio to modulate arbitrary FX parameters, with a clear visual representation of the detected envelope.

## Interface improvements

- [ ] **Device strip**. A docked horizontal view of the selected track's FX chain with bypass, wet, key parameters and drag reordering; hosts macro and ModHub controls.
- [ ] **Remote Controls pages**. Bitwig-style pages of 8 parameters per FX, with sensible defaults and a controller that follows the selected track.

## Extending existing plugins

- [ ] ModHub: scene morphing; MIDI sources (keytrack, velocity, aftertouch, note-retriggered ADSR); envelope follower fed from another track.
- [ ] CurveShaper: several curves or targets per instance; tempo-synced retrigger from MIDI notes.
- [ ] Shared library for the routing and parameter-link code used by DynEQ, ModHub, Rack Manager and the Modulation Inspector.

## Not planned

- A separate macro controller. Rack Manager's macros cover it, with or without a rack.
- Session/clip launching (Playtime 2 covers it).
- Bitwig Grid-style modular.
- Polyphonic per-voice modulation.

Suggested order: Note FX with project scale, Device strip.
