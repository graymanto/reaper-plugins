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
  local c = L.read(t)[4] local knobs, own = L.knobs(t, c)
  check(c.plugin:find("ReaComp") and #knobs == 8 and not own and L.param_name(t, c.fx, knobs[5]):lower():find("knee"), "ReaComp's controls: " .. tostring(L.param_name(t, c.fx, knobs[5] or 0)))
  local before, was_own = L.knobs(t, c) L.save_knobs(t, c, { 3, 1 }) knobs, own = L.knobs(t, c) check(own and #knobs == 2 and knobs[1] == 3 and knobs[2] == 1, "chosen controls")
  L.save_knobs(t, c, {}) knobs, own = L.knobs(t, c) check(own and #knobs == 0, "none at all") L.reset_knobs(t, c) knobs, own = L.knobs(t, c) check(not own and #knobs == 8, "back to the usual ones") if was_own then L.save_knobs(t, c, before) end
  L.set(t, c.fx, 1, .5) L.finish(t, c.fx, 1) check(math.abs(L.value(t, c.fx, 1) - .5) < .01, "a control")
  r.TrackFX_SetNamedConfigParm(t, c.fx, "param.0.lfo.active", "1") check(L.modulated(t, c.fx, 0) and not L.modulated(t, c.fx, 1), "modulated")
  L.set(t, c.fx, 0, .25, true) check(math.abs(L.value(t, c.fx, 0, true) - .25) < .001, "baseline") check(L.modulated(t, c.fx, 0), "still modulated")
  r.TrackFX_SetNamedConfigParm(t, c.fx, "param.0.lfo.active", "0") r.TrackFX_SetNamedConfigParm(t, c.fx, "param.0.mod.active", "0")
  local rack = add("Rack Manager")
  if rack >= 0 then local list = L.default_knobs(t, rack, "VST3: Rack Manager (Grayman)") local names = {} for _, p in ipairs(list) do names[#names + 1] = L.param_name(t, rack, p) end check(#list == 8 and names[1]:find("Macro 1") and names[8]:find("Macro 8"), "macros: " .. table.concat(names, ", ")) end
  for _, n in ipairs({ "ModHub", "Note FX", "CurveShaper" }) do local fx = add(n) if fx >= 0 then local names = {} for _, p in ipairs(L.default_knobs(t, fx, select(2, r.TrackFX_GetFXName(t, fx)))) do names[#names + 1] = L.param_name(t, fx, p) .. (L.is_switch(t, fx, p) and "*" or "") end notes[#notes + 1] = n .. ": " .. table.concat(names, ", ") check(#names == 8, n) end end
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
