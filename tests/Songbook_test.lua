-- Tests iReal_lib.lua and Songbook_lib.lua, with songs made up for it. Run with: lua tests/Songbook_test.lua. In REAPER it also loads them into a project.
local here = ROOT or (arg and arg[0] or debug.getinfo(1, "S").source:sub(2)):match("^(.*)tests[/\\]") or "./"
local dir = here .. "Scripts/Grayman/"
local Song = reaper and dofile(dir .. "Song_lib.lua") or { H = dofile(dir .. "Harmony_lib.lua"), LANES = { "chords", "scales" } }
local H = Song.H
local I = dofile(dir .. "iReal_lib.lua")(H)
local B = dofile(dir .. "Songbook_lib.lua")(Song, I)
local passed, failed, said = 0, 0, {}
local function out(t) if reaper then said[#said + 1] = t else print(t) end end
local function check(ok, what) if ok then passed = passed + 1 else failed = failed + 1 out("FAILED " .. what) end end
local function is(got, want, what) check(got == want, ("%s: %s, not %s"):format(what, tostring(got), tostring(want))) end

-- ---------------------------------------------------------------- the links ---
local function scramble(s) -- the same swap goes both ways
  s = s:gsub("   ", "XyQ"):gsub(" |", "LZ"):gsub("| x", "Kcl")
  local out = ""
  while #s > 50 do
    local p = s:sub(1, 50) s = s:sub(51)
    if #s >= 2 then local c = { p:byte(1, 50) } for i = 1, 50 do if i <= 5 or i >= 11 and i <= 24 then c[i], c[51 - i] = c[51 - i], c[i] end end p = string.char(table.unpack(c)) end
    out = out .. p
  end
  return "1r34LbKcu7" .. out .. s
end
local function escape(s) return (s:gsub("[^%w%-_%.=]", function(c) return ("%%%02X"):format(c:byte()) end)) end
local blues = "{*AT44C7   |F7   |C7   | x  |F7   | x  |C7   |A7b9   |D-7   |G7   |C7 A7 |D-7 G7 Z "
local waltz = "[*AT34A^7   |B-7 E7 |Ab^7/Bb   |N.C." -- cut short on purpose
local function link(list, name)
  local parts = {}
  for i, s in ipairs(list) do parts[i] = table.concat({ s[1], s[2], "", s[3], s[4], "", scramble(s[5]), "", s[6] or 0, s[7] or 0 }, "=") end
  if name then parts[#parts + 1] = name end
  return "irealb://" .. escape(table.concat(parts, "==="))
end
local two = link({ { "Test Blues", "Tester Anna", "Medium Swing", "C", blues }, { "It's a Waltz, & More", "Van Der Test Jo", "Waltz", "A-", waltz, 144, 5 } }, "My list")
local got = I.read('<p>Songs: <a href="' .. two .. '">My list</a> and <a href="https://example.com">not this</a></p>')
is(#got, 2, "two songs in a page") is(got[1].title, "Test Blues", "title") is(got[1].composer, "Anna Tester", "composer, first name first") is(got[2].composer, "Van Der Test Jo", "a longer name stays")
is(got[1].key, "C major", "key") is(got[2].key, "A minor", "minor key") is(got[1].list, "My list", "playlist") is(got[2].tempo, 144, "tempo") is(got[2].choruses, 5, "choruses") is(got[2].title, "It's a Waltz, & More", "signs in a title")
is(got[1].music, blues, "the music comes back whole") is(#I.read("nothing here"), 0, "no songs") is(#I.read("irealb://Broken%2"), 0, "a broken link") is(#I.read("irealb://" .. escape("A=B==C=D==1r34LbKcu7")), 0, "no music")
is(#I.read("one " .. link({ { "One", "X", "Pop", "G", blues } }) .. "\ntwo " .. link({ { "Two", "X", "Pop", "G", blues } })), 2, "a text with two links")
local old = I.read("irealbook://" .. escape("Old One=Writer Some=Swing=Eb=n=" .. blues))
is(#old, 1, "the older format") is(old[1].music, blues, "isn't scrambled") is(old[1].key, "Eb major", "and has its key")
for n = 40, 110 do local m = ("C7   |F7   |"):rep(12):sub(1, n) is(I.read(link { { "L", "X", "Pop", "C", m } })[1].music, m, "a song of " .. n .. " signs") end

-- ---------------------------------------------------------------- the chart ---
local function chords(music, o) local w = {} for i, c in ipairs(I.play(I.chart(music), o).chords) do w[i] = ("%g:%s"):format(c.from, H.chord_name(c)) end return table.concat(w, " ") end
local function order(music, way) return table.concat(I.order(I.chart(music), way), " ") end
local function sections(music, o) local w = {} for i, s in ipairs(I.play(I.chart(music), o).sections) do w[i] = ("%s@%g-%g"):format(s.name, s.from, s.to) end return table.concat(w, " ") end
is(chords("[T44C^7   |D-7 G7 |sC7,B7,Bb7,A7|lD7,   Z"), "0:Cmaj7 4:Dm7 6:G7 8:C7 9:B7 10:Bb7 11:A7 12:D7", "four cells to a bar")
is(chords("[T34C   |D-7 G7 |A-7,D7|G   Z"), "0:C 3:Dm7 5:G7 6:Am7 8:D7 9:G", "a waltz")
is(chords("[T54C F |T64G A- |T68D   |T44E   Z"), "0:C 3:F 5:G 8:Am 11:D 14:E", "other time signatures")
is(chords("[T44C7   | x  |F7   |   |r |  |G7   Z"), "0:C7 8:F7 24:G7", "signs that repeat bars") is(chords("[C   |F   |  r |    |G   Z"), "0:C 4:F 8:C 12:F 16:G", "two bars again")
is(chords("[CpG7 |ppD7 Z"), "0:C 2:G7 6:D7", "slashes hold") is(chords("[C   |n   |F   Z"), "0:C 8:F", "silence") do local p = I.play(I.chart("[C   |n   |F   Z")) is(p.chords[1].to, 4, "ends the chord before it") end
is(chords("[C-7 W/Bb |A-7b5(Dh7) D7alt Z"), "0:Cm7 2:Cm7/Bb 4:Am7b5 6:D7alt", "a moving bass, and an alternative left out") is(chords("[C*maj13* |Db7 Z"), "0:Cmaj13 4:C#7", "a kind typed in")
is(chords("[C^9 F-^7 |Bh7 E7#9#5 |A-69 D13sus |Go7 C+ |F2 Gsus |Eb7susadd3 Ab7b9#11 Z"), "0:Cmaj9 2:FmMaj7 4:Bm7b5 6:E7#5#9 8:Am6/9 10:D13sus4 12:Gdim7 14:Caug 16:Fadd9 18:Gsus4 20:Eb7sus4 22:Ab7b5b9", "kinds of chord")
is(chords("[C   Z", { by = 3 }), "0:Eb", "in another key") is(chords("[C/G   Z", { by = -2 }), "0:Bb/F", "and its bass")
is(order("{C |D |N1E |F }|N2G |A Z"), "1 2 3 4 1 2 5 6", "two endings") is(order("{C |N1D }|N2E }|N3F Z"), "1 2 1 3 1 4", "three endings") is(order("{C |D }{E |F }[G Z"), "1 2 1 2 3 4 3 4 5", "two repeats") is(order("{C |D <4x>}[E Z"), "1 2 1 2 1 2 1 2 3", "four times")
is(order("C |D }[E Z"), "1 2 1 2 3", "a repeat from the top")
is(order("[C |D <Fine> ][E |F <D.C. al Fine>]"), "1 2 3 4 1 2", "D.C. al Fine") is(order("{C |N1D }|N2E <Fine>][F <D.C. al 2nd ending> |G ]"), "1 2 1 3 4 5 1 3", "D.C. al 2nd ending, written a bar early") is(order("[C |SD Q|E |F <D.S. al Coda>]Y[QG |A Z"), "1 2 3 4 2 5 6", "D.S. al Coda")
local tag = "[C |D Q|E Z Y[QF |G Z"
is(order(tag), "1 2 4 5", "a coda for the last time") is(order(tag, { first = true, last = false }), "1 2 3", "and not before it")
is(order("[*iC ][*AD |E Z", { first = false, last = true }), "2 3", "an intro comes once") is(order("[C |D |UE |F Z"), "1 2 3", "END stops the last chorus") is(order("[C |D |UE |F Z", { first = true }), "1 2 3 4", "and no other") is(order("{C |N1UD |E }|N2F <D.C. al 1st ending>]"), "1 2 3 1 4 1 2", "END waits for the D.C.")
is(sections("[*iC ]{*AD |E }[*BF Z", { choruses = 2 }), "Intro@0-4 A@4-12 A@12-20 B@20-24 A@24-32 A@32-40 B@40-44", "sections") is(sections("[C |D Z"), "@0-8", "a song without them")
is(#I.play(I.chart(blues), { choruses = 3 }).bars, 36, "three choruses") for _, junk in ipairs { "", "|||", "}{}{", "Q", "<", "(", "*", "N", "T", "x", "r r r", "{<D.C.>", "[C <D.C. al Coda>", "QQQ C QQ", "C/", "W", "U" } do check(pcall(I.play, I.chart(junk), { choruses = 2 }), "survives " .. junk) end

-- ----------------------------------------------------------------- the book ---
local book = {}
is(B.add(book, got, 10), 2, "added") is(select(2, B.add(book, I.read(two), 20)), 2, "already there") is(#book, 2, "not twice")
local again = B.read_songs(B.write_songs(book)) is(#again, 2, "kept in a file") is(again[1].music, book[1].music, "as it was") is(again[2].tempo, 144, "with its tempo") is(#B.read_songs("something else\n"), 0, "another file")
local mine = { [book[1].id] = { favourite = true, count = 2, last = 99, by = -2, tempo = 92.5, choruses = 4 } }
local back = B.read_mine(B.write_mine(mine))[book[1].id] check(back.favourite and back.last == 99 and back.by == -2 and back.tempo == 92.5 and back.choruses == 4, "what the user chose comes back")
local function names(o) local w = {} for i, s in ipairs(B.find(book, o, mine)) do w[i] = s.title:sub(1, 4) end return table.concat(w, " ") end
is(names {}, "It's Test", "by name") is(names { search = "anna" }, "Test", "by composer") is(names { search = "blues test" }, "Test", "in any order") is(names { search = "zzz" }, "", "nothing") is(names { style = "Waltz" }, "It's", "by style") is(names { key = "C major" }, "Test", "by key") is(names { favourites = true }, "Test", "favourites") is(names { order = "used" }, "Test", "used") is(names { list = "My list", search = "test" }, "Test It's", "the title counts most")
is(B.tempo_of(book[2]), 144, "its own tempo") is(B.tempo_of(book[1]), 130, "or the style's") is(B.tempo_of { style = "Something" }, 120, "or an ordinary one")
local a = B.arrange(book[1], { choruses = 2, by = 2, scales = "key" }) is(H.scale_name(a.key), "D major", "the new key") is(a.chords[1].text, "D7", "and its chords") is(a.to, 96, "two choruses") check(a.scales[1].from == 0 and a.scales[#a.scales].to == 96, "scales all the way") do local s = { title = "", composer = "", style = "", key = "C minor", music = "[D7alt   |Db7#11   Z" } local a = B.arrange(s, { scales = "chord" }) is(a.scales[1].text .. ", " .. a.scales[2].text, "Eb melodic minor, Ab melodic minor", "spelled as the key has it") end
is(#B.arrange(book[1], { scales = "none" }).scales, 0, "or none")
do local s = { title = "", composer = "", style = "", key = "Eb minor", music = "[E-7  B7 |   Z" } s.music = "[Eb-7   |Ab-7   Z" local a = B.arrange(s, { scales = "key" }) is(a.chords[1].text .. " " .. a.chords[2].text .. " " .. H.scale_name(a.key), "Ebm7 Abm7 Eb minor", "six flats stay flats") a = B.arrange({ title = "", composer = "", style = "", key = "C minor", music = "[C-7   Z" }, { by = 3 }) is(a.chords[1].text, "Ebm7", "also when moved there") end
is(I.read("irealb://" .. escape("A=B==C=Eb-==" .. scramble(blues) .. "==0=0"))[1].key, "Eb minor", "the key as it was written")
local function scale(chord, key) return H.scale_name(H.scale_for(H.read_chord(chord), key and H.read_scale(key))) end
is(scale("Dm7", "C major"), "D dorian", "in the key") is(scale("G7", "C major"), "G mixolydian", "its fifth") is(scale("Db7#11", "C major"), "G# melodic minor", "a lydian dominant") is(scale("G7alt", "C major"), "G# melodic minor", "altered") is(scale("Bm7b5", "C major"), "B locrian", "half diminished") is(scale("Ebmaj7"), "Eb lydian", "major") is(scale("Fm7"), "F dorian", "minor") is(scale("A7b9", "C major"), "A phrygian dominant", "to a minor chord")
for _, t in ipairs(H.TYPES) do local k = H.scale_for(H.chord(0, t[1])) check(H.bits(H.notes(H.chord(0, t[1])) & ~H.notes(k)) <= 1, "a scale for C" .. t[1] .. ": " .. H.scale_name(k)) end

-- ------------------------------------------------------------- the players ---
local A = dofile(dir .. "Backing_lib.lua")(Song)
for _, t in ipairs { { "Medium Swing", 4, "swing" }, { "Ballad", 4, "ballad" }, { "Waltz", 3, "waltz" }, { "Ballad", 3, "waltz" }, { "Bossa Nova", 4, "bossa" }, { "Even 8ths", 4, "straight" }, { "Even 16ths", 4, "funk" }, { "Samba", 4, "latin" }, { "", 4, "swing" }, { "Rock Pop", 3, "straight" } } do is((A.groove(t[1], t[2])), t[3], "groove of " .. t[1]) end
for _, id in ipairs { "swing", "ballad", "waltz", "bossa", "latin", "funk", "straight" } do for _, sig in ipairs { { 4, 4 }, { 3, 4 }, { 5, 4 }, { 6, 8 }, { 7, 8 }, { 2, 2 } } do local n, l = A.drums(id, sig[1], sig[2]) check(#n > 2 and l > 0, "drums") for _, x in ipairs(n) do if x.at >= l then check(false, id .. " stays in its bar") end end end end
for n = 0, 9 do local s = ("\0\255Ab\n\200xyz"):sub(1, n) is(A.decode(A.encode(s)), s, "base64 of " .. n) end
local xml = '<?xml version="1.0"?> <RhythmPatterns version="1" on="1.0" pattern="4.0" mode="0.0" from="0.0" strum="30.0"><Pattern number="1" name="x" steps="A:x"/><Pattern number="2" name="y" steps="A:y"/><Line number="1" name="z" steps="line 1:x"/></RhythmPatterns>'
local function setting(x, k) return x:match("%s" .. k .. '="([^"]*)"') end
do local x = A.settings(xml, { rate = 5, rows = "1:x.. 5:.x- L:765" }, true, "W") is(setting(x, "pattern"), "1.0", "the first pattern") is(setting(x, "from"), "1.0", "follows the track") is(setting(x, "start"), "1.0", "a setting it didn't have") check(x:find('<Line number="1" name="W" steps="line 1:x%.%.%.') and x:find('=5,3,116,100,83,100', 1, true) and x:find('number="2" name="y"', 1, true), "the pattern goes in, and the others stay: " .. x) end
do local state = string.pack("<I4", 8 + #xml + 1 + 3) .. "\1\0\0\0VC2!" .. string.pack("<I4", #xml + 1) .. xml .. "\0end\0\0"
  local new = A.decode(A.rewrite(A.encode(state), function(x) return x .. "12345" end)) is(string.unpack("<I4", new, 1), 8 + #xml + 9, "the whole length") is(string.unpack("<I4", new, 13), #xml + 6, "the text's length") is(new:sub(-9), "345\0end\0\0", "and what comes after") is(A.rewrite("AAAA", function(x) return x end), nil, "something else is left alone") end

-- --------------------------------------------------------------- in REAPER ---
if reaper then
  local r, p = reaper, 0
  local function texts(lane) local w = {} Song.forget() for i, c in ipairs(Song.read(p)[lane]) do w[i] = ("%g:%s"):format(c.from, c.text) end return table.concat(w, " ") end
  local function regions() local w, i = {}, 0 while true do local ok, reg, at, to, name = r.EnumProjectMarkers3(p, i) if ok == 0 then break end if reg then w[#w + 1] = ("%s@%g-%g"):format(name, r.TimeMap2_timeToQN(p, at), r.TimeMap2_timeToQN(p, to)) end i = i + 1 end return (table.concat(w, " "):gsub("(%d+%.%d+)", function(n) return ("%g"):format(math.floor(n * 1000 + .5) / 1000) end)) end
  local function sig(beat) local t, b, bpm = r.TimeMap_GetTimeSigAtTime(p, r.TimeMap2_QNToTime(p, beat) + .001) return ("%d/%d %g"):format(t, b, bpm) end
  local function one(title, music, key) return B.prepare { title = title, composer = "X", style = "", key = key or "C major", tempo = 0, choruses = 0, music = music } end
  local first = one("First", "[*AT44C   |G7   ][*BT34F   |C   ][*AT44C   Z ")
  check(B.empty(p), "an empty project") is(B.placed(p), nil, "no song yet")
  local before = { sig(0), r.CountTracks(p) }
  B.place(p, first, B.arrange(first, { scales = "key" }), { from = 0, tempo = 100, regions = true })
  is(texts("chords"), "0:C 4:G7 8:F 11:C", "chords in the project") is(texts("scales"), "0:C major", "scales") is(regions(), "A@0-8 B@8-14 A@14-18", "regions") do local g = Song.regions(p) check(#g == 3 and g[2].name == "B" and g[2].from == 8 and math.abs(g[2].to - 14) < 1e-5 and g[2].colour, "regions as the chord window reads them") end is(sig(1), "4/4 100", "tempo") is(sig(9), "3/4 100", "a change of time signature") is(sig(15), "4/4 100", "and back")
  is(B.placed(p).id, first.id, "known afterwards") is(r.Undo_CanUndo2(p), "Load First", "one undo step")
  r.Undo_DoUndo2(p) is(texts("chords"), "", "undo takes it out") is(regions(), "", "with its regions") is(B.placed(p), nil, "and its note") is(sig(1), before[1], "and its tempo") is(r.CountTracks(p), before[2], "and tracks")
  r.Undo_DoRedo2(p) is(texts("chords"), "0:C 4:G7 8:F 11:C", "redo") is(regions(), "A@0-8 B@8-14 A@14-18", "regions again") is(B.placed(p) and B.placed(p).id, first.id, "known again") is(sig(9), "3/4 100", "tempo again")
  r.AddProjectMarker2(p, true, 0, 1, "Mine", -1, 0)
  local second = one("Second", "[*AT54D-7   Z ")
  B.place(p, second, B.arrange(second, { scales = "none" }), { from = 0, tempo = 90, regions = true })
  is(texts("chords"), "0:Dm7", "another song takes its place") is(texts("scales"), "", "its scales too") check(regions():find("Mine") and not regions():find("B@"), "a region of the user's stays: " .. regions()) is(sig(1), "5/4 90", "the new time") is(sig(40), "5/4 90", "all the way") is(r.CountTempoTimeSigMarkers(p), 1, "without old markers") check(B.alone(p), "only a song here")
  do local track = Song.track(p, "chords") Song.add(p, "chords", { { from = 2, to = 3, text = "F#m" } }, "one inside it") B.place(p, second, B.arrange(second, { scales = "none" }), { from = 100, regions = false }) is(texts("chords"), "2:F#m 100:Dm7", "what the user added inside stays") Song.add(p, "chords", { { from = 0, to = 4, text = "C" } }, "x") Song.edit(p, "x", function() Song.clear(p, "chords", 0, 4) end) B.place(p, second, B.arrange(second, { scales = "none" }), { from = 0, tempo = 90, regions = false }) end
  Song.add(p, "chords", { { from = 40, to = 44, text = "Ebm" } }, "one of the user's")
  check(B.alone(p), "a chord of the user's keeps to its beat") is(B.in_the_way(p, 0, 40), 0, "nothing of the user's there") is(B.in_the_way(p, 20, 50), 1, "one chord there") r.InsertTrackAtIndex(r.CountTracks(p), false) r.AddMediaItemToTrack(r.GetTrack(p, r.CountTracks(p) - 1)) check(not B.alone(p), "not alone with an item of the user's") r.DeleteTrack(r.GetTrack(p, r.CountTracks(p) - 1))
  B.place(p, first, B.arrange(first, { scales = "chord" }), { from = 20, regions = false })
  is(texts("chords"), "20:C 24:G7 28:F 31:C 40:Ebm", "at another place, and the user's own chord stays") is(sig(21), "5/4 90", "the tempo left alone") check(not regions():find("A@"), "no regions when not wanted")
  B.place(p, first, B.arrange(first, { scales = "key" }), { from = 20, tempo = 60, regions = false })
  is(sig(1), "5/4 90", "before it") is(sig(21), "4/4 60", "the song's own time") is(sig(45), "5/4 90", "and after it")

  -- The players
  if A.installed(p) then
    local tracks = r.CountTracks(p)
    local song = one("Players", "[*AT44D-7   |G7   |C^7   | x  ][*BT34F   |C   Z ") song.style = "Medium Swing"
    local played = B.arrange(song, { scales = "key" })
    local problem
    B.place(p, song, played, { from = 0, tempo = 120, also = function() problem = A.set(p, song, played, 0, { chords = true, bass = true, drums = true }) end })
    is(problem, nil, "the players") is(r.CountTracks(p), tracks + 3, "three tracks")
    local function value(part, name) local t = A.track(p, part) for i = 0, r.TrackFX_GetNumParams(t, 0) - 1 do if select(2, r.TrackFX_GetParamName(t, 0, i)) == name then return select(2, r.TrackFX_GetFormattedParamValue(t, 0, i)) end end end
    is(value("chords", "Mode"), "Chord", "plays chords") is(value("chords", "Follows"), "Chords track", "from the track") is(value("bass", "Mode"), "One note", "plays a line") is(value("bass", "Follows"), "Chords track", "from the track too") is(value("bass", "Starts"), "With each note or chord", "starts with each chord")
    local function pattern(part) local _, c = r.TrackFX_GetNamedConfigParm(A.track(p, part), 0, "vst_chunk") return A.decode(c):match(part == "bass" and '<Line number="1"[^>]*>' or '<Pattern number="1"[^>]*>') end
    check(pattern("bass"):find('name="Swing"') and pattern("bass"):find("1:x%.%.%.%.%.%.%.%.") and pattern("bass"):find("=5,8,"), "the walking line: " .. pattern("bass")) check(pattern("chords"):find("=2,24,"), "the comping: " .. pattern("chords"))
    local d = A.track(p, "drums") is(r.CountTrackMediaItems(d), 2, "drums for both time signatures") local function span(i) local it = r.GetTrackMediaItem(d, i) local a = r.GetMediaItemInfo_Value(it, "D_POSITION") return ("%g-%g"):format(r.TimeMap2_timeToQN(p, a), math.floor(r.TimeMap2_timeToQN(p, a + r.GetMediaItemInfo_Value(it, "D_LENGTH")) * 1000 + .5) / 1000) end is(span(0), "0-16", "four") is(span(1), "16-22", "and three")
    r.Undo_DoUndo2(p) is(r.CountTracks(p), tracks, "one undo takes them all out") r.Undo_DoRedo2(p) is(r.CountTracks(p), tracks + 3, "and redo brings them back") is(value("bass", "Follows"), "Chords track", "as they were")
    song.style = "Bossa Nova" played = B.arrange(song, { scales = "key" })
    B.place(p, song, played, { from = 0, tempo = 120, also = function() A.set(p, song, played, 0, { chords = true, bass = true }) end })
    is(r.CountTracks(p), tracks + 3, "the same tracks again") check(pattern("bass"):find('name="Bossa nova"'), "with the other style") is(r.CountTrackMediaItems(A.track(p, "drums")), 0, "the old drums are gone")
  end
end
out(("%d checks passed, %d failed"):format(passed, failed))
if reaper then local f = io.open(RESULT, "w") f:write(table.concat(said, "\n") .. "\nDONE\n") f:close() end
