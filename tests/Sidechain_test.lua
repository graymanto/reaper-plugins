-- Tests Sidechain_lib.lua inside REAPER, in a new project tab that it closes again.
-- Run it as an action. Results go to REAPER's console, or to a file named by the global RESULT.
-- Checks on plugins that aren't installed are skipped, and reported.
local r = reaper
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])")
local L = dofile(LIBRARY or dir .. "../Scripts/Grayman/Sidechain_lib.lua")
local passed, failed, notes = 0, {}, {}
local function check(ok, what) if ok then passed = passed + 1 else failed[#failed + 1] = what .. " (line " .. debug.getinfo(2, "l").currentline .. ")" end end

-- Names, without REAPER
for _, n in ipairs({ "Auxiliary Input L", "Aux #1 R", "Aux L", "Sidechain", "Sidechain 3", "Side-Chain Left", "SC1 L (3)", "SC", "aux R", "Key Input", "Ext In L" }) do check(L.is_sidechain_pin(n), n) end
for _, n in ipairs({ "Input L", "In 3", "Main Input L", "main R", "Input 4", "Descant", "Left", "", "Text", "Next" }) do check(not L.is_sidechain_pin(n), "not " .. n) end
local g = L.group_pins({ "Input L", "Input R", "Sidechain" }) check(#g == 1 and g[1].first == 2 and g[1].count == 1 and g[1].name == "Sidechain", "one mono pin")
g = L.group_pins({ "In 1", "In 2", "In 3", "In 4", "Sidechain 1", "Sidechain 2", "Sidechain 3", "Sidechain 4" }) check(#g == 2 and g[1].first == 4 and g[2].first == 6 and g[2].name == "Sidechain 3/4", "two pairs of one name")
g = L.group_pins({ "Input L", "Input R", "SC1 L (3)", "SC1 R (4)", "SC2 L (5)", "SC2 R (6)" }) check(#g == 2 and g[1].name == "SC1" and g[2].name == "SC2", "numbered inputs")
check(#L.group_pins({ "Input 1", "Input 2", "Input 3", "Input 4" }) == 0, "surround isn't a sidechain") check(#L.group_pins({}) == 0, "no pins")
local function detector(name, ...) local t = {} for i, text in ipairs({ ... }) do t[i] = { i / 10, text } end return L.detector_values(name, t) end
check(detector("Sidechain Mode", "Int SC", "Ext SC", "Int SC (Flat)") == .2, "Ext SC") check(detector("External Side", "Off External Side", "On External Side") == .2, "on and off")
check(detector("Detector Input", "main", "aux (use with caution!)", "feedback") == .2, "aux") check(not detector("Side Out", "Off Side Out", "On Side Out"), "an output isn't a switch")
check(not detector("Side Stereo Swap", "Off", "On"), "stereo side") check(not detector("Sidechain Listen", "Off", "On"), "listen") check(not detector("SC Filter", "Int", "Ext"), "filter") check(not detector("Text", "Off", "On"), "ext inside a word")
check(L.short_name("VST3: MCompressor (MeldaProduction)") == "MCompressor" and L.short_name("Glue") == "Glue", "short names")

local home = r.EnumProjects(-1)
r.Main_OnCommand(40859, 0) -- new project tab
local project = r.EnumProjects(-1)
local ok, err = xpcall(function()
  local function track(name) local i = r.CountTracks(0) r.InsertTrackAtIndex(i, false) local t = r.GetTrack(0, i) r.GetSetMediaTrackInfo_String(t, "P_NAME", name, true) return t end
  local function add(t, name) local fx = r.TrackFX_AddByName(t, name, false, -1) if fx < 0 then notes[#notes + 1] = name .. " isn't installed" return end r.TrackFX_Show(t, fx, 2) local list = L.listeners(t) return list[#list] end
  local function value(t, k) return math.floor(r.GetMediaTrackInfo_Value(t, k)) end
  local kick, snare, bass = track("Kick"), track("Snare"), track("Bass")

  local comp = add(bass, "ReaComp") check(#comp.inputs == 1 and comp.inputs[1].first == 2 and comp.inputs[1].count == 2, "ReaComp's input")
  check(not L.detector(bass, comp.fx).active, "ReaComp starts on its own input") check(#L.scan() == 0, "nothing yet")
  check(L.connect(kick, comp, comp.inputs[1]) == true, "connect") check(L.detector(bass, comp.fx).active, "detector on")
  check(value(bass, "I_NCHAN") == 4 and value(bass, "C_MAINSEND_NCH") == 2, "channels, and only 1/2 to the parent")
  local rows = L.scan() check(#rows == 1 and rows[1].src == kick and rows[1].dst == bass and rows[1].receive.pair == 2 and #rows[1].problems == 0, "one clean row")
  check(L.connect(kick, comp, comp.inputs[1]) == true and #L.scan() == 1, "connecting twice changes nothing")
  local bad, why = L.connect(bass, comp, comp.inputs[1]) check(not bad and why:find("itself"), "itself")
  local gate = add(kick, "ReaGate") bad, why = L.connect(bass, gate, gate.inputs[1]) check(not bad and why:find("feedback"), "feedback") check(#L.scan() == 1, "a refusal leaves nothing behind")

  -- A second plugin with its own trigger gets its own channels.
  local gate2 = add(bass, "ReaGate") check(L.connect(snare, gate2, gate2.inputs[1]) == true, "second plugin")
  rows = L.scan() check(#rows == 2 and rows[2].receive.pair == 3 and value(bass, "I_NCHAN") == 6 and value(bass, "C_MAINSEND_NCH") == 2, "its own pair") check(#rows[1].problems == 0 and #rows[2].problems == 0, "both clean")
  -- Two triggers on one input are mixed on its channels.
  local function hears(e) local list = {} for _, row in ipairs(L.scan()) do if row.e and row.e.guid == e.guid then list[#list + 1] = L.track_name(row.src) end end table.sort(list) return table.concat(list, " ") end
  check(L.connect(snare, comp, comp.inputs[1]) == true, "snare to both") check(hears(comp) == "Kick Snare" and hears(gate2) == "Snare" and r.GetTrackNumSends(bass, -1) == 2, "added to the kick, on the send it had")
  rows = L.scan() for _, row in ipairs(rows) do if row.src == snare and row.e.guid == comp.guid then L.disconnect(row, rows) break end end check(hears(comp) == "Kick" and hears(gate2) == "Snare" and L.detector(bass, comp.fx).active, "and taken away again")
  local third = add(bass, "ReaComp") check(L.connect(snare, third, third.inputs[1]) == true and hears(third) == "Snare" and hears(comp) == "Kick", "an unused plugin doesn't pick up the kick on 3/4") r.TrackFX_Delete(bass, third.fx) rows = L.scan()

  -- Each fault is found and repaired.
  while #rows > 0 do L.disconnect(rows[1], rows) rows = L.scan() end check(not L.detector(bass, comp.fx).active and r.GetTrackNumSends(bass, -1) == 0, "disconnecting everything")
  check(L.connect(kick, comp, comp.inputs[1]) == true, "again") local d = L.detector(bass, comp.fx) rows = L.scan() local pair = rows[1].receive.pair
  for name, damage in pairs({ detector = function() r.TrackFX_SetParamNormalized(bass, comp.fx, d.param, d.off) end, channels = function() r.SetMediaTrackInfo_Value(bass, "I_NCHAN", 2) end,
      parent = function() r.SetMediaTrackInfo_Value(bass, "C_MAINSEND_NCH", 0) end }) do
    r.SetMediaTrackInfo_Value(bass, "I_NCHAN", math.max(4, pair * 2)) damage() rows = L.scan() check(#rows == 1 and #rows[1].problems >= 1 and rows[1].problems[1].fix, "finds: " .. name)
    L.fix(rows[1]) rows = L.scan() check(#rows == 1 and #rows[1].problems == 0, "repairs: " .. name) end
  r.TrackFX_SetPinMappings(bass, comp.fx, 0, 2, 0, 0) r.TrackFX_SetPinMappings(bass, comp.fx, 0, 3, 0, 0) r.TrackFX_Delete(bass, gate2.fx)
  rows = L.scan() check(#rows == 1 and not rows[1].e and rows[1].problems[1].text:find("Nothing"), "a trigger nobody hears")

  -- One trigger, two plugins: one send, and removing one leaves the other.
  local lead = track("Lead") local one, two = add(lead, "ReaComp"), add(lead, "ReaGate") L.connect(kick, one, one.inputs[1]) L.connect(kick, two, two.inputs[1]) check(r.GetTrackNumSends(lead, -1) == 1, "one send for two plugins")
  local mine = {} for _, row in ipairs(L.scan()) do if row.dst == lead then mine[#mine + 1] = row end end check(#mine == 2, "both listed") L.disconnect(mine[1], mine) check(r.GetTrackNumSends(lead, -1) == 1 and not L.detector(lead, one.fx).active and L.detector(lead, two.fx).active, "one removed") check(#mine == 2, "")
  -- Two triggers, one plugin
  local pad = track("Pad") local three = add(pad, "ReaComp") L.connect(kick, three, three.inputs[1]) L.connect(snare, three, three.inputs[1]) mine = {} for _, row in ipairs(L.scan()) do if row.dst == pad then mine[#mine + 1] = row end end
  check(#mine == 2 and mine[1].receive.pair == mine[2].receive.pair and value(pad, "I_NCHAN") == 4, "mixed on one pair") L.disconnect(mine[1], mine) check(L.detector(pad, three.fx).active and r.GetTrackNumSends(pad, -1) == 1, "one trigger left")
  -- Channels that are already in use
  local wide = track("Wide") r.SetMediaTrackInfo_Value(wide, "I_NCHAN", 4) local s = r.CreateTrackSend(snare, wide) r.SetTrackSendInfo_Value(snare, 0, s, "I_DSTCHAN", 2) r.SetTrackSendInfo_Value(snare, 0, s, "I_SRCCHAN", 2 << 10)
  local four = add(wide, "ReaComp") L.connect(kick, four, four.inputs[1]) check(value(wide, "I_NCHAN") == 8 and L.heard(four, four.inputs[1]) == 3 << 6, "clear of a 4-channel receive on 3-6")
  -- Inside containers, two deep
  local rack = track("Rack") local box = r.TrackFX_AddByName(rack, "Container", false, -1) r.TrackFX_AddByName(rack, "ReaComp", false, -1) r.TrackFX_CopyToTrack(rack, 1, rack, 0x2000000 + (box + 1) + 3, true)
  r.TrackFX_AddByName(rack, "Container", false, -1) r.TrackFX_CopyToTrack(rack, 0, rack, 0x2000000 + 2 + 3, true) for fx = 0, r.TrackFX_GetCount(rack) - 1 do r.TrackFX_Show(rack, fx, 2) end
  local deep = L.listeners(rack)[1] check(deep and #deep.around == 2, "two containers deep")
  if deep then check(L.connect(snare, deep, deep.inputs[1]) == true, "connect inside") deep = L.listeners(rack)[1] check(L.heard(deep, deep.inputs[1]) == 3 << 2, "heard through both") rows = {} for _, row in ipairs(L.scan()) do if row.dst == rack then rows[#rows + 1] = row end end check(#rows == 1 and #rows[1].problems == 0, "clean inside") end
  -- Other makers' plugins
  for _, name in ipairs({ "TDR Nova", "ZL Compressor", "MCompressor", "kHs Compressor", "VoxDucker" }) do
    local t = track(name) local e = add(t, name)
    if e then check(L.connect(kick, e, e.inputs[1]) == true and L.detector_on(e) and L.heard(e, e.inputs[1]) == 3 << 2, name) end
  end
  -- DynEQ has four sidechain inputs and its own Manager
  local eq_track = track("EQ") local eq = add(eq_track, "JS: DynEQ")
  if eq then check(#eq.inputs == 4 and eq.inputs[3].name == "SC3", "DynEQ's inputs") check(L.connect(kick, eq, eq.inputs[3]) == true and L.heard(eq, eq.inputs[3]) & L.receives(eq_track)[1].mask ~= 0, "DynEQ's third input") end
  -- A trigger whose fader is down still works before the fader, but its level can't be read.
  local quiet = track("Quiet") local q = add(quiet, "ReaComp") L.connect(kick, q, q.inputs[1]) for _, row in ipairs(L.scan()) do if row.dst == quiet then
    r.SetMediaTrackInfo_Value(kick, "D_VOL", 0) check(L.arriving(row) == nil, "level unknown") L.set_send(row, "I_SENDMODE", 0) check(L.arriving(row) == -150, "silent after the fader") r.SetMediaTrackInfo_Value(kick, "D_VOL", 1) end end
  -- The quick action, with its menu answered for it
  local x, y = track("Hat"), track("Synth") local comp2 = add(y, "ReaComp") r.SetOnlyTrackSelected(x) r.SetTrackSelected(y, true)
  local real_menu, menu = gfx.showmenu gfx.showmenu = function(text) menu = text return 1 end dofile((LIBRARY or dir .. "../Scripts/Grayman/Sidechain_lib.lua"):gsub("Sidechain_lib", "Sidechain_Connect")) gfx.showmenu = real_menu
  check(menu:find("^Hat to Synth: ReaComp|") and L.detector(y, comp2.fx).active and r.GetTrackNumSends(y, -1) == 1, "quick action")
  -- A big project
  for i = 1, 60 do local t = track("Big " .. i) r.TrackFX_AddByName(t, "ReaEQ", false, -1) r.TrackFX_AddByName(t, "ReaComp", false, -1) for fx = 0, 1 do r.TrackFX_Show(t, fx, 2) end local e = L.listeners(t)[1] L.connect(kick, e, e.inputs[1]) end
  local start = r.time_precise() local many = #L.scan() notes[#notes + 1] = ("Reading %d sidechains took %.1f ms"):format(many, (r.time_precise() - start) * 1000)
  local new = track("New") check(L.connect_new(kick, new, "ReaComp") == true and #L.listeners(new) == 1, "adds a plugin") check(not L.connect_new(kick, track("None"), "ReaEQ"), "one with no sidechain")
end, debug.traceback)
r.SelectProjectInstance(project)
r.Main_openProject("noprompt:template:") -- an empty project, so closing asks nothing
r.Main_OnCommand(40860, 0) -- close this tab
r.SelectProjectInstance(home)
if not ok then failed[#failed + 1] = err end
local text = ("%d checks passed, %d failed\n%s\n%s\n"):format(passed, #failed, table.concat(failed, "\n"), table.concat(notes, "\n"))
if RESULT then local f = io.open(RESULT, "w") f:write(text, "DONE\n") f:close() else r.ShowConsoleMsg(text) end
