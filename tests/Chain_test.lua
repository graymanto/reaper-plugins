-- Tests for Chain_lib.lua. Run as an action in REAPER. It works in a new project tab.
local here = debug.getinfo(1, "S").source:match("^@(.*[/\\])")
local r = reaper
local D = dofile(here .. "../Scripts/Grayman/Device_lib.lua")
local K = dofile(here .. "../Scripts/Grayman/Chain_lib.lua")(D)
local out, passed, failed = {}, 0, 0
local function check(ok, what) if ok then passed = passed + 1 else failed = failed + 1 out[#out + 1] = ("FAILED: %s (line %d)"):format(what, debug.getinfo(2, "l").currentline) end end
r.Main_OnCommand(41929, 0)
r.InsertTrackAtIndex(0, false)
local t = r.GetTrack(0, 0)
r.SetOnlyTrackSelected(t)
-- "EQ [Comp|Delay] Gate": one step after another, with parallel paths between bars
local SHORT = { ["ReaEQ"] = "EQ", ["ReaComp"] = "Comp", ["ReaDelay"] = "Delay", ["ReaGate"] = "Gate", ["Volume Adjustment"] = "Vol", ["ReaVerbate"] = "Verb", ["Level Tap"] = "." }
local function show(list)
  local steps = {}
  for i, s in ipairs(K.steps(list or D.read(t))) do
    local names = {}
    for k, e in ipairs(s) do local n = D.short_name(e.name) names[k] = (SHORT[n] or n) .. (e.children and "{" .. show(e.children) .. "}" or "") end
    steps[i] = #s > 1 and "[" .. table.concat(names, "|") .. "]" or names[1]
  end
  return table.concat(steps, " ")
end
local function is(want) local got = show() if got == want then passed = passed + 1 else failed = failed + 1 out[#out + 1] = ("FAILED line %d: wanted %s, got %s"):format(debug.getinfo(2, "l").currentline, want, got) end end
local function get(name) local found D.each(D.read(t), function(e) if (SHORT[D.short_name(e.name)] or D.short_name(e.name)) == name and not found then found = e end end) return found end

local ok, problem = xpcall(function()
  K.add(t, "ReaEQ", { step = 0 }) K.add(t, "ReaGate", { step = 9 }) K.add(t, "ReaComp", { step = 1 }) is "EQ Comp Gate"
  check(r.Undo_CanUndo2(0) == "Add ReaComp", "undo name") K.add(t, "ReaDelay", { beside = get "Comp".guid }) is "EQ [Comp|Delay] Gate"
  r.Undo_DoUndo2(0) is "EQ Comp Gate" r.Undo_DoRedo2(0) is "EQ [Comp|Delay] Gate"
  K.add(t, "ReaVerbate", { beside = get "Comp".guid }) is "EQ [Comp|Verb|Delay] Gate"
  -- The first of the parallel paths leaves, and the rest stay together
  K.move(t, get "Comp", { step = 3 }) is "EQ [Verb|Delay] Gate Comp"
  K.move(t, get "Delay", { step = 0 }) is "Delay EQ Verb Gate Comp"
  K.move(t, get "Gate", { beside = get "Delay".guid }) is "[Delay|Gate] EQ Verb Comp"
  K.move(t, get "Delay", { step = 1 }) is "Gate Delay EQ Verb Comp"
  K.move(t, get "Comp", { beside = get "EQ".guid }) K.move(t, get "Verb", { step = 0 }) is "Verb Gate Delay [EQ|Comp]"
  K.after_its_step(t, get "EQ") is "Verb Gate Delay Comp EQ" check(K.beside_previous(t, get "EQ"), "beside") is "Verb Gate Delay [Comp|EQ]"
  check(not K.move(t, get "EQ", { beside = get "EQ".guid }), "not beside itself")
  K.remove(t, get "Comp") is "Verb Gate Delay EQ" r.Undo_DoUndo2(0) is "Verb Gate Delay [Comp|EQ]" K.remove(t, get "Verb") is "Gate Delay [Comp|EQ]"

  -- Replacing keeps the place, the switch and the mix
  local comp = get "Comp" r.TrackFX_SetEnabled(t, comp.fx, false) r.TrackFX_SetParamNormalized(t, comp.fx, r.TrackFX_GetParamFromIdent(t, comp.fx, ":wet"), .3)
  K.replace(t, comp, "ReaVerbate") is "Gate Delay [Verb|EQ]" local verb = get "Verb"
  check(not r.TrackFX_GetEnabled(t, verb.fx) and math.abs(r.TrackFX_GetParamNormalized(t, verb.fx, r.TrackFX_GetParamFromIdent(t, verb.fx, ":wet")) - .3) < .001, "switch and mix")
  check(r.Undo_CanUndo2(0) == "Replace ReaComp with ReaVerbate", "one step to undo") r.Undo_DoUndo2(0) is "Gate Delay [Comp|EQ]"
  K.replace(t, get "Gate", "ReaVerbate") is "Verb Delay [Comp|EQ]"

  check(K.duplicate(t, get "Comp"), "duplicated") is "Verb Delay [Comp|EQ] Comp" r.Undo_DoUndo2(0) K.duplicate(t, get "EQ") is "Verb Delay [Comp|EQ] EQ" r.Undo_DoUndo2(0) is "Verb Delay [Comp|EQ]"

  -- Containers
  local box = K.wrap(t, { get "Comp", get "EQ" }) is "Verb Delay Container{[Comp|EQ]}"
  K.move(t, get "Verb", { holder = box, step = 1 }) is "Delay Container{[Comp|EQ] Verb}" K.add(t, "ReaGate", { holder = box, step = 0 }) is "Delay Container{Gate [Comp|EQ] Verb}"
  K.move(t, get "Comp", { step = 1 }) is "Delay Comp Container{Gate EQ Verb}" K.move(t, get "Comp", { beside = get "Verb".guid }) is "Delay Container{Gate EQ [Verb|Comp]}"
  check(not K.move(t, get "Container", { holder = box, step = 1 }) and not K.move(t, get "Container", { beside = get "EQ".guid }), "not into itself")
  K.wrap(t, { get "Delay" }) is "Container{Delay} Container{Gate EQ [Verb|Comp]}"

  -- Saving, and loading in the middle with its own parallel paths
  local before = show() local path, why = K.save_chain(t, "GraymanTest/whole") check(path, why or "saved") local one = K.save_chain(t, "GraymanTest/one", box) check(one, "saved a container")
  local f = io.open(path) local text = f:read("a") f:close() check(not text:find("FXID") and not text:find("SHOW"), "without what belongs to this track") is(before)
  local new = K.add(t, "GraymanTest/one.RfxChain", { step = 1 }, "one") is "Container{Delay} Container{Gate EQ [Verb|Comp]} Container{Gate EQ [Verb|Comp]}" check(new and #new == 1 and r.Undo_CanUndo2(0) == "Add one", "one container")
  for i = r.TrackFX_GetCount(t) - 1, 0, -1 do r.TrackFX_Delete(t, i) end
  K.add(t, "ReaEQ", { step = 0 }) K.add(t, "ReaGate", { step = 1 }) K.add(t, "ReaDelay", { beside = get "Gate".guid }) K.add(t, "ReaComp", { step = 2 }) is "EQ [Gate|Delay] Comp" K.save_chain(t, "GraymanTest/four")
  for i = r.TrackFX_GetCount(t) - 1, 0, -1 do r.TrackFX_Delete(t, i) end K.add(t, "ReaVerbate", { step = 0 }) K.add(t, "JS:utility/volume", { step = 1 })
  K.add(t, "GraymanTest/four.RfxChain", { step = 1 }, "four") is "Verb EQ [Gate|Delay] Comp Vol" r.Undo_DoUndo2(0) is "Verb Vol" r.Undo_DoRedo2(0) is "Verb EQ [Gate|Delay] Comp Vol"

  -- Levels: one step to undo to show them, and they follow every change
  check(K.set_levels(t, true), "level tap installed") is ". Verb . EQ . [Gate|Delay] . Comp . Vol ." check(K.levels_fit(D.read(t)) and K.levels_on(t) and r.Undo_CanUndo2(0) == "Show levels in the chain", "taps: " .. tostring(r.Undo_CanUndo2(0)))
  K.add(t, "ReaGate", { step = 1 }) is ". Verb . Gate . EQ . [Gate|Delay] . Comp . Vol ." check(r.Undo_CanUndo2(0) == "Add ReaGate", "one step") K.move(t, get "Comp", { step = 0 }) is ". Comp . Verb . Gate . EQ . [Gate|Delay] . Vol ."
  K.move(t, get "Comp", { beside = get "Delay".guid }) is ". Verb . Gate . EQ . [Gate|Delay|Comp] . Vol ." r.Undo_DoUndo2(0) is ". Comp . Verb . Gate . EQ . [Gate|Delay] . Vol ." r.Undo_DoRedo2(0)
  K.save_chain(t, "GraymanTest/clean") f = io.open(r.GetResourcePath() .. "/FXChains/GraymanTest/clean.RfxChain") text = f:read("a") f:close() check(not text:find("Level_Tap") and select(2, text:gsub("BYPASS", "")) == 7, "not saved in chains")
  K.set_levels(t, false) is "Verb Gate EQ [Gate|Delay|Comp] Vol"
  for i = r.TrackFX_GetCount(t) - 1, 0, -1 do r.TrackFX_Delete(t, i) end K.add(t, "GraymanTest/clean.RfxChain", { step = 0 }) is "Verb Gate EQ [Gate|Delay|Comp] Vol"
end, debug.traceback)
check(ok, problem or "")
for _, n in ipairs { "whole", "one", "four", "clean" } do os.remove(r.GetResourcePath() .. "/FXChains/GraymanTest/" .. n .. ".RfxChain") end
os.remove(r.GetResourcePath() .. "/FXChains/GraymanTest")
out[#out + 1] = ("%d checks passed, %d failed"):format(passed, failed)
if RESULT then local f = io.open(RESULT, "w") f:write(table.concat(out, "\n"), "\nDONE\n") f:close() else r.ShowConsoleMsg(table.concat(out, "\n") .. "\n") end
