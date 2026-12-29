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

## Extending existing plugins

- [ ] ModHub: scene morphing; MIDI sources (keytrack, velocity, aftertouch, note-retriggered ADSR); envelope follower fed from another track.
- [ ] CurveShaper: several curves or targets per instance; tempo-synced retrigger from MIDI notes.
- [ ] Shared library for the routing and parameter-link code used by DynEQ, ModHub, Rack Manager and the Modulation Inspector. Started: `compiled/Shared/ReaperLink.cpp`, used by Envelope Follower.

## Not planned

- A separate macro controller. Rack Manager's macros cover it, with or without a rack.
- Session/clip launching (Playtime 2 covers it).
- Bitwig Grid-style modular.
- Polyphonic per-voice modulation.

Next: Extending existing plugins, starting with ModHub.
