# Roadmap

Ideas for further plugins, aimed at the gaps between REAPER and DAWs such as Bitwig and Ableton. We work through them in turn. Tick an item when it ships and link its guide.

The plugins share one pattern: a processing piece (JSFX, VST3 or CLAP) paired with a manager that does the routing, pin and parameter-link plumbing REAPER makes awkward. Every plugin should look as polished as CurveShaper; building as VST3/CLAP for a better interface is fine.

## New plugins

- [ ] **Rack Manager** (in progress). Ableton Rack / Bitwig container equivalent on REAPER 7 FX containers: 8–16 macros, each driving many parameters with per-target range and curve; a chain selector that switches or crossfades parallel chains by key, velocity or value; presets that keep their mappings. Includes an Infiltrator-style step sequencer that switches the rack's effects on and off (compare ModHub's FX Grid). The sequencer, 16 patterns, a song timeline, 8 macros, the "Build rack" button and up to 8 parallel chains to switch or blend work in version 0.6; presets that keep their mappings are next. Choosing chains by key or velocity is left out unless it's needed. See the [guide](compiled/RackManager/README.md) and the [design and test results](docs/RackManager.md).
- [ ] **Sidechain Manager for any plugin**. Generalise the DynEQ sidechain routing (`DynEQ_lib.lua`) to ReaComp, ReaGate and third-party plugins: detect sidechain pins, create the send, set channel counts and pin mappings.
- [ ] **Modulation Inspector**. A project-wide list of every parameter modulation and link (source → target) with enable, edit and remove.
- [ ] **Note FX suite**. Arpeggiator (step patterns, ratchets, gate/velocity lanes), chord, strum, scale quantize, note echo, and per-note probability, occurrence and repeat.
- [ ] **Project scale / key awareness**. Project key and scale in extstate; a JSFX that constrains MIDI to it; MIDI editor key snap kept in sync; Note FX read the same scale.
- [ ] **Non-destructive Groove Pool**. Live swing and timing/velocity templates with an amount control; extract grooves from audio transients or MIDI items.
- [ ] **Capture MIDI**. Ableton-style capture that infers tempo and loop length (check REAPER 7's retroactive record buffer first).
- [ ] **Envelope Follower**. Use the dynamics of incoming audio to modulate arbitrary FX parameters, with a clear visual representation of the detected envelope.
- [ ] **Macro controller**. A collection of assignable knobs controlling multiple parameters across the FX chain, with independent ranges and response curves. Similar to Ableton's rack macros.

## Interface improvements

- [ ] **Device strip**. A docked horizontal view of the selected track's FX chain with bypass, wet, key parameters and drag reordering; hosts macro and ModHub controls.
- [ ] **Remote Controls pages**. Bitwig-style pages of 8 parameters per FX, with sensible defaults and a controller that follows the selected track.

## Extending existing plugins

- [ ] ModHub: scene morphing; MIDI sources (keytrack, velocity, aftertouch, note-retriggered ADSR); envelope follower fed from another track.
- [ ] CurveShaper: several curves or targets per instance; tempo-synced retrigger from MIDI notes.
- [ ] Shared library for the routing and parameter-link code used by DynEQ, ModHub, Rack Manager and the Modulation Inspector.

## Not planned

- Session/clip launching (Playtime 2 covers it).
- Bitwig Grid-style modular.
- Polyphonic per-voice modulation.

Suggested order: Rack Manager (requested first), then Sidechain Manager, Modulation Inspector, Note FX with project scale, Device strip.
