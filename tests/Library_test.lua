-- Tests Library_lib.lua, and in REAPER MIDI_place.lua too (in a project tab of its own).
-- Run with: lua tests/Library_test.lua, or as an action in REAPER.
local r = reaper
local here = (arg and arg[0] or debug.getinfo(1, "S").source:sub(2)):match("^(.*)tests[/\\]") or "./"
if r then LIBRARY_DATA = r.GetResourcePath() .. "/Data/GraymanLibraryTest" end
local M = dofile(here .. "Scripts/Grayman/MIDI_lib.lua")
local L = dofile(here .. "Scripts/Grayman/Library_lib.lua")(M)
local passed, failed, lines = 0, 0, {}
local function out(...) lines[#lines + 1] = string.format(...) end
local function check(ok, what, ...) if ok then passed = passed + 1 else failed = failed + 1 out("FAILED " .. what, ...) end end
local function is(got, want, what) check(got == want, "%s: got %s, not %s", what, tostring(got), tostring(want)) end
local function near(got, want, what, by) check(math.abs(got - want) <= (by or .003), "%s: got %.4f, not %.4f", what, got, want) end
local function finish()
  out("%d checks passed, %d failed", passed, failed)
  if RESULT then local f = io.open(RESULT, "w") f:write(table.concat(lines, "\n"), "\nDONE\n") f:close() elseif r then r.ShowConsoleMsg(table.concat(lines, "\n") .. "\n") else print(table.concat(lines, "\n")) end
end

-- Text files
local facts = { ["/a/b.mid"] = { size = 12, date = 34, id = "x1", kind = "bass", key = { root = 9, minor = true }, tempo = 97.5, bars = 4, bar = 3, count = 9, parts = 1, tags = { "deep house", "sub" }, chords = "Am F", numerals = "i bVI", progression = "9m5M" },
  ["/a/bad\tname.mid"] = { size = 1, date = 2, problem = "This file is damaged", tags = {} } }
local back = L.read_facts(L.write_facts(facts))
local b = back["/a/b.mid"]
check(b and b.key.root == 9 and b.key.minor and b.tempo == 97.5 and b.bar == 3 and b.tags[1] == "deep house" and b.tags[2] == "sub" and b.numerals == "i bVI" and b.progression == "9m5M" and not b.problem, "facts come back")
is(back["/a/bad name.mid"].problem, "This file is damaged", "a damaged file is remembered") is(next(L.read_facts("something else")), nil, "another file is ignored") is(next(L.read_facts((L.write_facts(facts):gsub("heard %d+", "heard 0")))), nil, "what an older version heard is heard again")
local mine = L.read_mine(L.write_mine { a = { favourite = true, tags = { "one", "two, three" }, count = 2, last = 99, genre = "House" }, empty = { tags = {} } })
check(mine.a.favourite and mine.a.count == 2 and mine.a.tags[2] == "two  three" and mine.a.genre == "House", "tags come back") is(mine.empty, nil, "nothing to say isn't kept")
is(table.concat(L.tag_list(" dark, Deep ,, dark,DEEP"), "|"), "dark|Deep", "typed tags")
local listing = L.read_listing("-\t10\t5\t4\t/x/One (2).mid\ncompressed,dataless\t354\t16\t16\t/x/Two's.mid\n")
check(#listing == 2 and not listing[1].away and listing[2].away and listing[2].path == "/x/Two's.mid" and listing[1].size == 10, "a listing")

-- Names, genres, groups
is(L.genre("Starter/Deep House/Sets | Low Tide"), "Deep House", "deep house isn't house") is(L.genre("Midi/lofi-chords"), "Lo-fi", "lo-fi") is(L.genre("Popular Songs"), nil, "Popular isn't pop") is(L.genre("free/hiphop style"), "Hip Hop", "hip hop") is(L.genre("Warehouse"), nil, "a warehouse isn't house")
local root = { path = "/lib", name = "Packs" }
local function file(path, away) return { path = "/lib/" .. path, size = 1, date = 1, made = 1, away = away } end
local entries = {}
for _, k in ipairs { "A", "Bb", "C" } do for _, p in ipairs { "I V vi IV", "I IV V" } do entries[#entries + 1] = L.entry(file("Major/pop style/" .. k .. " - " .. p .. ".mid", true), root) end end
entries[#entries + 1] = L.entry(file("01 - C Major - A minor/4 Progression/Major/C - I vi.mid", true), root)
entries[#entries + 1] = L.entry(file("02 - Db Major - Bb minor/4 Progression/Major/Db - I vi.mid", true), root)
entries[#entries + 1] = L.entry(file("Drums/House/House 4otf 12.mid", true), root)
entries[#entries + 1] = L.entry(file("Drums/House/House 4otf 13.mid", true), root)
local items = L.group(entries)
is(#items, 5, "twelve keys of one part are one item")
local by = {} for _, i in ipairs(items) do by[i.name] = i L.describe(i, {}) end
check(by["I V vi IV"] and #by["I V vi IV"].copies == 3, "with its copies") is(by["I V vi IV"] and by["I V vi IV"].kind, "chords", "kind from numerals") is(by["I V vi IV"].copies[1].facts.key.minor, false, "mode from the folder")
local odd_one = L.entry(file("01 - C Major - A minor/4 Progression/Minor/A - i VI III VII.mid", true), root).facts check(odd_one.key.root == 9 and odd_one.key.minor, "home on i is minor")
is(L.entry(file("01 - C Major - A minor/1 Triad/Minor/D - ii.mid", true), root).facts.key.minor, true, "the nearest folder says the mode")
is(by["House 4otf 12"].kind, "drums", "drums from the name") is(by["House 4otf 12"].genre, "House", "genre from the folder")

-- Searching
local function item(name, o) o = o or {} o.name, o.low, o.id = name, name:lower(), name o.facts = o.facts or {} o.copies = { { folder = o.folder or "Packs", name = name, facts = o.facts, made = 0 } } o.made = o.made or 0 L.describe(o, {}) return o end
local list = { item("Night Drive - Bass", { facts = { kind = "bass", tempo = 124, bars = 4, tags = { "house", "deep" } } }), item("Drive Time", { facts = { kind = "melody", bars = 8 }, made = 9 }), item("Overdriven", { facts = { kind = "bass", bars = 2 }, folder = "Packs/Rock" }),
  item("Axis", { facts = { kind = "chords", key = { root = 0, minor = false }, progression = M.typed_progression("I V vi IV") } }), item("Sad One", { facts = { kind = "chords", key = { root = 9, minor = true }, progression = M.typed_progression("i bVI bIII bVII") } }) }
local function names(o, m) local n = {} for i, x in ipairs((L.find(list, o, m or {}))) do n[i] = x.name end return table.concat(n, "|") end
is(names { search = "drive" }, "Drive Time|Night Drive - Bass|Overdriven", "search by name, best first") is(names { search = "driv", kind = "bass" }, "Night Drive - Bass|Overdriven", "with a kind")
is(names { search = "deep bass" }, "Night Drive - Bass", "tags and kinds are searched") is(names { search = "124bpm" }, "Night Drive - Bass", "tempo") is(names { search = "a minor" }, "Sad One", "key") is(names { search = "nihgt" }, "Night Drive - Bass", "a slip of the finger")
is(names { search = "vi IV I V" }, "Sad One|Axis", "chords, wherever the loop starts") is(names { folder = "Packs/Rock" }, "Overdriven", "a folder") is(names { folder = "Packs", order = "new" }:match("^[^|]*"), "Drive Time", "newest first")
is(names { order = "length" }:match("^[^|]*"), "Overdriven", "shortest first") is(names({ only = "favourites" }, { Axis = { favourite = true } }), "Axis", "favourites") is(names { search = "zzz" }, "", "nothing")
local tree = L.tree(list)
check(tree.list[1].name == "Packs" and tree.list[1].count == 5 and tree.list[1].list[1].count == 1, "a tree of folders")
do -- speed, with as many files as a big collection has
  local big = {} for i = 1, 20000 do big[i] = item(("Loop %d in a %s"):format(i, i % 7 == 0 and "dark mood" or "bright one"), { facts = { kind = "melody", tags = { "x" .. i % 50 } } }) end
  local t = os.clock() local found = L.find(big, { search = "dark mood" }, {}) out("Searching 20000 parts took %.0f ms", (os.clock() - t) * 1000)
  is(#found, 20000 // 7, "a big library") check(os.clock() - t < .4, "slow search")
end
if not r then return finish() end

-- ------------------------------------------------------------- in REAPER ---
local P = dofile(here .. "Scripts/Grayman/MIDI_place.lua")(M, L.DATA)
r.Main_OnCommandEx(40859, 0, 0) -- new project tab
L.HOME = LIBRARY_DATA .. "/home"
local saved = {}
local function song_of(notes, o) local s = { parts = { { name = "Part", kind = "melody", notes = notes, others = {} } }, sig = { 4, 4 } } for k, v in pairs(o or {}) do s[k] = v end M.measure(s) return s end
local function n(at, len, pitch, channel) return { at = at, len = len, pitch = pitch, velocity = 100, channel = channel or 0 } end
local function notes(item) local t, s = r.GetActiveTake(item), {} for i = 0, select(2, r.MIDI_CountEvts(t)) - 1 do local _, _, _, a, z, _, p = r.MIDI_GetNote(t, i) s[#s + 1] = ("%s:%.2f+%.2f"):format(M.pitch_name(p), r.MIDI_GetProjQNFromPPQPos(t, a), r.MIDI_GetProjQNFromPPQPos(t, z) - r.MIDI_GetProjQNFromPPQPos(t, a)) end return table.concat(s, " ") end
local function all(song) local s = {} for _, p in ipairs(song.parts) do for _, x in ipairs(p.notes) do s[#s + 1] = ("%s:%.2f+%.2f"):format(M.pitch_name(x.pitch), x.at, x.len) end end return table.concat(s, " ") end

-- Files on disk
local odd = L.save(song_of { n(0, 1, 60) }, "It's a \"test\": 1/2") check(odd and r.file_exists(odd), "a name that can't be a file name") saved[#saved + 1] = odd
local two = L.save(song_of { n(0, 1, 62) }, "Same") local three = L.save(song_of { n(0, 1, 64) }, "Same") check(two ~= three and r.file_exists(three), "never over another file") saved[#saved + 1] = two saved[#saved + 1] = three
local lister = L.lister { { path = L.HOME }, { path = "/nowhere at all" } }

-- Into the project
r.SetEditCurPos2(0, 5, false, false) is(P.cursor(), 8, "the start of the bar the cursor is in")
r.InsertTrackAtIndex(0, false) local t = r.GetTrack(0, 0)
local riff = song_of { n(0, 1, 60), n(1, 1, 64), n(3.5, 1, 67) } riff.length, riff.bars = 4, 1
local made = P.insert(riff, { track = t, at = 8 }, { name = "Riff" })
is(#made, 1, "one item") is(notes(made[1]), "C4:8.00+1.00 E4:9.00+1.00 G4:11.50+0.50", "its notes, none past its end") near(r.GetMediaItemInfo_Value(made[1], "D_POSITION"), 4, "its place") near(r.GetMediaItemInfo_Value(made[1], "D_LENGTH"), 2, "its length")
is(r.Undo_CanUndo2(0), "Insert Riff", "undo") r.Undo_DoUndo2(0) is(r.CountMediaItems(0), 0, "undone") r.Undo_DoRedo2(0)
local both = song_of { n(0, 4, 40) } both.parts[2] = { name = "Kit", kind = "drums", notes = { n(0, .1, 36, 9) }, others = {} }
made = P.insert(both, { at = 0 }, { name = "Two", spread = true })
is(#made, 2, "two parts on two tracks") is(r.CountTracks(0), 3, "new tracks") is(select(2, r.GetSetMediaTrackInfo_String(r.GetTrack(0, 2), "P_NAME", "", false)), "Kit", "named after the part") r.Undo_DoUndo2(0) is(r.CountTracks(0), 1, "all undone in one step")

-- Out of the project
r.SelectAllMediaItems(0, false) local it = r.GetMediaItem(0, 0) r.SetMediaItemSelected(it, true)
r.SetMediaItemInfo_Value(it, "D_LENGTH", 5) -- two and a half times round
local song, name, what = P.selected { root = 2, mask = 0x5AD }
is(song and all(song), "C4:0.00+1.00 E4:1.00+1.00 G4:3.50+0.50 C4:4.00+1.00 E4:5.00+1.00 G4:7.50+0.50 C4:8.00+1.00 E4:9.00+1.00", "a looped item is saved as it sounds")
is(name, "Riff", "its name") is(what, "1 MIDI item", "what it is") check(song.key.root == 2 and song.key.minor, "the project's key") is(song.bars, 3, "whole bars")
r.SetMediaItemInfo_Value(it, "D_LENGTH", 2) r.SetMediaItemInfo_Value(it, "D_POSITION", 4.5) song = P.selected() is(all(song), "C4:1.00+1.00 E4:2.00+1.00 G4:4.50+0.50", "an item that starts inside a bar keeps its place in it")
r.SelectAllMediaItems(0, false) is(P.selected(), nil, "nothing selected")
local path = L.save(select(1, (function() r.SetMediaItemSelected(it, true) return P.selected { root = 2, mask = 0x5AD } end)()), "Round trip") saved[#saved + 1] = path
local again, found = L.open { path = path, name = "Round trip", folder = "" } check(again and found.key.root == 2 and found.kind == "melody", "saved and read again")

-- Preview tracks
local before = r.CountTracks(0)
local pt = P.add_preview("parts") is(r.CountTracks(0), before + 1, "a preview track") check(P.has_instrument(pt), "with an instrument") is(P.preview_track("parts"), pt, "found again")
local dt = P.add_preview("drums") is(select(2, r.TrackFX_GetFXName(dt, 0)), "JS: Preview Drums (Grayman)", "the drum machine")
made = P.insert(song_of { n(0, 4, 40) }, { at = 0 }, { name = "New", instrument = { parts = pt } }) local nt = r.GetMediaItem_Track(made[1])
is(math.floor(r.GetMediaTrackInfo_Value(nt, "IP_TRACKNUMBER")), before + 1, "new tracks go before the preview tracks") check(P.has_instrument(nt), "with the instrument that was heard") r.Undo_DoUndo2(0)
r.TrackFX_SetParamNormalized(P.preview_track("parts"), 0, 3, .77)
P.remove_previews() is(r.CountTracks(0), before, "preview tracks go again")
pt = P.add_preview("parts") near(r.TrackFX_GetParamNormalized(pt, 0, 3), .77, "the instrument keeps its settings", .01) dt = P.add_preview("drums")

-- Playing, while nothing runs
local phase, since, peaks, changes = 1, r.time_precise(), { 0, 0 }, r.GetProjectStateChangeCount(0)
local play = song_of { n(0, 3.9, 60), n(4, 3.9, 64) } play.parts[2] = { name = "Kit", kind = "drums", notes = { n(0, .1, 36, 9), n(1, .1, 38, 9), n(2, .1, 42, 9), n(3, .1, 46, 9), n(4, .1, 49, 9) }, others = {} }
P.play(play, { parts = pt, drums = dt }, { loop = true })
local listed, where = nil, {}
-- The folder window, with answers in place of the window itself (Mac only)
local asked, answers = {}, {}
if r.GetOS():match("OSX") or r.GetOS():match("macOS") then
  for k, ask in ipairs { 'POSIX file "/Library/Audio/"', 'run script "error number -128"', "nonsense here" } do
    L.ASK = ask asked[k] = L.choose_folder()
    local till = r.time_precise() + .003 while r.time_precise() < till do end -- each has a file named by the time
  end
  L.ASK = nil
end
local function step()
  listed = listed or lister()
  for k, f in ipairs(asked) do if not answers[k] then local done, path, why = f() if done then answers[k] = { path = path, why = why } end end end
  peaks[1], peaks[2] = math.max(peaks[1], r.Track_GetPeakInfo(pt, 0)), math.max(peaks[2], r.Track_GetPeakInfo(dt, 0))
  local t = r.time_precise() - since
  if phase == 1 and t > 1.5 then
    check(peaks[1] > .01, "the part sounds") check(peaks[2] > .05 and peaks[2] < 1.5, "the drums sound: %.2f", peaks[2])
    near(P.position(), (t - .09) * 2, "its place", .4) is(r.GetProjectStateChangeCount(0), changes, "playing changes nothing in the project")
    P.stop() is(P.position(), nil, "stopped") phase, since = 2, r.time_precise()
  elseif phase == 2 and t > .7 then peaks = { 0, 0 } phase = 3
  elseif phase == 3 and t > 1 then
    check(peaks[1] < .001, "no note hangs: %.4f", peaks[1])
    P.play(play, { parts = pt }, { loop = false, tempo = 240 }) phase, since = 4, r.time_precise()
  elseif phase == 4 and t > 1 then near(P.position() or 0, (t - .09) * 4, "twice as fast at its own tempo", .7) P.stop() r.SetEditCurPos2(0, 0, false, false) r.OnPlayButtonEx(0) phase, since = 5, r.time_precise()
  elseif phase == 5 and t > .7 then P.play(play, { parts = pt, drums = dt }, { loop = true }) phase, since = 6, r.time_precise()
  elseif phase == 6 and t > 3 then
    local beat = r.TimeMap2_timeToQN(0, r.GetPlayPositionEx(0)) 
    local apart = (P.position() - beat + 2) % 4 - 2 check(math.abs(apart) < .2, "in time with the song: %.3f beats apart", apart)
    P.stop() r.OnStopButtonEx(0) phase, since = 7, r.time_precise()
  elseif phase == 7 and (listed and #answers == #asked or t > 6) then
    if #asked > 0 then
      is(#answers, 3, "the folder window answers")
      is((answers[1] or {}).path, "/Library/Audio", "the folder that was chosen")
      check(answers[2] and not answers[2].path and not answers[2].why, "choosing none is no mistake")
      check(answers[3] and not answers[3].path and answers[3].why, "a window that can't open says so")
    end
    local got = {} for _, f in ipairs(listed and listed[1] or {}) do got[f.path] = f end
    check(listed and listed[2] == false, "a folder that isn't there") for _, p in ipairs { odd, two, three } do check(got[p] and got[p].size > 50 and not got[p].away and math.abs(got[p].made - os.time()) < 100, "%s is listed", p) end
    P.remove_previews()
    for _, p in ipairs(saved) do os.remove(p) end
    local k = 0 while true do local f = r.EnumerateFiles(L.DATA, k) if not f then break end k = k + 1 lines.files = lines.files or {} table.insert(lines.files, f) end
    for _, f in ipairs(lines.files or {}) do os.remove(L.DATA .. "/" .. f) end
    os.remove(L.HOME .. "/Saved") os.remove(L.HOME) os.remove(L.DATA)
    return finish()
  end
  r.defer(step)
end
step()
