# MIDI Library v0.1.1

Finds, plays, tags and saves MIDI files. It reads the notes, so it knows the key, chords, length and kind of each file. You hear files in your project's tempo and key, and drag them into the song.

## Install

Copy these from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder: `MIDI_Library.lua`, `Save_to_MIDI_Library.lua`, `MIDI_lib.lua`, `MIDI_starter.lua`, `MIDI_place.lua`, `Library_lib.lua`, `Browser_lib.lua`, `Key_lib.lua`, `Song_lib.lua`, `Harmony_lib.lua`, `Suite_ui.lua` and `Toggle_lib.lua`. Copy `Preview_Drums.jsfx` from `Effects/Grayman` into `Effects/Grayman`. Load `MIDI_Library.lua` and `Save_to_MIDI_Library.lua` in the Actions window.

It needs ReaImGui 0.9 or newer, from ReaPack, and the SWS extension to play files.

## Your files

It covers three places:

- **My library**, the `MIDI Library` folder in REAPER's resource folder. The starter library and everything you save go here.
- **SampleLib's folders**, if you use SampleLib.
- **Any folder you add** with **Folders > Add a folder...**

Your own files are only read, never changed. Tags, favourites and the like are kept separately, and go by the notes in a file, so they stay when you move or rename it.

**The same part is listed once.** A progression that comes in twelve keys is one row marked *x12*. Right-click and choose **In 12 files** to see where they are.

**Files in iCloud** are listed by name, and stay there until you ask for them. Click one to bring it down, or use **Bring down** above the list for everything shown.

## The starter library

It is made the first time you open the window: 304 files, all in C major or A minor, so parts in the same mode fit together.

- **Progressions:** common ones in major and minor, modes, and sevenths. The names are the chords.
- **Sets**, by genre: chords and bass, with a melody or an arpeggio, that belong together. Search for `Rainy Window` to see all the parts of that set.
- **Drums**, by genre, on General MIDI notes.

To get back files that you deleted, use **Folders > Make the starter library again**.

## Finding

Type a name, tag, genre, kind, key or tempo, such as `deep bass`, `a minor` or `124bpm`. Small slips are forgiven.

**Type chords** to find a progression, such as `vi IV I V`. It finds it in any key, wherever the loop starts, and in a minor key too: `i bVI bIII bVII` is the same loop.

## Hearing

| Key | Does |
| --- | --- |
| Up and down | Choose a file. With **Auto** on, it plays |
| Space | Play or stop |
| Enter | Insert |
| F | Favourite |
| T | Tags |
| Escape | Stop |

- **Choose several** with Cmd-click (Ctrl on Windows) or Shift-click, and they play together. That is how to hear a whole set.
- While the song runs, a file starts on the next bar and stays in time.
- **Parts** and **Drums** choose what you hear them through: the preview instrument, the selected track, or any track with an instrument. The preview instrument starts as ReaSynth, and a small built-in drum machine for drums. **Change the preview instrument...** offers all your instruments and saved chains, and its settings are kept.
- **Fit to** moves everything but drums into the project's key. This is the same key that [Note FX](../compiled/NoteFX/README.md) uses, and you can set it here. If the song has a [Scales track](ChordsAndScales.md), it is the scale at the edit cursor. **Shift** moves it further.

The preview instrument sits on a track called *MIDI preview*, which is added when you first need it and removed when you close the window. If you put something on that track, it stays.

## Using

- **Drag** files into the arrange view: onto a track, or below the tracks for new ones. New tracks get the preview instrument you heard.
- **Insert** puts them on the selected track, from the start of the bar with the edit cursor.
- Several files dropped on a track go one after another. Dropped below the tracks, each gets its own.
- A file with several parts shows a button for each. Click some to hear and insert only those. **Split tracks** gives each part its own track.

## Saving

Select MIDI items in the arrange view, or notes in the MIDI editor, and use **Save selected MIDI** or the action. Give it a name and tags. `folder/name` sorts it into a folder. Loops are saved as they sound, and the project's tempo and key are saved too.

## Sorting

Right-click one file or several:

- **Tags**, **Kind** and **Genre**. Kind and genre are worked out for you, and you can correct them.
- **Move to a folder...** for files in your own library. For others it is **Copy to my library...**
- **Split into files**, for a file with several parts.

## Limits

- The key is a judgement when neither the file nor its name says it. It is right or the relative key most of the time.
- A file's own tempo changes are ignored. Program changes are left out when you insert, so that they can't change your instrument.
- Files in iCloud are recognised on a Mac only. On Windows it doesn't notice when a file it knows has changed.

## For developers

`lua tests/MIDI_test.lua` checks reading, writing, keys, chords and every starter file. `lua tests/Library_test.lua` checks searching. Run that one as an action in REAPER to test playing, inserting and saving too, in a project tab of its own.
