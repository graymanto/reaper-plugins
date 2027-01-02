-- Tests Bands_lib.lua. Run with: lua tests/Bands_test.lua. In REAPER it also gives tracks their sounds, saves them and measures them.
local here = ROOT or (arg and arg[0] or debug.getinfo(1, "S").source:sub(2)):match("^(.*)tests[/\\]") or "./"
local dir = here .. "Scripts/Grayman/"
if reaper then SONGBOOK_DATA = RESULT:match("^(.*)/") .. "/bands-data" end
local Song = reaper and dofile(dir .. "Song_lib.lua") or { H = dofile(dir .. "Harmony_lib.lua"), LANES = { "chords", "scales" } }
local I = dofile(dir .. "iReal_lib.lua")(Song.H)
local B = dofile(dir .. "Songbook_lib.lua")(Song, I)
local N = dofile(dir .. "Bands_lib.lua")(B)
local passed, failed, said = 0, 0, {}
local function out(t) if reaper then said[#said + 1] = t else print(t) end end
local function check(ok, what) if ok then passed = passed + 1 else failed = failed + 1 out("FAILED " .. what) end end
local function is(got, want, what) check(got == want, ("%s: %s, not %s"):format(what, tostring(got), tostring(want))) end

local bands = N.read("") is(#bands, 1, "the Basic band is always there") is(N.for_style(bands, "swing").id, "basic", "and plays everything")
bands[2] = { id = "band1", name = "Trio\twith tab", styles = {}, parts = { bass = { name = "Upright", volume = .5 } } } bands[3] = { id = N.new_id(bands), name = "Pop", styles = {}, parts = {} } is(bands[3].id, "band2", "a new id")
N.assign(bands, bands[2], "swing", true) N.assign(bands, bands[3], "straight", true) is(N.for_style(bands, "swing").name, bands[2].name, "its style") is(N.for_style(bands, "latin").id, "basic", "nobody's style")
N.assign(bands, bands[3], "default", true) is(N.for_style(bands, "latin").id, "band2", "the one for all others") N.assign(bands, bands[3], "swing", true) is(N.for_style(bands, "swing").id, "band2", "one band to a style") check(not bands[2].styles.swing, "taken from the other") N.assign(bands, bands[3], "swing", false) is(N.for_style(bands, "swing").id, "band2", "still for all others")
N.assign(bands, bands[2], "waltz", true)
local back = N.read(N.write(bands)) is(#back, 3, "kept") is(back[2].name, "Trio with tab", "a clean name") is(back[2].parts.bass.volume, .5, "its volume") is(back[2].parts.drums, nil, "a part it doesn't have") check(back[3].default and back[2].styles.waltz and not back[2].default, "its styles") is(#N.read("junk\nmore"), 1, "another file")
local chunk = "<TRACK {1}\n  NAME Bass\n  TRACKID {1}\n  VOLPAN 0.5 0 -1 -1 1\n  AUXRECV 0 0\n  <VOLENV2\n    PT 0 1\n  >\n  <FXCHAIN\n    BYPASS 0 0 0\n    <VST \"x\"\n      bm90aGluZw==\n    >\n    FXID {2}\n    <PARMENV 3 0 1 0.5\n      PT 0 1\n    >\n    WAK 0\n  >\n  <ITEM\n    <SOURCE MIDI\n      E 0 90 3c 60\n    >\n  >\n>\n"
is(N.strip(chunk), "<TRACK\n  NAME Bass\n  VOLPAN 0.5 0 -1 -1 1\n  <FXCHAIN\n    BYPASS 0 0 0\n    <VST \"x\"\n      bm90aGluZw==\n    >\n    WAK 0\n  >\n>\n", "only the effects are kept")
local s = N.stats("FILE:Comping;LENGTH:0:14.7;PEAK:+0.78;CLIP:11;LUFSI:-16.1;LRA:2;FILE:Bass;PEAK:-1.5;LUFSI:-inf;") is(#s, 2, "two tracks measured") is(s[1].peak, .78, "a peak") is(s[1].loud, -16.1, "how loud")
check(N.change("chords", s[1], 1) < 1, "a loud one comes down") is(N.change("bass", { loud = -math.huge }, 1), nil, "silence is left alone") check(math.abs(20 * math.log(N.change("drums", { loud = -29, peak = -20 }, 1), 10) - 6) < .01, "a quiet one comes up") check(math.abs(20 * math.log(N.change("drums", { loud = -33, peak = -6 }, 1), 10) - 2) < .01, "but a peak holds it back") check(N.change("bass", { loud = -68, peak = -60 }, 4) <= 15.85, "not past the end of the fader")

if reaper then
  local r, p = reaper, 0
  local A = dofile(dir .. "Backing_lib.lua")(Song)
  local function tracks() local t = {} for _, q in ipairs(A.PARTS) do t[q] = A.track(p, q) end return t end
  local function fx(part) local t, w = A.track(p, part), {} for i = 0, r.TrackFX_GetCount(t) - 1 do w[#w + 1] = select(2, r.TrackFX_GetFXName(t, i)):match("Rhythm Patterns") or select(2, r.TrackFX_GetFXName(t, i)):match("Preview %w+") or select(2, r.TrackFX_GetFXName(t, i)):match("Rea%w+") or "?" end return table.concat(w, " > ") end
  local song = B.prepare { title = "Made Up", composer = "X", style = "Medium Swing", key = "C major", tempo = 0, choruses = 0, music = "[*AT44D-7   |G7   |C^7   |A-7   |D-7   |G7   |C^7   | x  Z " }
  local played, list, problem = B.arrange(song, { scales = "key" }), N.read(""), nil
  local function load(style) song.style = style or song.style B.place(p, song, played, { from = 0, tempo = 140, also = function() problem = A.set(p, song, played, 0, { chords = true, bass = true, drums = true }, function(t, part, id) return N.give(p, t, part, N.for_style(list, id)) end) end }) end
  load()
  is(problem, nil, "loads") is(fx("chords"), "Rhythm Patterns > Preview Instrument", "the Basic piano") is(fx("drums"), "Preview Drums", "and drums") is(select(2, r.TrackFX_GetFormattedParamValue(A.track(p, "bass"), 1, 0)), "Bass", "the Basic bass") is(r.CountTracks(p), 5, "nothing left behind")
  local function louds() for i = 0, r.CountTracks(p) - 1 do r.SetTrackSelected(r.GetTrack(p, i), false) end for _, t in pairs(tracks()) do r.SetTrackSelected(t, true) end r.GetSet_LoopTimeRange2(p, true, false, 0, r.TimeMap2_QNToTime(p, 32), false) return N.stats(select(2, r.GetSetProjectInfo_String(p, "RENDER_STATS", "42439", false))) end
  local l = louds() check(#l == 3, "three are measured") out(("Basic: piano %.1f, bass %.1f, drums %.1f LUFS, peaks %.1f %.1f %.1f"):format(l[1].loud, l[2].loud, l[3].loud, l[1].peak, l[2].peak, l[3].peak))
  -- Sounds of the user's own stay, until asked
  local bass = A.track(p, "bass") r.TrackFX_Delete(bass, 1) r.TrackFX_AddByName(bass, "ReaSynth", false, -1) r.SetMediaTrackInfo_Value(bass, "D_VOL", .1)
  check(N.changed(bass), "the user changed it") list[2] = { id = "band1", name = "Mine", styles = { bossa = true }, parts = {} }
  is(N.take(p, list[2], tracks()), 3, "saved") is(list[2].parts.bass.name, "ReaSynth", "by name") check(not N.changed(bass), "and now it belongs to the band")
  r.SetMediaTrackInfo_Value(bass, "D_VOL", 4)
  is(N.balance(p, tracks(), 0, 32), 3, "balanced") l = louds() for i, part in ipairs(N.PARTS) do check(math.abs(l[i].loud - N.LOUD[part]) < 1.2 or l[i].peak > -5, part .. (" is as loud as it should be: %.1f"):format(l[i].loud)) end
  N.take(p, list[2], tracks()) local volume = list[2].parts.bass.volume
  load("Medium Swing") is(fx("bass"), "Rhythm Patterns > Preview Instrument", "another band for another style") load("Bossa Nova") is(fx("bass"), "Rhythm Patterns > ReaSynth", "and back") check(math.abs(r.GetMediaTrackInfo_Value(A.track(p, "bass"), "D_VOL") - volume) < .001, "at its own level") is(r.CountTracks(p), 5, "the same tracks")
  r.Undo_DoUndo2(p) is(fx("bass"), "Rhythm Patterns > Preview Instrument", "undo brings the other band back") r.Undo_DoRedo2(p) is(fx("bass"), "Rhythm Patterns > ReaSynth", "and redo")
  bass = A.track(p, "bass") r.TrackFX_AddByName(bass, "ReaEQ", false, -1) load("Medium Swing") is(fx("bass"), "Rhythm Patterns > ReaSynth > ReaEQ", "what the user added stays") is(fx("drums"), "Preview Drums", "the others change") N.give(p, A.track(p, "bass"), "bass", list[1], true) is(fx("bass"), "Rhythm Patterns > Preview Instrument", "until asked")
  check(N.limit(p) and N.limit(p), "a limiter") is(r.TrackFX_GetCount(r.GetMasterTrack(p)), 1, "only one") do local m = r.GetMasterTrack(p) local w = {} for k = 0, r.TrackFX_GetNumParams(m, 0) - 1 do w[#w + 1] = select(2, r.TrackFX_GetParamName(m, 0, k)) .. " " .. select(2, r.TrackFX_GetFormattedParamValue(m, 0, k)) end out("Limiter: " .. table.concat(w, ", ")) end
  N.remove(list, list[2]) is(B.read_file("band-band1-bass.txt"), "", "removed")
end
out(("%d checks passed, %d failed"):format(passed, failed))
if reaper then local f = io.open(RESULT, "w") f:write(table.concat(said, "\n") .. "\nDONE\n") f:close() end
