# Shared code

What the compiled plugins have in common. Each plugin adds the `.cpp` files it needs to its own `CMakeLists.txt`.

| File | What it's for |
| --- | --- |
| `Theme.h`, `Controls.h` | The look, and the sliders, switches and buttons |
| `Spectrum.h` | How loud each frequency of a sound is, from the audio thread to a picture |
| `Picker` | The searchable list of effects and parameters |
| `RangeList` | The list of parameters a plugin moves, each with a range and curve |
| `Range.h`, `Blocks.h` | The maths behind ranges, curves and blocks. No JUCE or REAPER |
| `ReaperChain` | Finds the plugin in REAPER, and reads and links the parameters of the effects beside it |
| `ReaperLink` | `ReaperChain`, plus sidechains and REAPER's undo. What a new plugin should start from |
| `LinkSet.h` | Keeps the links in step with a plugin's own list, through edits, undo and copied tracks |
| `Scale.h`, `ProjectKey` | The project's key, which Note FX and Chord Pads share |
| `Song.h`, `ProjectSong` | The song's chords and scales, from its two tracks. It includes the project's key, so a MIDI plugin should start from this |
| `Chords.h` | Chords: their notes, names and voicings, for Chord Pads and Rhythm Patterns |
| `MidiItems` | Lets a MIDI plugin write what it plays into the selected items |
| `MidiEvents.h` | Replaces the notes in REAPER's list of a take's MIDI, and keeps the rest. No JUCE or REAPER |
| `Beat.h` | Going from beat to beat without getting stuck, and refusing nonsense from the host |
| `Denormals.h` | For tests: rounds very small numbers to 0, as audio threads do |
| `SavePrompt` | Asks for a name to save under |
| `Reaper.h`, `ReaperChainApi.h` | REAPER's functions, for `.cpp` files that call them directly |

Rack Manager builds on `ReaperChain` directly, because it also moves effects around and links their on/off and wet controls.
