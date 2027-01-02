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
do -- octaves and drum notes
  local own = {} for i, d in ipairs(N.DRUMS) do own[i] = d[2] end check(N.usual(own) and N.usual(nil), "the usual drums") own[3] = 60 own[14] = -1 check(not N.usual(own), "moved ones")
  bands[2].parts.bass.octave = 1 bands[2].parts.drums = { name = "Kit", volume = 1, notes = own }
  local b = N.read(N.write(bands))[2] is(b.parts.bass.octave, 1, "an octave is kept") is(b.parts.drums.octave, 0, "or none") is(table.concat(b.parts.drums.notes, ","), table.concat(own, ","), "and the drums") is(b.parts.bass.notes, nil, "only for drums")
  local old = N.read("Grayman bands 1\nband1\tOld\tswing\t\t\tUpright\t0.5\t\t\n")[2] is(old.parts.bass.octave, 0, "a band from before") is(old.parts.bass.name, "Upright", "still opens")
  is(N.octave_for("bass", 0, function(p) return p >= 40 end), 1, "an instrument that is silent below 40") is(N.octave_for("bass", 1, function(p) return p >= 28 end), 1, "one that works is left alone") is(N.octave_for("bass", 1, function(p) return p < 52 end), 0, "one that stops too soon") local o, heard = N.octave_for("bass", 1, function() return false end) check(o == 1 and not heard, "silence changes nothing") is(N.octave_for("bass", 0, function(p) return p > 30 and p < 40 end), 0, "the most of them")
end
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
  -- An instrument that is silent below 40, and a kit with the snare somewhere else
  bass = A.track(p, "bass") r.TrackFX_Delete(bass, 1)
  local function filter(t, low, high) local i = r.TrackFX_AddByName(t, "JS:MIDI/midi_note_filter", false, -1) r.TrackFX_SetParam(t, i, 0, low) r.TrackFX_SetParam(t, i, 1, high) return i end
  check(filter(bass, 40, 127) == 1, "a filter") r.TrackFX_AddByName(bass, "ReaSynth", false, -1)
  local fitted Song.edit(p, "Fit", function() fitted = N.fit(p, tracks()) end) is(fitted.bass, 1, "the bass goes up an octave") is(fitted.chords, nil, "the piano stays") is(N.tuning(bass, "bass").octave, 1, "as it says") is(fx("bass"):match("^[^>]+> %?"), "Rhythm Patterns > ?", "before the instrument") is(r.CountTrackMediaItems(bass), 0, "no notes left behind") check(louds()[2].loud > -60, "and now it is heard")
  r.Undo_DoUndo2(p) is(N.tuning(A.track(p, "bass"), "bass").octave, 0, "undo") r.Undo_DoRedo2(p) bass = A.track(p, "bass") is(N.tuning(bass, "bass").octave, 1, "redo") is(next(N.fit(p, tracks())), nil, "once is enough")
  r.TrackFX_SetParamNormalized(bass, 0, (function() for k = 0, 40 do if select(2, r.TrackFX_GetParamName(bass, 0, k)) == "Octave" then return k end end end)(), .75) is(N.tuning(bass, "bass").octave, 2, "the octave in Rhythm Patterns counts")
  local drums = A.track(p, "drums") r.TrackFX_Delete(drums, 0) filter(drums, 60, 60) r.TrackFX_AddByName(drums, "ReaSynth", false, -1)
  local silent = louds()[3].loud or -math.huge
  local own = {} for i, d in ipairs(N.DRUMS) do own[i] = d[2] end own[12] = 60 N.tune(drums, "drums", { octave = 0, notes = own }) check(silent < -60 and louds()[3].loud > -60, "the ride is on another note")
  list[3] = { id = "band2", name = "Odd", styles = { swing = true }, parts = {} } N.take(p, list[3], tracks()) is(list[3].parts.bass.octave, 2, "the band keeps the octave") is(list[3].parts.drums.notes and list[3].parts.drums.notes[12], 60, "and the drums") is(N.tuning(bass, "bass").octave, 2, "nothing changes by saving")
  load("Bossa Nova") is(N.tuning(A.track(p, "bass"), "bass").octave, 0, "another band has its own") is(fx("drums"), "Preview Drums", "and plain drums") load("Medium Swing") is(N.tuning(A.track(p, "bass"), "bass").octave, 2, "back with the octave") is(N.tuning(A.track(p, "drums"), "drums").notes[12], 60, "and the drums") is(r.CountTracks(p), 5, "no more tracks") check(louds()[2].loud > -60 and louds()[3].loud > -60, "both heard")
  N.remove(list, list[3]) N.remove(list, list[2]) is(B.read_file("band-band1-bass.txt"), "", "removed")
end
out(("%d checks passed, %d failed"):format(passed, failed))
if reaper then local f = io.open(RESULT, "w") f:write(table.concat(said, "\n") .. "\nDONE\n") f:close() end
