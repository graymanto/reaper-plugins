-- MIDI Writer in REAPER, with real effects: tests/tools/run.sh --test tests/Writer_live.lua 90
-- It asks the plugin in the same way as Scripts/Grayman/Write_MIDI.lua.
local r = reaper
local failed, checks, lines = 0, 0, {}
local function log(s) lines[#lines + 1] = s end
local function check(ok, what, ...) checks = checks + 1 if not ok then failed = failed + 1 log("FAILED: " .. what .. "  " .. table.concat({ ... }, " ")) end return ok end
local SOURCE, PLACE, RING = 1, 2, 3
local wait = coroutine.yield

local function pause(seconds) local t = r.time_precise() while r.time_precise() - t < seconds do wait() end end
local function ask(track, what)
  r.SetExtState("GraymanWriter", "answer", "", false)
  r.SetExtState("GraymanWriter", "ask", r.GetTrackGUID(track) .. " " .. what, false)
  local t = r.time_precise()
  while r.GetExtState("GraymanWriter", "answer") == "" do if r.time_precise() - t > 10 then return false, "NO ANSWER" end wait() end
  local a = r.GetExtState("GraymanWriter", "answer")
  return a:sub(1, 1) == "1", a:sub(3)
end
local function new_track(...)
  r.InsertTrackAtIndex(r.CountTracks(0), false)
  local t = r.GetTrack(0, r.CountTracks(0) - 1)
  r.GetSetMediaTrackInfo_String(t, "P_NAME", "Keys", true)
  for _, name in ipairs({ ... }) do if r.TrackFX_AddByName(t, name, false, -1) < 0 then log("FAILED: no " .. name) failed = failed + 1 end end
  return t
end
local WRITER, NOTEFX, RHYTHM, SYNTH = "VST3:MIDI Writer (Grayman)", "VST3:Note FX (Grayman)", "VST3:Rhythm Patterns (Grayman)", "ReaSynth"
local function param(t, fx, name, value) for p = 0, 60 do local _, n = r.TrackFX_GetParamName(t, fx, p, "") if n == name then r.TrackFX_SetParam(t, fx, p, value) return end end error("no parameter " .. name) end
local function select_only(...) r.SelectAllMediaItems(0, false) for _, i in ipairs({ ... }) do r.SetMediaItemSelected(i, true) end end
local function item(t, from, to, notes) -- in quarter notes
  local i = r.CreateNewMIDIItemInProj(t, r.TimeMap2_QNToTime(0, from), r.TimeMap2_QNToTime(0, to)) local k = r.GetActiveTake(i)
  for _, n in ipairs(notes) do r.MIDI_InsertNote(k, false, false, r.MIDI_GetPPQPosFromProjQN(k, n[1]), r.MIDI_GetPPQPosFromProjQN(k, n[2]), n[4] or 0, n[3], 100, true) end
  r.MIDI_Sort(k) r.GetSetMediaItemTakeInfo_String(k, "P_NAME", "Bass", true)
  return i
end
local function notes(i, take)
  local k = take or r.GetActiveTake(i) local out = {} local _, n = r.MIDI_CountEvts(k)
  for x = 0, n - 1 do local _, _, _, s, e, c, p = r.MIDI_GetNote(k, x) out[#out + 1] = ("%.3f-%.3f:%d/%d"):format(r.MIDI_GetProjQNFromPPQPos(k, s), r.MIDI_GetProjQNFromPPQPos(k, e), c, p) end
  return table.concat(out, " "), n
end
local function name(i) return r.GetTakeName(r.GetActiveTake(i)) end
local function near(a, b) return math.abs(a - b) < 1e-4 end
local PLAIN = { { 4, 5, 60 }, { 6, 7.5, 64 } }

local function scenarios()
  -- Writing, writing again, changing, clearing, and undo
  local t = new_track(NOTEFX, WRITER, SYNTH) param(t, 0, "Echo", 1)
  local i = item(t, 4, 8, PLAIN) local plain = notes(i)
  r.MIDI_InsertCC(r.GetActiveTake(i), false, false, 480, 0xb0, 0, 1, 77) r.MIDI_InsertCC(r.GetActiveTake(i), false, false, 960, 0xe0, 0, 0, 90)
  select_only(i) r.Undo_OnStateChange("Before") pause(.3)
  local good, said = ask(t, "preview") check(good, "preview", said)
  check(r.CountTakes(i) == 1 and notes(i) == plain and r.TrackFX_GetEnabled(t, 0) and r.IsMediaItemSelected(i) and near(r.GetMediaItemInfo_Value(i, "D_LENGTH"), 2), "a preview changes nothing")
  local last = r.Undo_CanUndo2(0) check(last == "Before" or last == "MIDI Writer: Preview", "one step at most", tostring(last))
  good, said = ask(t, "write") check(good, "write", said) log("  " .. said)
  local first, count = notes(i) log("  " .. first)
  check(count > 6 and r.CountTakes(i) == 2 and name(i) == "Bass (written)", "a new take", tostring(count))
  check(not r.TrackFX_GetEnabled(t, 0) and r.TrackFX_GetEnabled(t, 1) and r.TrackFX_GetEnabled(t, 2), "only the MIDI effect is off")
  local _, _, ccs = r.MIDI_CountEvts(r.GetActiveTake(i)) check(ccs == 2, "controllers come along", tostring(ccs))
  check(notes(i, r.GetTake(i, 0)) == plain, "the original is as it was")
  check(r.Undo_CanUndo2(0) == "MIDI Writer: Write", "one step", tostring(r.Undo_CanUndo2(0)))
  good, said = ask(t, "write") check(good and notes(i) == first and r.CountTakes(i) == 2 and r.Undo_CanUndo2(0) == "MIDI Writer: Write again", "the same again", said, r.CountTakes(i))
  param(t, 0, "Echo", 0) good = ask(t, "write") check(good and select(2, notes(i)) == 10 and not r.TrackFX_GetEnabled(t, 0), "after changing the effect", notes(i)) param(t, 0, "Echo", 1)
  ask(t, "write")
  local k = r.GetActiveTake(i) r.MIDI_SetNote(k, 0, true) good, said = ask(t, "write") check(r.CountTakes(i) == 2, "selecting a note isn't a change", said)
  k = r.GetActiveTake(i) r.MIDI_SetNote(k, 0, nil, nil, nil, nil, nil, 50) local edited = notes(i)
  good, said = ask(t, "write") check(good and r.CountTakes(i) == 3 and notes(i) == first and notes(i, r.GetTake(i, 1)) == edited, "what someone changed stays", said, r.CountTakes(i))
  good, said = ask(t, "clear") check(good and r.CountTakes(i) == 2 and notes(i) == plain and r.TrackFX_GetEnabled(t, 0), "clear", said, notes(i))
  good, said = ask(t, "clear") check(not good, "nothing more to clear", said)
  ask(t, "write") r.Undo_DoUndo2(0) wait() t = r.GetTrack(0, 0) i = r.GetTrackMediaItem(t, 0)
  check(notes(i) == plain and r.TrackFX_GetEnabled(t, 0) and r.CountTakes(i) == 2, "undo", notes(i))
  check(r.Undo_CanRedo2(0) == "MIDI Writer: Write", "redo is there", tostring(r.Undo_CanRedo2(0))) pause(.6) r.Undo_DoRedo2(0) wait() t = r.GetTrack(0, 0) i = r.GetTrackMediaItem(t, 0)
  check(notes(i) == first and not r.TrackFX_GetEnabled(t, 0), "redo") good = ask(t, "clear") check(good and notes(i) == plain and r.TrackFX_GetEnabled(t, 0), "clear after undo and redo")
  log("1 done")
  -- Several items, one repeating, one trimmed, two touching, one muted, across a tempo change
  t = new_track(NOTEFX, WRITER) param(t, 0, "Echo", 1)
  r.SetTempoTimeSigMarker(0, -1, 20, -1, -1, 93, 3, 4, false)
  local a, b, c, d = item(t, 4, 6, { { 4, 5, 60 } }), item(t, 6, 8, { { 6, 7, 62 } }), item(t, 12, 16, { { 12, 12.5, 64 }, { 14, 15, 65 } }), item(t, 44, 50, { { 45, 46, 70 } })
  r.SetMediaItemInfo_Value(c, "D_LENGTH", 5) r.SetMediaItemInfo_Value(d, "B_MUTE", 1)
  select_only(a, c, d) pause(.3) good, said = ask(t, "write") check(good, "three items", said) log("  " .. said)
  check(r.CountTakes(a) == 2 and r.CountTakes(b) == 1 and r.CountTakes(c) == 2 and r.CountTakes(d) == 2, "only the selected ones")
  check(notes(a):find("^4%.000%-4%.200") and notes(c):find("12%.000") and notes(c):find("16%.000") and notes(c):find("20%.000") and notes(d):find("^45%.000"), "each has its own", notes(a), "|", notes(c), "|", notes(d))
  check(r.GetMediaItemInfo_Value(d, "B_MUTE") == 1 and near(r.GetMediaItemInfo_Value(c, "D_LENGTH"), 5) and r.IsMediaItemSelected(c) and not r.IsMediaItemSelected(b), "the rest is as it was")
  select_only(a) good, said = ask(t, "clear") check(good and not r.TrackFX_GetEnabled(t, 0) and said:find("2 more"), "the effects stay off", said)
  select_only() good, said = ask(t, "clear") check(good and r.TrackFX_GetEnabled(t, 0) and r.CountTakes(c) == 1 and near(r.GetMediaItemInfo_Value(c, "D_LENGTH"), 5), "with nothing selected, all of them", said)
  log("2 done")
  -- Ringing out, up to the next item
  select_only(a) r.TrackFX_SetParam(t, 1, RING, 1) good = ask(t, "write") check(near(r.GetMediaItemInfo_Value(a, "D_LENGTH"), 1), "not into the next item", r.GetMediaItemInfo_Value(a, "D_LENGTH")) ask(t, "clear")
  local e = item(t, 60, 62, { { 61.5, 62, 60 } }) local length = r.GetMediaItemInfo_Value(e, "D_LENGTH") select_only(e) good, said = ask(t, "write")
  check(good and r.GetMediaItemInfo_Value(e, "D_LENGTH") > length + .1 and notes(e):find("62%.250"), "rings out", said, notes(e)) local long = notes(e)
  ask(t, "write") check(notes(e) == long, "the same again", notes(e))
  ask(t, "clear") check(near(r.GetMediaItemInfo_Value(e, "D_LENGTH"), length) and r.CountTakes(e) == 1, "and back")
  log("3 done")
  -- Another track
  t = new_track(NOTEFX, WRITER) param(t, 0, "Echo", 1) r.TrackFX_SetParam(t, 1, PLACE, 1)
  i = item(t, 0, 4, { { 0, 1, 60 }, { 3.5, 4, 61 } }) select_only(i) local tracks = r.CountTracks(0) pause(.3)
  good, said = ask(t, "write") check(good and r.CountTracks(0) == tracks + 1, "another track", said) log("  " .. said)
  local there = r.GetTrack(0, tracks) check(r.CountTrackMediaItems(there) == 1 and r.TrackFX_GetEnabled(t, 0) and r.CountTakes(i) == 1, "the effects stay on") local _, tn = r.GetTrackName(there) check(tn == "Keys MIDI", "its name", tn)
  check(select(2, notes(r.GetTrackMediaItem(there, 0))) > 4 and name(r.GetTrackMediaItem(there, 0)) == "Bass", "its notes")
  ask(t, "write") check(r.CountTrackMediaItems(there) == 1 and r.CountTracks(0) == tracks + 1, "again")
  r.MIDI_SetNote(r.GetActiveTake(r.GetTrackMediaItem(there, 0)), 0, nil, nil, nil, nil, nil, 33) good = ask(t, "clear") check(not good and r.CountTrackMediaItems(there) == 1, "a changed one stays")
  ask(t, "write") check(r.CountTracks(0) == tracks + 2 and r.CountTrackMediaItems(there) == 1, "and isn't written over") good, said = ask(t, "clear") check(good and r.CountTracks(0) == tracks + 1, "clear takes the track", said)
  log("4 done")
  -- A time range, for an effect that plays by itself
  t = new_track(RHYTHM, WRITER) param(t, 0, "Follows", 1)
  local chords = new_track() r.GetSetMediaTrackInfo_String(chords, "P_EXT:GraymanSong", "chords", true)
  for n, words in ipairs({ "Dm7", "G7" }) do local x = r.AddMediaItemToTrack(chords) local from = r.TimeMap2_QNToTime(0, 8 + n * 4) r.SetMediaItemInfo_Value(x, "D_POSITION", from) r.SetMediaItemInfo_Value(x, "D_LENGTH", r.TimeMap2_QNToTime(0, 12 + n * 4) - from) r.GetSetMediaItemInfo_String(x, "P_NOTES", words, true) end
  select_only() r.GetSet_LoopTimeRange2(0, true, false, r.TimeMap2_QNToTime(0, 12), r.TimeMap2_QNToTime(0, 20), false) pause(1)
  good, said = ask(t, "write") i = r.GetTrackMediaItem(t, 0)
  if check(good and i, "a range without items", said) then
    log("  " .. said .. "  " .. notes(i))
    check(notes(i):find("^12%.000") and notes(i):find("/38") and notes(i):find("16%.000") and not r.TrackFX_GetEnabled(t, 0), "the chords are played") check(near(r.GetMediaItemInfo_Value(i, "D_LENGTH"), r.TimeMap2_QNToTime(0, 20) - r.TimeMap2_QNToTime(0, 12)), "as long as the range")
    first = notes(i) good, said = ask(t, "write") check(good and notes(i) == first, "again", said)
  end
  good, said = ask(t, "clear") check(good and r.CountTrackMediaItems(t) == 0 and r.TrackFX_GetEnabled(t, 0), "clear takes the item", said)
  ask(t, "preview") check(r.CountTrackMediaItems(t) == 0, "a preview leaves no item") r.GetSet_LoopTimeRange2(0, true, false, 0, 0, false)
  good, said = ask(t, "write") check(not good, "nothing chosen", said) r.DeleteTrack(chords)
  log("5 done")
  -- In a container, which is in another one, with an effect at every level
  t = new_track(NOTEFX, "Container", SYNTH) param(t, 0, "Echo", 1)
  i = item(t, 0, 4, { { 0, 1, 60 } }) select_only(i) r.TrackFX_AddByName(t, NOTEFX, false, -1) r.TrackFX_AddByName(t, WRITER, false, -1)
  local function into(from, slot) local total = r.TrackFX_GetCount(t) + 1 r.TrackFX_CopyToTrack(t, from, t, 0x2000000 + total * slot + 2, true) end
  into(3, 1) local inside = tonumber(select(2, r.TrackFX_GetNamedConfigParm(t, 1, "container_item.0")))
  check(r.TrackFX_GetCount(t) == 4, "moved in") local total = r.TrackFX_GetCount(t) + 1 r.TrackFX_CopyToTrack(t, 3, t, 0x2000000 + total * 2 + 2, true)
  check(select(2, r.TrackFX_GetNamedConfigParm(t, 1, "container_count")) == "2", "both are in", select(2, r.TrackFX_GetNamedConfigParm(t, 1, "container_count")))
  pause(1.5) good, said = ask(t, "write") check(good and r.CountTakes(i) == 2 and select(2, notes(i)) > 2, "in a container", said)
  inside = tonumber(select(2, r.TrackFX_GetNamedConfigParm(t, 1, "container_item.0")))
  check(not r.TrackFX_GetEnabled(t, 0) and r.TrackFX_GetEnabled(t, 1) and not r.TrackFX_GetEnabled(t, inside) and r.TrackFX_GetEnabled(t, 2), "the right ones are off")
  ask(t, "clear") check(r.TrackFX_GetEnabled(t, 0) and r.TrackFX_GetEnabled(t, inside), "and on again")
  log("6 done")
  -- Things that stop it
  r.TrackFX_SetEnabled(t, 2, true) r.SetMediaTrackInfo_Value(t, "I_FXEN", 0) good, said = ask(t, "write") check(not good and r.CountTakes(i) == 1, "effects off", said) r.SetMediaTrackInfo_Value(t, "I_FXEN", 1)
  r.SetMediaTrackInfo_Value(t, "B_MUTE", 1) good, said = ask(t, "write") check(good and r.GetMediaTrackInfo_Value(t, "B_MUTE") == 1, "a muted track works", said) r.SetMediaTrackInfo_Value(t, "B_MUTE", 0) ask(t, "clear")
  -- As it was played, with MIDI from another track, and writing while it plays
  t = new_track(NOTEFX, WRITER) param(t, 0, "Echo", 1) local from = new_track() r.CreateTrackSend(from, t) item(from, 4, 8, PLAIN) select_only()
  r.TrackFX_SetParam(t, 1, SOURCE, 1) r.SetEditCurPos2(0, 1.9, false, false) pause(.3) good, said = ask(t, "write") check(not good, "nothing played yet", said)
  r.GetSet_LoopTimeRange2(0, true, false, r.TimeMap2_QNToTime(0, 4), r.TimeMap2_QNToTime(0, 8), false) good, said = ask(t, "write") check(not good and said:find("Play"), "says to play it", said)
  r.OnPlayButtonEx(0) pause(2.6) check(r.GetPlayState() == 1, "playing")
  good, said = ask(t, "write") i = r.GetTrackMediaItem(t, 0) check(good and i and notes(i):find("^4%.0%d%d") and notes(i):find("6%.0%d%d%-"), "as it was played", said, i and notes(i) or "") log("  " .. said .. "  " .. (i and notes(i) or ""))
  check(near(r.GetCursorPositionEx(0), 1.9), "the cursor stays", r.GetCursorPositionEx(0)) local was = r.GetPlayPosition() pause(.4) check(r.GetPlayState() == 1 and r.GetPlayPosition() > was and was > 4, "it plays on", was, r.GetPlayPosition()) r.OnStopButtonEx(0)
  log("7 done")
  -- A lot of notes, and writing over and over
  r.SetTempoTimeSigMarker(0, -1, 0, -1, -1, 120, 4, 4, false) t = new_track(NOTEFX, WRITER) param(t, 0, "Echo", 1) local many = {} for n = 0, 5999 do many[#many + 1] = { 80 + n * .25, 80.2 + n * .25, 40 + n % 40 } end
  i = item(t, 80, 1580, many) select_only(i) pause(.3) local began = r.time_precise() good, said = ask(t, "write") local took = r.time_precise() - began check(good and took < 8, "a long item", said, took) log(("  %s  %.2f s"):format(said, took))
  e = item(t, 0, 4, PLAIN) r.MIDI_InsertNote(r.GetActiveTake(e), false, false, 0, 960, 0, 50, 90) select_only(e) ask(t, "write") first = notes(e)
  for n = 1, 12 do good = ask(t, n % 3 == 0 and "clear" or n % 3 == 1 and "preview" or "write") if not good then break end end check(good and r.CountTakes(e) == 1, "over and over") ask(t, "write") check(notes(e) == first and r.CountTakes(e) == 2, "and still the same")
  log("8 done")
  -- The rest of the suite, and keeping only what was written
  t = new_track("VST3:Chord Pads (Grayman)", "VST3:Groove Pool (Grayman)", WRITER) i = item(t, 0, 8, { { 0, 4, 36 }, { 4, 8, 41 } }) select_only(i) pause(.5) good, said = ask(t, "write") log("  " .. said .. "  " .. notes(i))
  check(good and select(2, notes(i)) >= 6 and notes(i):find("^0%.000"), "Chord Pads and Groove Pool", said) local kept = notes(i)
  r.Main_OnCommand(40131, 0) check(r.CountTakes(i) == 1 and notes(i) == kept, "cropped") good, said = ask(t, "clear") check(good and notes(i) == kept and r.TrackFX_GetEnabled(t, 0), "the notes are theirs now", said)
  log("9 done")
end

local run = coroutine.create(scenarios)
local function step()
  local ok, problem = coroutine.resume(run)
  if not ok then failed = failed + 1 log("ERROR " .. tostring(problem) .. debug.traceback(run)) end
  if coroutine.status(run) ~= "dead" then return r.defer(step) end
  r.OnStopButtonEx(0)
  local f = io.open(RESULT or "/tmp/writer_live.txt", "w") f:write(table.concat(lines, "\n"), ("\n%d checks, %d failed\nDONE\n"):format(checks, failed)) f:close()
end
step()
