-- @noindex
-- The starter library: common progressions, and sets of parts written to play together. Made from the recipes below.
-- Load with: local starter = dofile(script_dir .. "MIDI_starter.lua")(MIDI_lib)
-- Everything tonal is in C major or A minor, so any part fits any other in the same mode. Plain Lua.
return function(M)
local S = { VERSION = 1 }
local floor, abs, max, min = math.floor, math.abs, math.max, math.min

-- ----------------------------------------------------------------- recipes ---

-- Progressions on their own: { folder, minor key?, { numerals, tags... } }. One bar a chord, or name:beats.
local PLAIN = {
  { "Major", false,
    { "I V vi IV", "pop", "uplifting" }, { "I vi IV V", "pop", "retro" }, { "I IV V IV", "rock", "simple" },
    { "I IV vi V", "pop", "bright" }, { "IV I V vi", "pop", "open" }, { "I iii IV V", "pop", "hopeful" }, { "I ii IV V", "pop", "building" },
    { "IV V iii vi", "pop", "yearning" }, { "I V ii IV", "rock", "warm" }, { "I IV I V", "folk", "simple" }, { "ii IV I V", "pop", "moving" },
    { "I V vi iii IV I IV V", "classical", "canon" }, { "I bVII IV I", "rock", "anthem" }, { "I iii vi IV", "pop", "gentle" }, { "IV iv I I", "pop", "bittersweet" },
    { "I III IV iv", "rock", "bittersweet" }, { "I I IV I V IV I V", "blues", "twelve feel" }, { "I bVI bVII I", "cinematic", "heroic" } },
  { "Minor", true,
    { "i bVI bIII bVII", "pop", "epic", "emotional" }, { "i bVII bVI V", "latin", "dramatic" }, { "i bVII bVI bVII", "rock", "driving" }, { "i iv bVII bIII", "pop", "flowing" },
    { "i iv v i", "ambient", "dark" }, { "i bVI bVII i", "cinematic", "determined" }, { "i bIII bVII iv", "electronic", "restless" }, { "i bIII iv bVI", "electronic", "tense" },
    { "i v bVI bVII", "electronic", "rising" }, { "bVI bVII i i", "electronic", "uplifting" }, { "i iv bVI V", "cinematic", "sad" }, { "i bVI iv V", "cinematic", "serious" },
    { "i bII bVII i", "electronic", "dark" }, { "bVI i bVII v", "electronic", "deep" }, { "i i iv bVI", "ambient", "slow" }, { "iv i V i", "cinematic", "mournful" },
    { "i bVII iv bVI", "electronic", "wide" }, { "i V bVII IV bVI bIII iv V", "rock", "descending" } },
  { "Modes", true,
    { "i IV i IV", "dorian", "groove" }, { "i ii bIII IV", "dorian", "rising" }, { "i bVII IV i", "dorian", "folk" }, { "i bII i bII", "phrygian", "dark" },
    { "i bII bIII bII", "phrygian", "spanish" }, { "i bVI bII V", "phrygian", "dramatic" } },
  { "Modes", false,
    { "I bVII I IV", "mixolydian", "relaxed" }, { "I II I II", "lydian", "dreamy" }, { "I II vi V", "lydian", "floating" }, { "I bVII bIII IV", "mixolydian", "bold" } },
  { "Sevenths", false,
    { "Imaj7 vi7 ii7 V7", "jazz", "classic" }, { "ii7 V7 Imaj7 Imaj7", "jazz", "classic" }, { "iii7 vi7 ii7 V7", "jazz", "turnaround" }, { "Imaj9 IVmaj9", "neo soul", "warm" },
    { "IVmaj7 iii7 ii7 Imaj7", "neo soul", "falling" }, { "IVmaj7 V6 iii7 vi7", "city pop", "bright" }, { "Imaj7 III7 vi7 I9", "soul", "sweet" }, { "ii9 V13 Imaj9 vi9", "neo soul", "smooth" },
    { "Imaj7 iv6 Imaj7 iv6", "lofi", "nostalgic" }, { "I7 IV7 I7 I7 IV7 IV7 I7 I7 V7 IV7 I7 V7", "blues", "twelve bar" }, { "Imaj7 bIIImaj7 bVImaj7 bIImaj7", "jazz", "outside" } },
  { "Sevenths", true,
    { "i7 iv7 bVII7 bIIImaj7", "jazz", "flowing" }, { "iim7b5 V7 i7 i7", "jazz", "classic" }, { "i9 iv9", "house", "deep" }, { "i7 bVImaj7 bIIImaj7 bVII7", "neo soul", "smooth" },
    { "iv9 v7 i9 i9", "house", "late" }, { "i7 IV9", "funk", "groove" }, { "bVImaj7 v7 i7 i7", "lofi", "nostalgic" }, { "i7 bVII7 bVImaj7 V7#5", "soul", "falling" } },
}

-- Sets. chords, bass and arp: sixteen steps a bar, repeated over the progression.
--   chords: x plays the chord, X louder, - holds, . rests
--   bass: r root, o octave, f fifth, t third, s seventh, a a step below the next root, uppercase louder. "walk" writes a walking line.
--   arp: 1 to 9 up through the chord
--   melody: 1 to 9 up the scale, u v w for the 7th, 6th and 5th below. On the beat it leans to the chord. Two bars, answered by two more.
-- drums: { name, lane = pattern }, sixteen steps a bar, X loud, x normal, o quiet.
local GENRES = {
  { "House", tempo = 124, sets = {
      { "Night Drive", "i bVII bVI bVII", chords = "..x-..x-..x-..x-", bass = "r..r..r...r.o.r.", melody = "5--3..5-6--5..3-2--1..2-3---....", tags = "driving" },
      { "Warehouse", "i7 i7 iv7 bVImaj7", chords = "x-....x-..x-....", bass = "R.o.r.o.R.o.r.oa", arp = "1.3.2.4.1.3.2.4.", tags = "classic" },
      { "Sunroof", "Imaj7 iii7 vi7 IVmaj7", chords = "x-.x-..x-.x-..x-", bass = "r-..r-.r..o-..f-", melody = "3-5-..6-5-3-..2-1-2-..3-5-------", tags = "uplifting" },
      { "Piano Room", "vi IV I V", chords = "X-.x-.X-..x-X-..", bass = "r...r...r...r.f.", melody = "8---7-5---3-5---6---5-3-2-------", tags = "uplifting" } },
    drums = {
      { "Four Floor", k = "X...X...X...X...", c = "....X.......X...", o = "..x...x...x...x.", h = "x.o.x.o.x.o.x.o." },
      { "Jackin", k = "X...X...X...X..o", c = "....X.......X..o", o = "..x...x...x...x.", h = "xoxoxoxoxoxoxoxo", p = "...x..x....x..x." },
      { "Shaker Top", k = "X...X...X...X...", c = "....X.......X...", o = "..X...X...X...X.", q = "xoxxxoxxxoxxxoxx" },
      { "Rolling Percussion", k = "X...X...X...X...", s = "....x.......x...", g = "x..x..x...x.x...", l = "..x......x.....x", h = "..x...x...x...x." } } },
  { "Deep House", tempo = 121, swing = .14, sets = {
      { "Low Tide", "i9 iv9", chords = "x--...x-....x-..", bass = "r--..r.o..r-..f.", melody = "5-----4-3-------1-----3-2-------", tags = "deep" },
      { "Velvet", "i9 bVImaj7 iv9 v7", chords = "...x--....x-....", bass = "r-....r-..f-r-..", arp = "1..3..5..2..4..3", tags = "smooth" },
      { "After Hours", "iv9 v7 i9 i9", chords = "x-..x-....x---..", bass = "r..r-...o..r-..a", melody = "8--7--5-----4-5-3--4--3-1-------", tags = "late" } },
    drums = {
      { "Soft Kick", k = "X...X...X...X...", c = "....x.......x...", o = "..x...x...x...x.", h = "o.ooo.ooo.ooo.oo" },
      { "Rim Shuffle", k = "X...X...X...X...", p = "...x..x..x....x.", o = "..x...x...x...x.", q = "oxoxoxoxoxoxoxox" },
      { "Conga Night", k = "X...X...X...X...", c = "....x.......x...", g = "..x..x....x..x..", l = "x......x........", h = "..x...x...x...x." } } },
  { "Techno", tempo = 134, sets = {
      { "Tunnel", "i i i bII", chords = "x..x..x...x..x..", bass = "..r...r...r...r.", arp = "1.1.2.1.3.1.2.1.", tags = "dark" },
      { "Machine Room", "i5 i5 bVI5 bVII5", chords = "..x-....x-......", bass = "r.rrr.rrr.rrr.rr", arp = "1321132113211351", tags = "driving" },
      { "Signal", "i i iv i", chords = "x-..............", bass = "R..r..r.R..r..o.", melody = "1..1..3...1..5..1..1..3...2..u..", tags = "hypnotic" } },
    drums = {
      { "Straight", k = "X...X...X...X...", o = "..X...X...X...X.", h = "xxxxxxxxxxxxxxxx", c = "....x.......x..." },
      { "Rumble", k = "XooxXooxXooxXoox", o = "..x...x...x...x.", d = "..............x." },
      { "Broken", k = "X..X..X...X..X..", c = "....X.......X...", h = "x.xxx.xxx.xxx.xx", d = "......x........x" },
      { "Ride Peak", k = "X...X...X...X...", r = "..X...X...X...X.", h = "xoxoxoxoxoxoxoxo", c = "....X.......X..." } } },
  { "Trance", tempo = 138, sets = {
      { "Horizon", "bVI bVII i i", chords = "x..x..x...x..x..", bass = "..r...r...r...r.", arp = "1351351313513513", melody = "5---3---1---3---5-----6-7-------", tags = "uplifting" },
      { "Skyline", "i bVI bIII bVII", chords = "x---------------", bass = ".rrr.rrr.rrr.rrr", arp = "1234543212345432", melody = "8-----7-5-----3-4-----5-3-------", tags = "epic" },
      { "First Light", "vi IV I V", chords = "x-x.x-x.x-x.x-x.", bass = ".rro.rro.rro.rro", arp = "5432543254325432", tags = "bright" } },
    drums = {
      { "Peak", k = "X...X...X...X...", c = "....X.......X...", o = "..X...X...X...X.", h = "x.xxx.xxx.xxx.xx", r = "x.......x......." },
      { "Rolling", k = "X...X...X...X...", s = "....X.......X..o", o = "..X...X...X...X.", r = "x...x...x...x...", q = "xxxxxxxxxxxxxxxx" } } },
  { "Pop", tempo = 112, sets = {
      { "Open Road", "I V vi IV", chords = "x---x---x---x---", bass = "r---r-r-r---r-r-", melody = "3-3-5---5-3-2---1-1-2---3-------", arp = "1-3-5-3-1-3-5-3-", tags = "uplifting" },
      { "Postcard", "vi IV I V", chords = "x-----x---x-----", bass = "r-----r---r---f-", melody = "6-5-3-----5-6---8-6-5-----3-----", tags = "emotional" },
      { "Paper Planes", "I iii IV V", chords = "x-x-..x-x-..x-x-", bass = "r-..r-..r-..r-f-", melody = "5-----3-4-5-----6-----5-3-2-----", tags = "bright" },
      { "Neon Heart", "IV V iii vi", chords = "x--x--x---x--x--", bass = "r--r--r---r--o--", melody = "8-7-5---3---5---6-5-3---2---1---", tags = "yearning" } },
    drums = {
      { "Verse", k = "X.......X.x.....", s = "....X.......X...", h = "x.x.x.x.x.x.x.x." },
      { "Chorus", k = "X..x..x.X..x....", s = "....X.......X...", o = "x...x...x...x...", c = "....X.......X..." },
      { "Four Clap", k = "X...X...X...X...", c = "....X.......X...", h = "x.xxx.xxx.xxx.xx" },
      { "Sixteenths", k = "X.....x.X.......", s = "....X..o....X...", h = "xoxoxoxoxoxoxoxo", t = "....x.......x..." } } },
  { "Synthwave", tempo = 100, sets = {
      { "Chrome", "i bVII iv bVI", chords = "x---------------", bass = "r.r.r.r.r.r.r.r.", arp = "1.3.5.3.1.3.5.3.", melody = "5-------3---5---4-------2-------", tags = "nostalgic" },
      { "Coastline", "vi IV I V", chords = "x-------x-------", bass = "r-o-r-o-r-o-r-o-", arp = "5.4.3.2.5.4.3.2.", melody = "8---7---5-------6---5---3-------", tags = "bright" } },
    drums = {
      { "Gated", k = "X.......X.......", s = "....X.......X...", h = "x.x.x.x.x.x.x.x.", e = "..............x." },
      { "Drive", k = "X...X...X...X...", s = "....X.......X...", h = "xoxoxoxoxoxoxoxo", d = ".............xx." } } },
  { "Lo-fi", tempo = 80, swing = .3, lazy = true, sets = {
      { "Rainy Window", "ii9 V13 Imaj9 vi9", chords = "x-----..x-......", bass = "r-----..r-....a-", melody = "5---3-2-..3-----6---5-3-..2-----", tags = "warm" },
      { "Old Tape", "Imaj7 iv6 Imaj7 iv6", chords = "x---....x-..x-..", bass = "r---....f---r-..", melody = "3-----5-..6-5---4-----3-..1-----", tags = "nostalgic" },
      { "Notebook", "bVImaj7 v7 i7 i7", chords = "x--x----..x-----", bass = "r-----r-..f-....", melody = "8-7-5-----3-4-5-3-------..1-3---", tags = "nostalgic" },
      { "Late Bus", "i9 iv9 bVII9 bIIImaj9", chords = "x-------....x---", bass = "r-------..r-o---", arp = "1---3---5---4-3-", tags = "calm" } },
    drums = {
      { "Dusty", k = "X......xX.......", s = "....X.......X...", h = "x.x.x.x.x.x.x.xo" },
      { "Slouch", k = "X..x......X.....", s = "....X.......X..o", h = "x.o.x.o.x.o.x.o." },
      { "Rimshot", k = "X.....x...x.....", p = "....X.......X...", h = "x.xox.x.x.xox.x.", o = "..............x." } } },
  { "Hip Hop", tempo = 90, swing = .2, lazy = true, sets = {
      { "Corner Store", "i7 i7 iv7 i7", chords = "x-..x-....x-....", bass = "R--..r-.r-..o-r-", melody = "5.5.3-..1.3-....4.4.3-..1-......", tags = "gritty" },
      { "Block Party", "i bVI", chords = "x-..............", bass = "R-.r..o-..r-.r..", melody = "1.3.5-..5.4.3-..1.3.6-..5---....", tags = "classic" },
      { "Vinyl Gold", "Imaj7 vi7 ii7 V7", chords = "x-----x-..x-....", bass = "r-..r-..o-..f-..", melody = "3-5-6---5-3-....2-3-5---3-1-....", tags = "soulful" } },
    drums = {
      { "Boom Bap", k = "X......xX.x.....", s = "....X.......X...", h = "x.x.x.x.x.x.x.x." },
      { "Head Nod", k = "X.x.......xX....", s = "....X..o.o..X...", h = "x.x.x.xox.x.x.x.", o = "..............x." },
      { "Bounce", k = "X..x..x...x.....", s = "....X.......X...", h = "xoxoxoxoxoxoxoxo", c = "............X..." } } },
  { "Trap", tempo = 140, half = true, sets = {
      { "Cold Glass", "i i bVI V", chords = "x---------------", bass = "R-----....r---..", melody = "8...7...8...5...3...5...4-......", arp = "1.5.3.5.1.5.3.5.", tags = "dark" },
      { "Tall Shadows", "i bII i bVII", chords = "x-------x-------", bass = "R---....r-..o---", melody = "5-..5-..6-5-3-..2-..2-..3-2-1-..", tags = "menacing" },
      { "Slow Money", "i iv bVI bVII", chords = "x---------------", bass = "R-------..r-..r-", melody = "3---5---8-------7---5---4-------", tags = "melodic" } },
    drums = {
      { "Half Time", k = "X.....x...x.....", s = "........X.......", h = "x.x.x.x.x.x.x.x." },
      { "Rolls", k = "X..x......X..x..", c = "........X.......", h = "x.x.x.xxx.x.xxxx", H = "......x......xx." },
      { "Drill Slide", k = "X.....x....x....", s = "......X.......X.", h = "x..x..x.x..x..x." } } },
  { "Drum & Bass", tempo = 174, sets = {
      { "Undertow", "i bVI", beats = 8, chords = "x---------------", bass = "R-----r-..r---..", melody = "5-------3-------4-------1-------", arp = "1.3.5.3.1.3.5.3.", tags = "deep" },
      { "Glasshouse", "i9 bVImaj7 iv9 bVII9", chords = "x-------........", bass = "r---..r-....f-r-", melody = "8---5-7-----3---5---4-3-----1---", tags = "liquid" },
      { "Pressure", "i i bII i", chords = "x-..............", bass = "R-r-..R-..r-R-..", arp = "1..2..3..1..2..3", tags = "dark" } },
    drums = {
      { "Two Step", k = "X.........X.....", s = "....X.......X...", h = "x.x.x.x.x.x.x.x." },
      { "Amen Style", k = "X.X.......XX....", s = "....X..o.o..X..o", r = "x.x.x.x.x.x.x.x." },
      { "Roller", k = "X.........X.....", s = "....X..o....X.o.", h = "xoxoxoxoxoxoxoxo", o = "......x........." } } },
  { "Garage", tempo = 132, swing = .26, sets = {
      { "Upstairs", "i7 bVImaj7 iv7 v7", chords = "x-.x-.....x-....", bass = "r-....r-..o.r-..", melody = "5-3-..5-....3-4-5-3-..1-........", tags = "bouncy" },
      { "Last Train", "iv9 v7 i9 i9", chords = "..x-..x-....x-..", bass = "R--...r-.r..f-..", melody = "8-..7-5-....3-5-4-..3-1-........", tags = "late" } },
    drums = {
      { "Two Step", k = "X.........x.....", s = "....X.......X...", h = "x.xxx.x.x.xxx.x.", p = ".......x.x......" },
      { "Skippy", k = "X......x..x.....", c = "....X.......X...", h = "..x.x.xx..x.x.xx", o = "..............x." } } },
  { "R&B", tempo = 72, swing = .18, sets = {
      { "Silk", "Imaj9 vi9 ii9 V13", chords = "x-------x---....", bass = "r-----r-..o-r-a-", melody = "5-6-8---6-5-3---2-3-5---3-2-1---", tags = "smooth" },
      { "Candle", "IVmaj9 iii7 vi9 I9", chords = "x-----x---......", bass = "r-----..f-r-....", melody = "8-----7-5---3---6-----5-3-------", tags = "intimate" },
      { "Slow Burn", "i9 iv9 bVImaj7 V7#9", chords = "x---------x-....", bass = "r-----r---o-....", melody = "5---4-3-----1---3---4-5---------", tags = "moody" } },
    drums = {
      { "Slow Jam", k = "X.....x...x.....", c = "....X.......X...", h = "x.xxx.x.x.xxx.x." },
      { "Snap", k = "X..x......x.....", p = "....X.......X...", h = "x.x.x.xxx.x.x.x." } } },
  { "Funk", tempo = 106, swing = .08, sets = {
      { "Streetlight", "i7 IV9", chords = "x..x..x.....x.x.", bass = "R..r..o.r.s.o.r.", melody = "5.5.4.3...1.3...5.5.6.5...3.1...", tags = "groove" },
      { "Strut", "i9 i9 iv9 i9", chords = "....x..x....x..x", bass = "R.r...sor...f.s.", melody = "1.1.3...4.3.1...1.1.3...5-......", tags = "tight" },
      { "Wah", "I9 I9 IV9 I9", chords = ".x.x.x.x.x.xx...", bass = "R...o.r..r.f.o..", melody = "3.5...6.5.3.....3.5...8.6.5.....", tags = "bright" } },
    drums = {
      { "On The One", k = "X.x.......x..x..", s = "....X..o.o..X...", h = "xoxoxoxoxoxoxoxo" },
      { "Ghost Notes", k = "X..x......x.....", s = ".o..X.o..o.oX..o", h = "x.x.x.x.x.x.x.x.", o = "......x........." },
      { "Tight Sixteen", k = "X.....xx..x.....", s = "....X.......X..o", h = "xxxxxxxxxxxxxxxx", b = "x...x...x...x..." } } },
  { "Jazz", tempo = 130, triplet = true, sets = {
      { "Blue Room", "ii7 V7 Imaj7 vi7", chords = "x-....x-........", bass = "walk", melody = "5-6-8---6-5-3---2-3-5---3-------", tags = "swing" },
      { "Minor Mood", "iim7b5 V7 i7 i7", chords = "......x-..x-....", bass = "walk", melody = "8---7-5---4-3---2-3-4-5-3-------", tags = "swing" },
      { "Turnaround", "iii7 vi7 ii7 V7", chords = "x---....x-......", bass = "walk", melody = "5---3-5-6---5---4---2-4-3-------", tags = "classic" },
      { "Twelve Bar", "I7 IV7 I7 I7 IV7 IV7 I7 I7 V7 IV7 I7 V7", chords = "..x-......x-....", bass = "walk", tags = "blues" } },
    drums = {
      { "Swing Ride", r = "X...x.x.X...x.x.", H = "....x.......x...", k = "o...o...o...o..." },
      { "Brushes", s = "x.o.x.o.x.o.x.o.", H = "....x.......x...", k = "x.......o......." },
      { "Bossa", k = "x.....xxx.....xx", p = "x.....x.....x...", h = "x.x.x.x.x.x.x.x.", straight = true } } },
  { "Rock", tempo = 120, sets = {
      { "Garage Door", "I5 bVII5 IV5 I5", chords = "x-x-x-x-x-x-x-x-", bass = "r-r-r-r-r-r-r-r-", melody = "5---5-6-5---3---4---4-5-3-------", tags = "loud" },
      { "Long Way", "i bVII bVI bVII", chords = "x-----x-x---x---", bass = "r-----r-r---r-f-", melody = "8---7---5-------6---5---3-------", tags = "driving" },
      { "Porch", "I IV I V", chords = "x---x-x-..x-x-x-", bass = "r---f---r---f---", melody = "3-5-5---6-5-3---2-3-2---1-------", tags = "folk" } },
    drums = {
      { "Backbeat", k = "X......xX.x.....", s = "....X.......X...", h = "x.x.x.x.x.x.x.x." },
      { "Big Room", k = "X.....x.X.......", s = "....X.......X...", r = "x...x...x...x...", y = "" },
      { "Punk", k = "X...X...X...X...", s = "..X...X...X...X.", h = "x.x.x.x.x.x.x.x." },
      { "Toms", k = "X...x...X...x...", d = "..x...x...x...x.", e = "x...x...x...x...", s = "............X..." } } },
  { "Reggae", tempo = 76, swing = .12, sets = {
      { "Harbour", "I IV V IV", chords = "....x.......x...", bass = "r---..r-t-..f-..", melody = "5-..3-5-....6-5-3-..2-1-........", tags = "sunny" },
      { "Dub Plate", "i7 iv7", chords = "..x...x...x...x.", bass = "R-..r-f-..s-f-r-", melody = "1-....3-..5-....4-....3-..1-....", tags = "dub" } },
    drums = {
      { "One Drop", k = "........X.......", p = "........X.......", h = "x.x.x.x.x.x.x.x." },
      { "Steppers", k = "X...X...X...X...", p = "...x..x....x..x.", h = "x.x.x.x.x.x.x.x." } } },
  { "Afro & Latin", tempo = 108, sets = {
      { "Market Street", "I IV vi V", chords = "x..x..x...x.x...", bass = "r-.r..o-..r-f-..", melody = "5-3-..5-6-5-..3-2-3-..5-3-1-....", tags = "afrobeats" },
      { "Log Fire", "i9 iv9 v7 i9", chords = "x-....x-..x-....", bass = "..r-..r.r-..o.f-", melody = "5---..3-4-5---..3---..1-3-------", tags = "amapiano" },
      { "Terrace", "i bVI bIII bVII", chords = "x..x..x.x..x..x.", bass = "r--r--f-r--r--f-", melody = "5-5-..3-5---6-5-4-4-..2-3-------", tags = "reggaeton" },
      { "Montuno", "i iv V7 i", chords = "x.xx.xx.x.xx.xx.", bass = "...r..f-...r..o-", arp = "1.35.3.51.35.3.5", tags = "salsa" } },
    drums = {
      { "Afrobeats", k = "X..x..x.X..x....", p = "...x..x...x.x...", q = "xoxxxoxxxoxxxoxx" },
      { "Amapiano", k = "X...X...X...X...", q = "xoxoxoxoxoxoxoxo", l = "...x..x....x..x.", p = "......x..x......" },
      { "Dembow", k = "X...X...X...X...", s = "...x..x....x..x.", h = "x.x.x.x.x.x.x.x." },
      { "Son Clave", w = "x..x..x...x.x...", g = "..xx..xx..xx..xx", l = "......x.......x.", b = "x...x...x...x..." } } },
  { "Cinematic", tempo = 90, sets = {
      { "Far Shore", "i bIII bVI bVII", chords = "x---------------", bass = "r---------------", melody = "1-------3-------5-----------4---", arp = "1-3-5-3-1-3-5-3-", tags = "epic" },
      { "Winter Letter", "i iv bVI V", chords = "x---------------", bass = "r---------------", melody = "5-----4-3-------2-----3-1-------", tags = "sad" },
      { "Rising Ground", "I bVI bVII I", chords = "x-------x-------", bass = "r-r-r-r-r-r-r-r-", arp = "1515251535153515", melody = "5-------8-------7-------5-------", tags = "heroic" } },
    drums = {
      { "Taiko Pulse", k = "X..x..x.X..x..x.", d = "......x.......xx", e = "x...x...x...x..." },
      { "Slow March", k = "X.......x.......", s = "....x..oo...x.oo", e = "X..............." } } },
  { "Ambient", tempo = 70, sets = {
      { "Still Water", "Imaj9 IVmaj9", beats = 8, chords = "x-------------------------------", bass = "r-------------------------------", arp = "1---4---2---5---3---4---2---3---", melody = "5---------------6-------3-------", tags = "calm" },
      { "Fog", "i9 bVImaj7", beats = 8, chords = "x-------------------------------", bass = "r-------------------------------", arp = "1-----3-----5---4-----2-----3---", tags = "dark" },
      { "Drift", "I II vi V", chords = "x---------------", bass = "r---------------", melody = "3-------5-------8-----------7---", tags = "dreamy" } }, drums = {} },
}
local LANES = { k = 36, s = 38, p = 37, c = 39, h = 42, H = 44, o = 46, y = 49, r = 51, t = 54, b = 56, w = 75, q = 70, g = 62, l = 64, d = 47, e = 43 }

-- ------------------------------------------------------------------- parts ---

local KEY = { [false] = { root = 0, minor = false }, [true] = { root = 9, minor = true } } -- C major, A minor
local function progression(text, minor, beats)
  local list = {}
  for word in text:gmatch("%S+") do
    local c = assert(M.parse_numeral(word), word)
    list[#list + 1] = { root = (c.root + KEY[minor].root) % 12, name = c.name, beats = beats or 4 }
  end
  return list
end
local function place(pc, low) return low + (pc - low) % 12 end -- the first such note from low up

-- Puts a chord near the one before, so that the hands move little.
local function voice(chord, before)
  local shape, pcs = M.CHORDS[chord.name].notes, {}
  for _, n in ipairs(shape) do pcs[#pcs + 1] = (chord.root + n) % 12 end
  local rich = #pcs > 4
  if rich then table.remove(pcs, 1) end
  local best, least
  for low = 53, 66 do
    if (function() for _, p in ipairs(pcs) do if p == low % 12 then return true end end end)() then
      local v = {}
      for i, p in ipairs(pcs) do v[i] = place(p, low) end
      table.sort(v)
      local cost, middle = 0, 0
      for _, p in ipairs(v) do middle = middle + p / #v end
      cost = abs(middle - 64) * .6
      for i = 2, #v do if v[i] - v[i - 1] == 1 then cost = cost + (i == #v and 8 or 2) end end -- no semitone on top
      if before then for i, p in ipairs(v) do local near = 99 for _, q in ipairs(before) do near = min(near, abs(p - q)) end cost = cost + near end end
      if not least or cost < least then least, best = cost, v end
    end
  end
  return best, place(chord.root, 43)
end

local function steps(pattern, length, visit) -- visit(step, letter, steps it lasts), over the whole length in steps
  local at = 0
  while at < length do
    local i = at % #pattern + 1
    local letter, last = pattern:sub(i, i), 1
    while pattern:sub(i + last, i + last) == "-" do last = last + 1 end
    if letter ~= "." and letter ~= "-" then visit(at, letter, min(last, length - at)) end
    at = at + last
  end
end
-- Late off-beats. Jazz counts in triplets: its off-beat eighths come late instead.
local function timing(genre, straight)
  return function(step)
    if genre.triplet and not straight then local beat, in_beat = step // 4, step % 4 return beat + (in_beat == 2 and 2 / 3 or in_beat == 3 and 5 / 6 or in_beat / 4) end
    return step / 4 + (step % 2 == 1 and (genre.swing or 0) / 4 or 0)
  end
end
local function touch(loud, at, i) return max(1, min(127, loud + (at % 4 == 0 and 5 or at % 2 == 0 and 0 or -7) + (i * 7 + at * 5) % 7 - 3)) end -- small, and the same every time
local function song(name, notes, beats, genre, minor, channel)
  table.sort(notes, function(a, b) if a.at ~= b.at then return a.at < b.at end return a.pitch < b.pitch end)
  for _, n in ipairs(notes) do n.channel = channel or 0 n.velocity = floor(n.velocity) end
  return { name = name, parts = { { name = name, notes = notes, others = {} } }, length = beats, bars = beats // 4, bar = 4, sig = { 4, 4 }, tempo = genre.tempo, key = minor ~= nil and KEY[minor] or nil }
end

local function total(chords) local t = 0 for _, c in ipairs(chords) do t = t + c.beats end return t end
local function chord_at(chords, beat)
  local at = 0
  for i, c in ipairs(chords) do if beat < at + c.beats then return c, chords[i % #chords + 1], beat - at, i end at = at + c.beats end
end
local function round_up(beats) return max(16, beats) end -- at least four bars
local function looped(chords) -- the progression, filled up to four bars
  local out, want = {}, round_up(total(chords))
  while total(out) < want do for _, c in ipairs(chords) do out[#out + 1] = c end end
  return out
end

function S.chords(chords, pattern, genre, with_root)
  local notes, before, when = {}, nil, timing(genre)
  local voiced = {}
  for i, c in ipairs(chords) do local v, low = voice(c, before) voiced[i], before = { v, low }, v end
  local rich = {} for i, c in ipairs(chords) do rich[i] = #M.CHORDS[c.name].notes > 4 end
  steps(pattern, total(chords) * 4, function(at, letter, last)
    local c, _, into, i = chord_at(chords, at / 4)
    local to = min(when(at + last), when(at) + c.beats - into)
    local v = { table.unpack(voiced[i][1]) }
    if with_root or rich[i] then table.insert(v, 1, voiced[i][2]) end
    for k, p in ipairs(v) do notes[#notes + 1] = { at = when(at) + (genre.lazy and (k - 1) * .012 or 0), len = max(.12, to - when(at)) * (last > 2 and .98 or .9), pitch = p, velocity = touch(letter == "X" and 104 or 86, at, k) } end
  end)
  return notes, voiced
end
function S.bass(chords, pattern, genre)
  local notes, when = {}, timing(genre)
  local length = total(chords)
  if pattern == "walk" then
    for beat = 0, length - 1 do
      local c, next_chord, into = chord_at(chords, beat)
      local shape, root, goal = M.CHORDS[c.name].notes, place(c.root, 33), nil
      goal = place(next_chord.root, 33)
      if goal - root > 7 then goal = goal - 12 elseif root - goal > 7 then goal = goal + 12 end
      local up = goal >= root
      local line = { root, root + shape[2], root + shape[3], goal + (up and -1 or 1) }
      if not up then line[2], line[3] = root + (shape[4] or 12) - 12, root + shape[3] - 12 end
      if goal == root then line[4] = root + (shape[4] or 12) - 12 end
      for i = 1, 4 do while line[i] < 28 do line[i] = line[i] + 12 end end
      notes[#notes + 1] = { at = beat, len = .92, pitch = line[into + 1], velocity = touch(92 + (into % 2) * 6, beat, 1) }
    end
    return notes
  end
  steps(pattern, length * 4, function(at, letter, last)
    local c, next_chord, into = chord_at(chords, at / 4)
    local shape, root = M.CHORDS[c.name].notes, place(c.root, 31)
    local low = letter:lower()
    local pitch = root
    if low == "o" then pitch = root + 12 elseif low == "f" then pitch = root + (shape[3] or shape[2]) elseif low == "t" then pitch = root + shape[2]
    elseif low == "s" then pitch = root + ((shape[4] == 10 or shape[4] == 11 or shape[5] == 10) and 10 or 12) + (shape[4] == 11 and 1 or 0)
    elseif low == "a" then pitch = place(next_chord.root, 31) - 1 end
    local to = min(when(at + last), when(at) + c.beats - into)
    notes[#notes + 1] = { at = when(at), len = max(.12, to - when(at)) * .92, pitch = pitch, velocity = touch(letter ~= low and 112 or 96, at, 1) }
  end)
  return notes
end
function S.arp(chords, pattern, genre)
  local notes, when = {}, timing(genre)
  steps(pattern, total(chords) * 4, function(at, letter, last)
    local n = tonumber(letter) or 8
    local c, _, into = chord_at(chords, at / 4)
    local shape, root = M.CHORDS[c.name].notes, place(c.root, 57)
    local pitch = root + shape[(n - 1) % #shape + 1] + (n - 1) // #shape * 12
    notes[#notes + 1] = { at = when(at), len = max(.12, min(when(at + last) - when(at), c.beats - into)) * .85, pitch = pitch, velocity = touch(90, at, 1) }
  end)
  return notes
end
local SCALE = { [false] = { 0, 2, 4, 5, 7, 9, 11 }, [true] = { 0, 2, 3, 5, 7, 8, 10 } }
function S.melody(chords, pattern, genre, minor)
  local notes, when, length = {}, timing(genre), total(chords) * 4
  local scale, home = SCALE[minor], minor and 69 or 72
  steps(pattern, length, function(at, letter, last)
    local n = letter == "u" and -1 or letter == "v" and -2 or letter == "w" and -3 or tonumber(letter) - 1
    local pitch = home + scale[n % 7 + 1] + n // 7 * 12
    local c, _, into = chord_at(chords, at / 4)
    local own = {}
    for _, i in ipairs(M.CHORDS[c.name].notes) do own[(c.root + i) % 12] = true end
    local ending = at + last >= length - 2 or at % 32 + last >= 30
    if at % 4 == 0 or last > 3 or ending then -- the notes that carry weight belong to the chord
      for d = 0, 3 do if own[(pitch - d) % 12] then pitch = pitch - d break elseif own[(pitch + d) % 12] then pitch = pitch + d break end end
    else -- the others keep out of its way
      for i in pairs(own) do if (i - pitch) % 12 == 1 and not own[pitch % 12] and own[(pitch + 1) % 12] and M.CHORDS[c.name].mask & 1 << ((pitch - c.root) % 12) == 0 and (pitch + 1 - home) % 12 ~= 0 then
        local on = false for _, s in ipairs(scale) do on = on or (home + s) % 12 == pitch % 12 end
        if not on then pitch = pitch + 1 end
        break
      end end
    end
    notes[#notes + 1] = { at = when(at), len = max(.12, when(at + last) - when(at)) * .94, pitch = pitch, velocity = touch(94, at, 1) }
  end)
  return notes
end
function S.drums(recipe, genre)
  local notes, when, bars = {}, timing(genre, recipe.straight), 4
  for lane, pattern in pairs(recipe) do
    local pitch = type(lane) == "string" and #lane == 1 and LANES[lane]
    if pitch and pattern ~= "" then
      steps(pattern, bars * 16, function(at, letter)
        local bar, fill = at // 16, at >= bars * 16 - 4
        if fill and (lane == "s" or lane == "c" or lane == "p") and recipe.s then return end -- a small fill ends the fourth bar
        notes[#notes + 1] = { at = when(at), len = .12, pitch = pitch, velocity = touch(letter == "X" and 114 or letter == "o" and 48 or 88, at, bar) }
      end)
    end
  end
  if recipe.s then
    local fill = genre.triplet and { { 60, 38, 70 }, { 62, 38, 90 } } or { { 60, 38, 104 }, { 61, 38, 62 }, { 62, 45, 96 }, { 63, 43, 104 } }
    for _, f in ipairs(fill) do notes[#notes + 1] = { at = when(f[1]), len = .12, pitch = f[2], velocity = f[3] } end
  end
  if recipe.y then notes[#notes + 1] = { at = 0, len = .5, pitch = 49, velocity = 108 } end
  return notes
end

-- -------------------------------------------------------------- everything ---

local function is_minor(text)
  for word in text:gmatch("%S+") do local c = M.parse_numeral(word) if c and c.root == 0 then return M.is_minor(c) or c.name == "5" and text:find("b") ~= nil end end
  return not text:find("[IV]maj") and text:find("%f[%w]v%f[^%w]") ~= nil or text:find("%f[%w]v7") ~= nil
end
S.is_minor = is_minor
-- { { folder, name, song, kind, tags = {} } }. The folder counts from the library's own.
function S.files()
  local out = {}
  local function add(folder, name, s, kind, tags) s.name, s.about = name, { kind = kind, key = s.key, tags = tags } out[#out + 1] = { folder = folder, name = name, song = s, kind = kind, tags = tags } end
  for _, group in ipairs(PLAIN) do
    for i = 3, #group do
      local p = group[i]
      local genre = { tempo = 100 }
      local chords = looped(progression(p[1], group[2]))
      add("Progressions/" .. group[1], p[1], song(p[1], (S.chords(chords, "x---------------", genre, true)), total(chords), genre, group[2]), "chords", { table.unpack(p, 2) })
    end
  end
  for _, g in ipairs(GENRES) do
    local genre_tag = g[1]:lower()
    for _, set in ipairs(g.sets) do
      local minor = is_minor(set[2])
      local chords = looped(progression(set[2], minor, set.beats))
      local length = total(chords)
      local function part(word, notes, kind) add(g[1] .. "/Sets", set[1] .. " - " .. word, song(word, notes, length, g, minor), kind, { genre_tag, set.tags }) end
      part("Chords", (S.chords(chords, set.chords, g)), "chords")
      part("Bass", S.bass(chords, set.bass, g), "bass")
      if set.arp then part("Arp", S.arp(chords, set.arp, g), "arp") end
      if set.melody then part("Melody", S.melody(chords, set.melody, g, minor), "melody") end
    end
    for _, d in ipairs(g.drums) do add(g[1] .. "/Drums", g[1] .. " - " .. d[1], song(d[1], S.drums(d, g), 16, g, nil, 9), "drums", { genre_tag }) end
  end
  return out
end
return S
end
