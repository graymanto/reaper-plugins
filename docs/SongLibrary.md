# Song Library v0.3

Loads the chords of an existing song, such as a jazz standard, into your project. It sets the tempo, makes a region for each section, works out the scales, and can add a piano, a bass and drums that play along. Then improvise over it, or build your own version.

It brings no songs of its own. You import them from iReal Pro links, which people share for most standards.

## Install

Copy these from `Scripts/Grayman` into one folder in REAPER's `Scripts` folder: `Song_Library.lua`, `Songbook_lib.lua`, `iReal_lib.lua`, `Backing_lib.lua`, `Bands_lib.lua`, `Song_lib.lua`, `Harmony_lib.lua`, `Key_lib.lua`, `Suite_ui.lua` and `Toggle_lib.lua`. Load `Song_Library.lua` in the Actions window. It needs ReaImGui 0.9 or newer, from ReaPack.

For the players, also install [Rhythm Patterns](../compiled/RhythmPatterns/README.md), and copy `Preview_Drums.jsfx`, `Preview_Instrument.jsfx` and `Note_Map.jsfx` from `Effects/Grayman` into `Effects/Grayman`.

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

**Chords** and **Bass** are Rhythm Patterns following the Chords track, so they play whatever you change the chords to. The pattern goes by the style: swing, ballad, waltz, bossa nova, latin, funk or pop. Open Rhythm Patterns on the track to choose another. **Drums** is a looped item that you can edit.

The bass outlines each chord. It doesn't lead into the next one as a real player would.

## Bands

A band is the sounds of the piano, the bass and the drums. At first there is only **Basic**, three plain instruments that work on every computer. Make your own from the instruments you have:

1. Load a song, and put the instruments you like on the players' tracks, in place of the ones there. Keep Rhythm Patterns before them.
2. Press **Bands**, type a name, and press **Save as a band**.
3. Light up the styles it should play. **Others** makes it the one for every style that no other band has.

From then on, each song gets the band for its style. To choose one yourself, use the **Band** menu above **Load**.

- **Octaves.** Some instruments expect their notes in another octave. Many basses are silent below their own low E, an octave above where a real bass plays it. Saving a band tries a few notes, and moves the piano or the bass by octaves until they can be heard. If one sounds too low or too high to you, press **-** or **+** next to it under **In this project**.
- **Drum notes.** Most drum instruments have the kick, the snare and so on at the same notes. For one that doesn't, press **Drum notes**. Step through the notes with **-** and **+**, which play each one, or click the note and press a key on your MIDI keyboard. A drum that the kit doesn't have can be switched off, below note 0. **Set them all** goes back to the usual notes, or copies another band's.
- **Levels.** Saving a band evens out its levels. It listens to the first bars without playing them, and sets the three faders so that nothing is too loud, whatever the instruments are like. For levels of your own, move the faders afterwards, and choose **More > Save the project's sounds in it**. **Balance** checks the octaves and levels again at any time.
- **Limiter.** Loading a song into an empty project puts REAPER's ReaLimit on the master, unless it has a limiter. It does nothing until the sound would clip. Switch it off in the **Band** menu.
- **Your changes stay.** If you put another instrument on a player's track, loading a song leaves it alone. **Use it here** replaces it. Changes inside the same instrument, such as another preset, are not noticed, so save them in the band before you load a song of another style.
- Octaves, drum notes and balancing are kept in the band at once, if its sounds are on the track. Undo changes the project back, but not the band.
- Bands are kept on your computer. They only hold the settings, so they need the same plugins.

To see the chords while you play, press **Display** for the [Chord Display](ChordDisplay.md).

## Limits

- The chart shows what most songs use. Rare chords become the closest kind that Chords and Scales has.
- Repeats, endings, D.C., D.S., codas and Fine are followed. Instructions written in words, such as "solos on the blues", are shown but not followed.
- Scales are suggestions, worked out from the chords.
- Undo also brings back the project's key, but only while the window is open.
