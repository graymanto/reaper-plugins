# Working in this repository

Plugins and windows for REAPER that fill the gaps between it and DAWs such as Bitwig and Ableton. `ROADMAP.md` is the list of work, and `README.md` lists what exists.

Read [docs/Development.md](docs/Development.md) before building or changing anything. It holds what we measured about REAPER, JUCE and ReaImGui, the mistakes already made once, and how to test in REAPER. Read `docs/RackManager.md` before working on Rack Manager.

## How we work

1. Take one roadmap item at a time, on a branch of its own. Look at how the nearest existing plugin does it first.
2. Build to the whole of the roadmap's description. Don't quietly narrow it: Rhythm Patterns was once built for chords only, and had to be widened. When reworking a plugin, list what the old one could do, and keep it or say what goes.
3. Decide small things yourself and mention them. Ask only when the answer changes what gets built.
4. Measure how REAPER behaves before designing around it. Write what you learn in `docs/Development.md`.
5. Test the logic by itself, then the real thing in REAPER, and look at pictures of every window state.
6. Update the guide, the table in `README.md`, and `ROADMAP.md`. Link the guide there when an item ships, and bump the version.
7. Add a line to `tests/tools/menu.txt` for each new window or action, but not for effects plugins, and run `menu.sh`. It puts them in the Extensions > User menu and on the User toolbars.
8. Install it in REAPER, commit on the branch, and say what was and wasn't tested. The user tries it, then asks for the merge. Merge and push only when asked.

## What good looks like

- Every window looks as finished as CurveShaper: the shared dark look, drawn controls, no stock widgets, text that fits, an empty state that says what to do, and a tooltip on each control. Check it small, large, empty, full and switched off.
- Things that are rarely needed stay out of the way.
- One undo step per action, with a name a person would recognise. Undo and redo must restore both the project and what the window shows, also inside an FX container.
- It works on a Mac and on Windows: Cmd on one is Ctrl on the other.
- Nothing is lost without asking: no overwritten files, no removed sends or effects that the user made.
- Saved projects keep opening. Only ever add plugin parameters at the end, and never change a plugin's codes or name.
- Guides and window text are plain and short. Explain what it does for the player, state limits honestly, and avoid internal terms.

## Choosing the form

- **VST3** (JUCE 8, C++20, `compiled/<Name>/`): anything that processes sound or MIDI, or moves parameters in time with the song.
- **Lua and ReaImGui** (`Scripts/Grayman/`): windows about the project or the selected track.
- **JSFX** (`Effects/Grayman/`): small helpers only.

## Commands

```sh
tests/tools/test.sh [Envelope ...]       # the Lua tests, by themselves and in REAPER
tests/tools/build.sh [RackManager ...]   # builds VST3s and runs their tests
tests/tools/install.sh [RackManager ...] # copies scripts to REAPER, and the named VST3s, which restarts it
tests/tools/menu.sh [--check]            # fills the User menu and toolbars from menu.txt, which restarts REAPER
tests/tools/run.sh [--tab] file.lua      # runs Lua in REAPER and prints what it says
tests/tools/window.sh open|do|close      # drives a ReaImGui window with a simulated mouse
```

The user may be working in REAPER. Look at what is open before you touch it, work in a new project tab, and never discard their project: save a copy first. Restarting REAPER loses their undo history.

`design/RackManager` is private reference material, so never commit it.
