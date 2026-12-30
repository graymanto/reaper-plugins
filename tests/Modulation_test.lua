-- Tests Modulation_lib.lua inside REAPER, in a new project tab that it closes again.
-- Run it as an action. Results go to REAPER's console, or to a file named by the global RESULT.
local r = reaper
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])")
local L = dofile(LIBRARY or dir .. "../Scripts/Grayman/Modulation_lib.lua")
local passed, failed, notes = 0, {}, {}
local function check(ok, what) if ok then passed = passed + 1 else failed[#failed + 1] = what .. " (line " .. debug.getinfo(2, "l").currentline .. ")" end end
local function near(a, b) return a and b and math.abs(a - b) < 1e-3 end

check(L.base64("aGVsbG8=") == "hello" and L.base64("aGVs\nbG8h") == "hello!" and L.base64("") == "", "base64")
local t = L.curve_targets('<CurveShaperState><ReaperMapping track="{A}" fx="{B}" parameter="index:3" name="Q &amp; &quot;gain&quot; &#176;" rangeStart="0.25" rangeEnd="0.5"/><ReaperMapping track="{C}" fx="{D}" parameter="1:gain" name="Gain" curve="2"/></CurveShaperState>')
check(#t == 2 and t[2].fx == "{D}" and t[2].number == 2 and t[2].to == 1, "its second target") t = t[1]
check(t and t.track == "{A}" and t.fx == "{B}" and t.parameter == "index:3" and t.name == 'Q & "gain" °' and t.from == .25 and t.to == .5, "CurveShaper's target")
check(#L.curve_targets("<CurveShaperState/>") == 0 and #L.curve_targets('<ReaperMapping track="" fx="" parameter=""/>') == 0, "no target")
check(L.trim(1.50, 2) == "1.5" and L.trim(100, 0) == "100" and L.trim(-24, 1) == "-24" and L.trim(0.25, 3) == "0.25", "numbers")
check(L.midi_name({ midi_msg = 176, midi_msg2 = 20, midi_chan = 0 }) == "CC 20" and L.midi_name({ midi_msg = 224, midi_msg2 = 0, midi_chan = 2 }) == "Pitch bend, channel 2", "MIDI names")

local home = r.EnumProjects(-1)
r.Main_OnCommand(40859, 0) -- new project tab
local project = r.EnumProjects(-1)
local ok, err = xpcall(function()
  local function track(name) local i = r.CountTracks(0) r.InsertTrackAtIndex(i, false) local tr = r.GetTrack(0, i) r.GetSetMediaTrackInfo_String(tr, "P_NAME", name, true) return tr end
  local function add(tr, name, input) local fx = r.TrackFX_AddByName(tr, name, input or false, -1) if fx < 0 then notes[#notes + 1] = name .. " isn't installed" return end if input then fx = fx + 0x1000000 end r.TrackFX_Show(tr, fx, 2) return fx end
  local function set(tr, fx, key, value) return r.TrackFX_SetNamedConfigParm(tr, fx, "param." .. key, tostring(value)) end
  local function get(tr, fx, key) local good, v = r.TrackFX_GetNamedConfigParm(tr, fx, "param." .. key) return good and tonumber(v) or nil end
  local function on(place) local found = {} for _, row in ipairs(L.scan()) do if row.place == place then found[#found + 1] = row end end return found end

  local a = track("A") local comp, eq = add(a, "ReaComp"), add(a, "ReaEQ") check(#L.scan() == 0, "nothing yet")
  -- LFO, with a baseline in the plugin's own units: ReaComp's threshold runs from 0 to 2
  set(a, comp, "0.lfo.active", 1) set(a, comp, "0.lfo.strength", .5) set(a, comp, "0.lfo.speed", 2) set(a, comp, "0.mod.baseline", .5)
  local rows = on("A") check(#rows == 1 and rows[1].lfo and rows[1].enabled and rows[1].fx_name == "ReaComp" and rows[1].param_name == "Threshold", "an LFO") local title, detail = L.describe(rows[1]) check(title == "LFO" and detail == "Sine, 2 Hz, 50%", "its words: " .. detail)
  local low, high = L.limits(rows[1]) check(low == 0 and high == 2, "units")
  r.TrackFX_SetParam(a, comp, 0, 1.7) set(a, comp, "0.mod.baseline", .5) L.set_enabled(rows[1], false) rows = on("A") check(#rows == 1 and not rows[1].enabled and rows[1].lfo.strength == .5, "off keeps its settings") check(near(r.TrackFX_GetParam(a, comp, 0), .5), "off goes back to the baseline")
  L.set_enabled(rows[1], true) rows = on("A") check(rows[1].enabled, "on again") L.set(rows[1], "lfo", "speed", 4) L.set(rows[1], "mod", "baseline", 1) check(get(a, comp, "0.lfo.speed") == 4 and get(a, comp, "0.mod.baseline") == 1 and rows[1].lfo.speed == 4 and rows[1].baseline == 1, "changing settings")
  -- Off, then changed in every way that makes REAPER forget it
  L.set_enabled(rows[1], false) r.TrackFX_SetParam(a, comp, 0, 1.9) rows = on("A") check(#rows == 1 and rows[1].kept and rows[1].lfo.speed == 4 and get(a, comp, "0.mod.active") == nil, "kept after the parameter is moved") L.set(rows[1], "lfo", "speed", 3) L.undo_point("speed") rows = on("A") check(rows[1].lfo.speed == 3 and not rows[1].enabled, "changed while off") L.set(rows[1], "lfo", "speed", 4)
  L.set_enabled(on("A")[1], true) rows = on("A") check(rows[1].enabled and not rows[1].kept and rows[1].lfo.speed == 4 and rows[1].lfo.strength == .5 and rows[1].baseline == 1, "all of it comes back") L.set_enabled(rows[1], false) r.Undo_DoUndo2(0) a = r.GetTrack(0, 0) rows = on("A") check(#rows == 1 and rows[1].enabled, "undo turns it on") L.set_enabled(rows[1], false) L.remove(on("A")[1]) check(#on("A") == 0, "removed while off") r.Undo_DoUndo2(0) a = r.GetTrack(0, 0) check(#on("A") == 1 and not on("A")[1].enabled, "undo brings back one that was off") L.set_enabled(on("A")[1], true)
  -- Several sources on one parameter are one row, and can go one at a time.
  set(a, comp, "0.acs.active", 1) rows = on("A") check(#rows == 1 and L.is(rows[1], "lfo") and L.is(rows[1], "acs") and not L.is(rows[1], "link") and L.describe(rows[1]) == "LFO + Audio", "two sources") L.remove(rows[1], "lfo") rows = on("A") check(#rows == 1 and not rows[1].lfo and rows[1].acs and rows[1].enabled, "one removed")
  L.remove(rows[1]) check(#on("A") == 0 and get(a, comp, "0.mod.active") ~= 1, "all removed") check(near(r.TrackFX_GetParam(a, comp, 0), 1), "and at rest") check(r.Undo_CanUndo2(0) == "Modulation: remove from Threshold", "undo name") r.Undo_DoUndo2(0) a = r.GetTrack(0, 0) check(#on("A") == 1, "undo brings it back") L.remove(on("A")[1])
  set(a, comp, "0.lfo.active", 1) set(a, comp, "0.lfo.temposync", 1) set(a, comp, "0.lfo.speed", 4) L.set_enabled(on("A")[1], false) L.set_enabled(on("A")[1], true) rows = on("A") check(select(2, L.describe(rows[1])):find("4 beats", 1, true), "beats survive") L.remove(rows[1])
  -- Links and MIDI
  set(a, eq, "1.plink.active", 1) set(a, eq, "1.plink.effect", comp) set(a, eq, "1.plink.param", 3) rows = on("A") check(#rows == 1 and L.is(rows[1], "link") and rows[1].plink.source.name == "ReaComp" and rows[1].plink.source.param_name == "Release" and #rows[1].problems == 0, "a link")
  L.set_enabled(rows[1], false) r.TrackFX_SetParam(a, eq, 1, .2) local tool = add(a, "ReaDelay") r.TrackFX_CopyToTrack(a, tool, a, 0, true) rows = on("A") check(#rows == 1 and rows[1].plink.effect == 1 and rows[1].plink.source.name == "ReaComp", "a link that is off follows its plugin") L.set_enabled(rows[1], true) r.TrackFX_Delete(a, 0) rows = on("A") check(rows[1].enabled and rows[1].plink.source.name == "ReaComp" and get(a, eq, "1.plink.effect") == comp, "and works again")
  set(a, eq, "1.plink.param", 5000) rows = on("A") check(#rows[1].problems == 1 and L.is(rows[1], "problem"), "a missing parameter") set(a, eq, "1.plink.param", 3) r.TrackFX_SetOffline(a, comp, true) check(#on("A")[1].problems == 1, "an offline source") r.TrackFX_SetOffline(a, comp, false)
  set(a, eq, "4.plink.active", 1) set(a, eq, "4.plink.effect", -100) set(a, eq, "4.plink.midi_msg", 176) set(a, eq, "4.plink.midi_msg2", 7) rows = on("A") check(#rows == 2 and L.is(rows[2], "midi") and not L.is(rows[2], "link") and select(2, L.describe(rows[2])) == "CC 7, 100%", "MIDI")
  -- Parameters under an envelope aren't moved when modulation goes.
  local eq2 = add(a, "ReaEQ") r.GetFXEnvelope(a, eq2, 1, true) set(a, eq2, "1.lfo.active", 1) set(a, eq2, "1.mod.baseline", .1) local before = r.TrackFX_GetParam(a, eq2, 1) rows = on("A") L.set_enabled(rows[3], false) check(near(r.TrackFX_GetParam(a, eq2, 1), before), "an envelope decides") r.TrackFX_Delete(a, eq2)
  -- Everywhere effects can be
  local input = add(a, "ReaEQ", true) set(a, input, "1.lfo.active", 1) check(#on("A, input") == 1, "input effects") local master = r.GetMasterTrack(0) local m = add(master, "ReaEQ") set(master, m, "1.lfo.active", 1) check(#on("Master") == 1, "master")
  local item = r.AddMediaItemToTrack(a) local take = r.AddTakeToMediaItem(item) r.GetSetMediaItemTakeInfo_String(take, "P_NAME", "Riff", true) local x = r.TakeFX_AddByName(take, "ReaEQ", -1) r.TakeFX_Show(take, x, 2) r.TakeFX_SetNamedConfigParm(take, x, "param.1.lfo.active", "1") rows = on("A, item Riff") check(#rows == 1 and rows[1].fx_name == "ReaEQ", "effects on items")
  L.set_enabled(rows[1], false) rows = on("A, item Riff") check(#rows == 1 and rows[1].kept and rows[1].lfo and select(2, r.TakeFX_GetNamedConfigParm(take, x, "param.1.mod.active")) ~= "1", "switching those off") L.set_enabled(rows[1], true) check(on("A, item Riff")[1].enabled, "and on")
  -- Containers: links inside count from the container, and links from outside go through its own parameters.
  local b = track("B") add(b, "ReaComp") add(b, "ReaEQ") set(b, 1, "1.plink.active", 1) set(b, 1, "1.plink.effect", 0) set(b, 1, "1.plink.param", 2) add(b, "Container") r.TrackFX_CopyToTrack(b, 1, b, 0x2000000 + 4 * 1 + 2, true)
  rows = on("B") check(#rows == 1 and rows[1].plink.source.name == "ReaComp" and rows[1].fx_name == "ReaEQ" and rows[1].param_name == "Gain-Low Shelf", "a link from outside a container") r.TrackFX_CopyToTrack(b, 0, b, 0x2000000 + 3 * 2 + 1, true)
  local c = track("C") add(c, "Container") add(c, "ReaComp") add(c, "ReaEQ") r.TrackFX_CopyToTrack(c, 1, c, 0x2000000 + 4 + 1, true) r.TrackFX_CopyToTrack(c, 1, c, 0x2000000 + 3 * 2 + 1, true)
  local items = {} for i = 0, 1 do items[i] = tonumber(select(2, r.TrackFX_GetNamedConfigParm(c, 0, "container_item." .. i))) end check(items[1] ~= nil, "two in a container")
  if items[1] then set(c, items[1], "1.plink.active", 1) set(c, items[1], "1.plink.effect", 0) set(c, items[1], "1.plink.param", 2) rows = on("C") check(#rows == 1 and rows[1].plink.source and rows[1].plink.source.name == "ReaComp" and rows[1].plink.source.fx == items[0], "a link between two in a container") end
  -- The suite's own plugins keep a record of their links, so those are removed there.
  local d = track("D") local rack = add(d, "Rack Manager") if rack then local e = add(d, "ReaEQ") set(d, e, "1.plink.active", 1) set(d, e, "1.plink.effect", rack) set(d, e, "1.plink.param", 0) rows = on("D") check(rows[1].owner == "Rack Manager" and not L.remove(rows[1]) and #on("D") == 1, "Rack Manager's link stays") end
  local d = track("Env") local rack = add(d, "Envelope Follower") if rack then local e = add(d, "ReaEQ") set(d, e, "1.plink.active", 1) set(d, e, "1.plink.effect", rack) set(d, e, "1.plink.param", 0) rows = on("Env") check(rows[1].owner == "Envelope Follower" and not L.remove(rows[1]) and #on("Env") == 1, "Envelope Follower link stays") end
  local d = track("Hub") local rack = add(d, "VST3:ModHub") if rack then local e = add(d, "ReaEQ") set(d, e, "1.plink.active", 1) set(d, e, "1.plink.effect", rack) set(d, e, "1.plink.param", 0) rows = on("Hub") check(rows[1].owner == "ModHub" and not L.remove(rows[1]) and #on("Hub") == 1, "ModHub link stays") end
  local d = track("Curve") local rack = add(d, "VST3:CurveShaper") if rack then
    local e, out = add(d, "ReaEQ"), nil for p = 0, 100 do if select(2, r.TrackFX_GetParamName(d, rack, p)) == "Output 1" then out = p end end
    set(d, e, "1.plink.active", 1) set(d, e, "1.plink.effect", rack) set(d, e, "1.plink.param", out or 0) rows = on("Curve") check(out and rows[1].owner == "CurveShaper" and not L.remove(rows[1]) and #on("Curve") == 1, "CurveShaper link stays")
    set(d, e, "1.plink.param", 12) rows = on("Curve") check(not rows[1].owner and L.remove(rows[1]) and #on("Curve") == 0, "but not one made by hand") end
  -- CurveShaper keeps its targets on other tracks in its state.
  local curve = add(d, "CurveShaper") if curve then check(#on("D") == (rack and 1 or 0), "no target, no row") end
  -- A big project
  for i = 1, 100 do local tr = track("Big " .. i) for _ = 1, 3 do local fx = add(tr, "ReaEQ") set(tr, fx, "1.lfo.active", 1) end end
  local start = r.time_precise() local n = #L.scan() notes[#notes + 1] = ("Reading %d modulations on %d tracks took %.0f ms"):format(n, r.CountTracks(0), (r.time_precise() - start) * 1000)
end, debug.traceback)
r.SelectProjectInstance(project)
r.Main_openProject("noprompt:template:") -- an empty project, so closing asks nothing
r.Main_OnCommand(40860, 0) -- close this tab
r.SelectProjectInstance(home)
if not ok then failed[#failed + 1] = err end
local text = ("%d checks passed, %d failed\n%s\n%s\n"):format(passed, #failed, table.concat(failed, "\n"), table.concat(notes, "\n"))
if RESULT then local f = io.open(RESULT, "w") f:write(text, "DONE\n") f:close() else r.ShowConsoleMsg(text) end
