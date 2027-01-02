# Song Library v0.1

Loads the chords of an existing song, such as a jazz standard, into your project. It sets the tempo, makes a region for each section, works out the scales, and can add a piano, a bass and drums that play along. Then improvise over it, or build your own version.

It brings no songs of its own. You import them from iReal Pro links, which people share for most standards.

## Install

Copy these from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder: `Song_Library.lua`, `Songbook_lib.lua`, `iReal_lib.lua`, `Backing_lib.lua`, `Song_lib.lua`, `Harmony_lib.lua`, `Key_lib.lua`, `Suite_ui.lua` and `Toggle_lib.lua`. Load `Song_Library.lua` in the Actions window. It needs ReaImGui 0.9 or newer, from ReaPack.

For the players, also install [Rhythm Patterns](../compiled/RhythmPatterns/README.md), and copy `Preview_Drums.jsfx` from `Effects/Grayman` into `Effects/Grayman`.

You can also open it with **Songs** in [Chords and Scales](ChordsAndScales.md).

## Adding songs

Songs are shared as links that begin with `irealb://`. One link can hold a whole playlist. Do one of these:

- **Copy the address of a page** that has such links, such as a page on the iReal Pro forum, and choose **Add songs > Paste links, or the address of a page**.
- **Copy the links** themselves, and paste them the same way.
- **Save the page or a text** as a file, and choose it or drop it on the window.

Songs you already have are left out. They are kept in `Data/GraymanSongs` in REAPER's resource folder, on your computer only. **Add songs** also removes a playlist, and can put back what you last removed until you close the window.

## Finding

Type part of a title, composer, style or key, in any order, such as `ballad ellington`. **Style**, **Key** and the third menu narrow the list to favourites or one playlist. **Recent** lists what you loaded last.

Click the star to make a song a favourite. Right-click a song for more.

## Loading

Choose a song, set it up below the chart, and press **Load**.

| Control | Does |
| --- | --- |
| Key, - and + | Moves the song to another key. The chart shows it straight away |
| BPM | The tempo. iReal Pro songs often have none, so it starts at what suits the style |
| Choruses | How often the whole form is played. An intro comes once, and an ending after the last |
| Scale per key | One scale for each key the song passes through. **Scale per chord** gives each chord its own, as a soloist might choose |
| Tempo and time | Sets the project's tempo and time signature. Starts off if the project has other items, because they could move |
| Regions | A region for each section |
| Chords, Bass, Drums | The players, each on a track of its own |
| At the start | Where the song goes: the start, the edit cursor, or the place of the last one |

Loading is one undo step. A song takes the place of the one loaded before it. The line beside **Load** says so, and says in amber when chords or scales of your own would be replaced. Your settings for a song are remembered.

Once it is loaded, the chart lights up the bar that is playing. Click a bar to go there.

| Key | Does |
| --- | --- |
| Up and down | Choose a song |
| Enter | Load it |
| Space | Play or stop |
| Cmd+F (Ctrl on Windows) | Search |

## The players

**Chords** and **Bass** are Rhythm Patterns following the Chords track, so they play whatever you change the chords to. The pattern goes by the style: swing, ballad, waltz, bossa nova, latin, funk or straight. Open Rhythm Patterns on the track to choose another. **Drums** is a looped item that you can edit.

They play through the preview instruments you chose in the [MIDI Library](MIDILibrary.md), or else ReaSynth and a small drum machine. Put your own instrument on the track instead, and it stays there for the next song. Your pattern stays too, until you load a song in another style.

The bass outlines each chord. It doesn't lead into the next one as a real player would.

## Limits

- The chart shows what most songs use. Rare chords become the closest kind that Chords and Scales has.
- Repeats, endings, D.C., D.S., codas and Fine are followed. Instructions written in words, such as "solos on the blues", are shown but not followed.
- Scales are suggestions, worked out from the chords.
- Undo also brings back the project's key, but only while the window is open.
