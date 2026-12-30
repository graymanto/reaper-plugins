-- Tests Device_lib.lua inside REAPER, in a new project tab that it closes again.
-- Run it as an action. Results go to REAPER's console, or to a file named by the global RESULT.
local r = reaper
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])")
local L = dofile(dir .. "../Scripts/Grayman/Device_lib.lua")
local passed, failed, notes = 0, {}, {}
local function check(ok, what) if ok then passed = passed + 1 else failed[#failed + 1] = what .. " (line " .. debug.getinfo(2, "l").currentline .. ")" end end

local home = r.EnumProjects(-1)
r.Main_OnCommand(40859, 0) -- new project tab
local project = r.EnumProjects(-1)
if project == home then return end
local ok, err = xpcall(function()
  r.InsertTrackAtIndex(0, false)
  local t = r.GetTrack(0, 0)
  local function add(name) local fx = r.TrackFX_AddByName(t, name, false, -1) if fx >= 0 then r.TrackFX_Show(t, fx, 2) end return fx end
  -- A letter for each effect, brackets for containers.
  local letters = {}
  local function shape(list)
    list = list or L.read(t)
    local s = ""
    for _, e in ipairs(list) do s = s .. (letters[e.guid] or "?") if e.children then s = s .. "(" .. shape(e.children) .. ")" end end
    return s
  end
  local function at(letter) local found L.each(L.read(t), function(e) if letters[e.guid] == letter then found = e end end) return found end
  -- Lists have to come from the same reading as the effect.
  local function drop(letter, into, gap, copy)
    local all, e, list = L.read(t)
    L.each(all, function(x) if letters[x.guid] == letter then e = x end if letters[x.guid] == into then list = x.children end end)
    return L.drop(t, e, into and list or all, gap, copy)
  end
  for i, n in ipairs({ "ReaEQ", "ReaComp", "ReaDelay", "Container", "Container", "ReaGate" }) do letters[r.TrackFX_GetFXGUID(t, add(n))] = ("abcXYg"):sub(i, i) end
  check(shape() == "abcX()Y()g", "at first " .. shape())
  local function step(want, ...) local done = drop(...) check(done and shape() == want, "wanted " .. want .. ", got " .. shape()) end
  step("bacX()Y()g", "a", nil, 2) step("abcX()Y()g", "a", nil, 0)
  step("bcX(a)Y()g", "a", "X", 0) step("cX(ab)Y()g", "b", "X", 1) step("cX(ba)Y()g", "b", "X", 0)
  step("cX(ab)Y()g", "a", "X", 0) step("X(ab)Y(c)g", "c", "Y", 0) step("X(b)Y(ca)g", "a", "Y", 1)
  step("X(bY(ca))g", "Y", "X", 1) step("X(bY(cga))", "g", "Y", 1) step("X(gbY(ca))", "g", "X", 0) step("X(gY(cba))", "b", "Y", 1)
  step("aX(gY(cb))", "a", nil, 0) step("aX(gY(bc))", "c", "Y", 2) step("aY(bc)X(g)", "Y", nil, 1)
  local all = L.read(t)
  check(not L.can_drop(all[2], all[2].children, 0) and not L.can_drop(all[1], all, 0) and not L.can_drop(all[1], all, 1) and L.can_drop(all[1], all, 2), "places that change nothing")
  drop("X", "Y", 0) all = L.read(t)
  check(shape() == "aY(X(g)bc)" and not L.can_drop(all[2], all[2].children[1].children, 0), "a container can't go inside itself")
  r.Undo_DoUndo2(0) check(shape() == "aY(bc)X(g)", "undone: " .. shape())
  drop("b", nil, 3, true) check(shape() == "aY(bc)X(g)?", "copied: " .. shape())
  L.each(L.read(t), function(e) check(r.TrackFX_GetFXGUID(t, e.fx) == e.guid, "ids") end)

  -- Controls
  local c = L.read(t)[4] local function first() local pages, chosen = L.pages(t, c) return pages[1].list, chosen, pages end
  local knobs, own, pages = first()
  check(c.plugin:find("ReaComp") and #knobs == 8 and not own and L.param_name(t, c.fx, knobs[5]):lower():find("knee"), "ReaComp's controls: " .. tostring(L.param_name(t, c.fx, knobs[5] or 0)))
  local _, was_own, before = first() L.save_pages(t, c, { { name = "Mine; all|mine", list = { 3, 1 } }, { name = "", list = {} } }) knobs, own, pages = first() check(#pages == 2 and pages[1].name == "Mine  all mine" and pages[2].name == "Page 2" and #pages[2].list == 0, "page names") check(own and #knobs == 2 and knobs[1] == 3 and knobs[2] == 1, "chosen controls")
  local ident = select(2, r.TrackFX_GetNamedConfigParm(t, c.fx, "fx_ident")):gsub("^.*[/\\]", "") r.SetExtState("GraymanDeviceStrip", "knobs_" .. ident:gsub("[^%w%.%-_]", "_"), "2,0", false) knobs, own, pages = first() check(own and #pages == 1 and pages[1].name == "Main" and knobs[1] == 2 and knobs[2] == 0, "a choice saved by 0.1")
  L.reset_pages(t, c) knobs, own, pages = first() check(not own and #knobs == 8 and #pages > 1 and pages[2].name == "Page 2", "back to the usual ones") if was_own then L.save_pages(t, c, before) end
  L.set(t, c.fx, 1, .5) L.finish(t, c.fx, 1) check(math.abs(L.value(t, c.fx, 1) - .5) < .01, "a control")
  r.TrackFX_SetNamedConfigParm(t, c.fx, "param.0.lfo.active", "1") check(L.modulated(t, c.fx, 0) and not L.modulated(t, c.fx, 1), "modulated")
  L.set(t, c.fx, 0, .25, true) check(math.abs(L.value(t, c.fx, 0, true) - .25) < .001, "baseline") check(L.modulated(t, c.fx, 0), "still modulated")
  r.TrackFX_SetNamedConfigParm(t, c.fx, "param.0.lfo.active", "0") r.TrackFX_SetNamedConfigParm(t, c.fx, "param.0.mod.active", "0")
  local env = add("Envelope Follower")
  if env >= 0 then local pages = L.default_pages(t, env, "VST3: Envelope Follower (Grayman)") check(#pages == 1 and #pages[1].list == 8 and L.param_name(t, env, pages[1].list[1]) == "Attack", "Envelope Follower shows its controls, not its outputs") end
  local eq = add("VST3:DynEQ")
  if eq >= 0 then local pages = L.default_pages(t, eq, "VST3: DynEQ (Grayman)") check(#pages == 9 and #pages[1].list == 8 and L.param_name(t, eq, pages[2].list[4]) == "2 Range" and #pages[9].list == 3, "DynEQ has a page for each band") end
    local curve = add("VST3:CurveShaper")
    if curve >= 0 then local pages = L.default_pages(t, curve, "VST3: CurveShaper (CurveShaper)") check(#pages == 4 and #pages[1].list == 8 and #pages[4].list == 8 and L.param_name(t, curve, pages[1].list[1]) == "Depth" and L.param_name(t, curve, pages[4].list[1]) == "Curve 4 Depth", "CurveShaper has a page for each curve") end
  local hub = add("VST3:ModHub")
  if hub >= 0 then local pages = L.default_pages(t, hub, "VST3: ModHub (Grayman)") check(#pages == 2 and #pages[1].list == 8 and #pages[2].list == 8 and L.param_name(t, hub, pages[1].list[1]) == "Scene", "ModHub shows its scene and knobs, not its outputs") end
  local rack = add("Rack Manager")
  if rack >= 0 then local pages = L.default_pages(t, rack, "VST3: Rack Manager (Grayman)") local list = pages[1].list check(#pages == 1, "only macros") local names = {} for _, p in ipairs(list) do names[#names + 1] = L.param_name(t, rack, p) end check(#list == 8 and names[1]:find("Macro 1") and names[8]:find("Macro 8"), "macros: " .. table.concat(names, ", ")) end
  for _, n in ipairs({ "JS:ModHub_Hub", "Note FX", "CurveShaper", "ReaEQ", "ReaDelay" }) do local fx = add(n) if fx >= 0 then local names = {} for _, g in ipairs(L.default_pages(t, fx, select(2, r.TrackFX_GetFXName(t, fx)))) do names[#names + 1] = g.name .. " " .. #g.list end notes[#notes + 1] = n .. ": " .. table.concat(names, ", ") check(#names > 1, n) end end
  local n = r.TrackFX_GetCount(t) L.remove(t, L.read(t)[1]) check(r.TrackFX_GetCount(t) == n - 1, "removed") r.Undo_DoUndo2(0) check(r.TrackFX_GetCount(t) == n, "and back")
  local start = r.time_precise() for _ = 1, 20 do L.read(t) end notes[#notes + 1] = ("Reading a chain of %d took %.2f ms"):format(n, (r.time_precise() - start) * 50)
end, debug.traceback)
r.SelectProjectInstance(project)
r.Main_openProject("noprompt:template:") -- an empty project, so closing asks nothing
r.Main_OnCommand(40860, 0) -- close this tab
r.SelectProjectInstance(home)
if not ok then failed[#failed + 1] = err end
local text = ("%d checks passed, %d failed\n%s\n%s\n"):format(passed, #failed, table.concat(failed, "\n"), table.concat(notes, "\n"))
if RESULT then local f = io.open(RESULT, "w") f:write(text, "DONE\n") f:close() else r.ShowConsoleMsg(text) end
