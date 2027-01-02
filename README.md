# REAPER plugins

This repository is a growing collection of plugins designed for [REAPER](https://www.reaper.fm/). It includes JSFX with companion ReaScripts and compiled VST3 effects.

| Plugin | Format | What it does |
| --- | --- | --- |
| [ModHub](compiled/ModHub/README.md) | VST3 | Moves the controls of other effects with up to eight LFOs, curves, steps, envelopes, followers, notes, knobs and pads. Modulators can also move each other, on a routing view you draw wires on. Has rhythmic gates, and 16 scenes to switch or blend. |
| [CurveShaper](compiled/CurveShaper/README.md) | VST3 | Up to four curves you draw, moving the controls of effects on this track or others, or shaping the volume. They run with the song, or start on a note, a controller or a sound. |
| [Rack Manager](compiled/RackManager/README.md) | VST3 | Switch the effects in a chain on and off with blocks on a looping grid, switch between patterns, place one-off changes on a song timeline, switch or blend parallel effect chains, control many parameters from eight macros, and pack it all into a container you can save and reuse. Early version. |
| [Note FX](compiled/NoteFX/README.md) | VST3 | Chance, chord, arpeggio, scale, strum and echo in one plugin, with a key shared by the whole project and an action that keeps the MIDI editor in it. |
| [Chord Pads](compiled/ChordPads/README.md) | VST3 | Any chord on any key, with suggestions for the next one, inversions that keep your hands still, eight sets per song, and writing the chords to the track. Early version. |
| [Rhythm Patterns](compiled/RhythmPatterns/README.md) | VST3 | Turns a held note into bass lines, plucks and sequences, or a held chord into strumming, picking and keyboard parts, with a library, guitar fingering, fills and writing to the track. Early version. |
| [MIDI Writer](compiled/MidiWriter/README.md) | VST3 and action | Writes the MIDI that any chain of effects makes into the item, without recording. Previews it, keeps your own notes, writes again after a change, and clears. Early version. |
| [Chords and Scales](docs/ChordsAndScales.md) | ReaImGui script | One chord and scale track for the song, which Note FX, Chord Pads, Rhythm Patterns and the MIDI editor follow. Finds the chords in your MIDI and the scales that suit them. Early version. |
| [Groove Pool](compiled/GroovePool/README.md) | VST3 | Swing and feel for MIDI as it plays, without changing the items. Applies to a whole part or chosen notes, takes grooves from notes or audio, and shares them across the project. |
| [Envelope Follower](compiled/EnvelopeFollower/README.md) | VST3 | Moves the controls of other effects with the sound of its own track or any other, and shows the envelope it follows. Early version. |
| [DynEQ 2](compiled/DynEQ/README.md) | VST3 | An eight-band EQ whose bands move with sound: the track itself, or up to four others you choose in the plugin. Shows a live spectrum, and can find where two tracks clash and make room. Replaces the older [DynEQ](docs/DynEQ.md) JSFX and scripts. |
| [Sidechain Manager](docs/SidechainManager.md) | Lua ReaScripts | Connects a trigger track to the sidechain of any plugin, including inside racks: it makes the send, sets the channels and plugin pins, and switches the plugin over where it can. Lists, meters and repairs every sidechain in a project. Early version. |
| [Device Strip](docs/DeviceStrip.md) | ReaImGui script | The selected track's effects side by side, docked, with named pages of eight controls for a mouse or a MIDI controller. Drag to reorder, in and out of containers. Early version. |
| [Capture MIDI](docs/CaptureMIDI.md) | ReaImGui script | Gets back what you just played when nothing was recording, and works out its tempo, bar and loop length. One key, or a window to adjust it first. Early version. |
| [Envelope Editor](docs/EnvelopeEditor.md) | ReaImGui script | One large window for drawing any envelope of any track, over its notes or sound: points and bezier handles, freehand, sections to move and copy, shapes that follow the tempo, and scaling, smoothing or silencing a whole section. Early version. |
| [Chain Editor](docs/ChainEditor.md) | ReaImGui script and JSFX | Finds any plugin or saved chain in a few letters, and shows the track's effects as connected nodes: drag to add, reorder, replace or run in parallel, split the sound into bands with effects of their own, try plugins before keeping them, and see the level between steps. Runs across or down. Early version. |
| [Band Splitter](compiled/BandSplitter/README.md) | VST3 and JSFX | Splits the sound into 2 to 4 bands for the Chain Editor's Multiband. Early version. |
| [MIDI Library](docs/MIDILibrary.md) | ReaImGui scripts and JSFX | Finds MIDI files by name, tag, key or chords, plays them in the project's tempo and key, and drags them into the song. Saves your own MIDI with tags, and comes with a starter library of progressions, bass lines, melodies and drums. Early version. |
| [Song Library](docs/SongLibrary.md) | ReaImGui script | Loads the chords of existing songs, imported from iReal Pro links, in any key. Sets the tempo, makes regions and scales, and adds a band to play over, with your own instruments for each style. Early version. |
| [Chord Display](docs/ChordDisplay.md) | ReaImGui script | The chord and scale of the moment in large type, with the next chord, on a keyboard, guitar or bass. Early version. |
| [Modulation Inspector](docs/ModulationInspector.md) | Lua ReaScript | Lists every parameter driven by an LFO, audio, a link, MIDI, Rack Manager, ModHub or CurveShaper across the project, and switches, edits or removes each one. Early version. |

Each guide covers installation, a first setup and how the plugin works. For JSFX and ReaScripts, open **Options → Show REAPER resource path** to locate the `Effects` and `Scripts` folders. Install VST3 bundles in a VST scan path configured in REAPER.

To build, test or change them, see the [development guide](docs/Development.md).
