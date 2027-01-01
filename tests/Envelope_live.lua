-- The part of Envelope_test.lua that needs REAPER. It works in a new project tab and closes it again.
local here = debug.getinfo(1, "S").source:match("^@(.*[/\\])")
return function(check, near, out, V)
  local r = reaper
  local L = dofile(here .. "../Scripts/Grayman/Envelope_lib.lua")(V)
  local ok, problem = xpcall(function()
    r.Main_OnCommand(41929, 0) -- a new tab, without the default template
    r.SetCurrentBPM(0, 120, false)
    r.InsertTrackAtIndex(0, false) r.InsertTrackAtIndex(1, false)
    local t = r.GetTrack(0, 0)
    r.SetOnlyTrackSelected(t)
    check(#L.list(t) == 0 and #L.missing({}) == 5, "nothing yet")
    for _, k in ipairs(L.missing({})) do check(L.add(t, k), "add " .. k[1]) end
    r.TrackFX_AddByName(t, "ReaEQ", false, -1) r.TrackFX_Show(t, 0, 2) r.TrackFX_AddByName(t, "ReaDelay", false, -1) r.TrackFX_Show(t, 1, 2)
    check(L.add_parameter(t, 0, 0) and L.add_parameter(t, 1, 0) and L.add_parameter(t, 0, r.TrackFX_GetParamFromIdent(t, 0, ":bypass")), "add parameters")
    local by = {}
    for _, e in ipairs(L.list(t)) do by[e.fx >= 0 and e.name or e.tag] = e end
    local volume, pan, mute, freq, wet, bypass = by.VOLENV2, by.PANENV2, by.MUTEENV, by["Freq-Low Shelf"], by.Wet, by.Bypass
    check(volume and pan and mute and freq and wet and bypass and freq.place == "ReaEQ" and bypass.steps and mute.steps and wet.high == 2, "listed")
    check(L.text(volume, volume.rest):find("0.00") and L.text(pan, pan.rest):lower():find("cent") and L.text(volume, 0):lower():find("inf"), "named")

    -- Every track, and adding to one that isn't selected
    local second = r.GetTrack(0, 1) check(L.add(second, L.missing({})[2]) and r.GetSelectedTrack(0, 0) == t and r.CountSelectedTracks(0) == 1, "add to another track, and the selection stays")
    local every = L.tracks() check(#every == 2 and every[1].track == t and every[2].track == second and #every[2].list == 1, "the tracks with envelopes") check(#L.tracks(r.GetMasterTrack(0)) == 3, "and the selected one")
    check(near(L.shifted(4)(1), 3) and L.shifted(0)(1.2345) == 1.2345, "moved by a bar")

    -- Typed values say what was typed
    for _, x in ipairs { { volume, "-6", "%-6.0" }, { volume, "+3.5 dB", "3.5" }, { freq, "1k", "1000" }, { freq, "440 Hz", "440" }, { wet, "-12", "%-12.0" }, { pan, "30L", "30%%L" }, { pan, "50%R", "50%%R" } } do
      local u = L.parse(x[1], x[2]) check(u and L.text(x[1], u):find(x[3]), ("typed %s, got %s"):format(x[2], u and L.text(x[1], u) or "nothing"))
    end
    check(L.parse(volume, "-inf") == 0 and L.parse(volume, "99") == 1 and L.parse(pan, "center") == .5 and L.parse(mute, "1") == 1 and not L.parse(volume, "loud"), "words and limits")

    -- Written and read back, and drawn the way REAPER plays it
    local list = {} for i = 0, 11 do list[#list + 1] = V.point(i, (i * 37 % 10) / 10, i % 6, (i % 5) / 2.5 - .8) end
    for _, e in ipairs { volume, pan, freq, wet } do
      L.write(e, -1, list)
      check(L.same(L.read(e, -1), list), e.name .. " read back")
      local worst = 0 for i = 0, 1099 do local x = i / 100 + .003 worst = math.max(worst, math.abs(L.now(e, x) - V.at(list, x))) end
      check(worst < .001, ("%s plays as drawn (%.5f)"):format(e.name, worst))
    end

    -- Undo takes back one step
    L.undo("test one") local cut = V.cut(list, 2.5, 6.5) local zero = V.join(cut, V.level(cut, 0), .01)
    L.write(volume, -1, zero) L.undo("Set level")
    check(r.Undo_CanUndo2(0) == "Envelope Editor: Set level" and near(L.now(volume, 4), 0), "set to silence")
    r.Undo_DoUndo2(0) check(L.valid(volume) and L.same(L.read(volume, -1), list), "undone") r.Undo_DoRedo2(0) check(L.same(L.read(volume, -1), zero), "redone")
    L.write(volume, -1, list) L.undo("back")

    -- Automation items, looped ones too
    local inner = V.fill(2, 4, { wave = "triangle", rounds = 2 })
    local n = L.make_item(volume, 2, 4, inner)
    check(n == 0 and near(L.now(volume, 2.5), 1, .001) and near(L.now(volume, 1.5), V.at(list, 1.5), .001), "automation item")
    r.Undo_DoUndo2(0) check(r.CountAutomationItems(volume.env) == 0 and L.same(L.read(volume, -1), list), "undone in one step") r.Undo_DoRedo2(0) check(r.CountAutomationItems(volume.env) == 1, "and redone")
    r.GetSetAutomationItemInfo(volume.env, n, "D_LENGTH", 5, true)
    local item = L.item(volume, n)
    check(item.looped and near(item.pool_to, 4) and near(item.to, 7) and near(L.now(volume, 6.5), 1, .001), "looped")
    local again = L.read(volume, n) check(#again == #inner, "its points once") again[2].u = .25 L.write(volume, n, again)
    check(near(L.now(volume, 2.5), .25, .001) and near(L.now(volume, 6.5), .25, .001), "edited inside") local under = L.read(volume, -1) check(L.same(under, list), ("the envelope is left alone (%d points, %d now)"):format(#list, #under))

    -- Time: a bar is 2 s at 120 bpm
    check(near(L.snap(1.04, 1), 1) and near(L.snap(1.9, 4), 2) and near(L.snap(.13, .25), .125) and near(L.bar_length(0), 4), "snap")
    local lines = L.lines(0, 4, 1, .1) local bars, beats = 0, 0 for _, l in ipairs(lines) do if l[2] == 0 then bars = bars + 1 elseif l[2] == 1 then beats = beats + 1 end end
    check(bars == 3 and beats == 9 and #L.lines(0, 100000, 1, 100) < 800, "grid lines")
    check(near(L.rounds(2, 1)(3), 3.5) and near(L.quarters(0, 2), 4) and near(L.time_from(L.time_text(3.5)), 3.5, 1e-3), "rounds and times")
    r.AddProjectMarker2(0, true, 1, 3, "Verse", 1, 0) r.AddProjectMarker2(0, false, 2, 0, "Marker", 2, 0) local regions = L.regions() check(#regions == 1 and regions[1].name == "Verse" and regions[1].to == 3, "regions")

    -- Notes behind the curve, in a looped item
    local item_ = r.CreateNewMIDIItemInProj(t, 1, 2, false) local take = r.GetActiveTake(item_)
    r.MIDI_InsertNote(take, false, false, r.MIDI_GetPPQPosFromProjTime(take, 1.25), r.MIDI_GetPPQPosFromProjTime(take, 1.5), 0, 60, 90, false)
    r.SetMediaItemInfo_Value(item_, "B_LOOPSRC", 1) r.SetMediaItemInfo_Value(item_, "D_LENGTH", 3)
    local notes = L.behind(t, 0, 6, 600) check(#notes == 3 and near(notes[1][1], 1.25, .001) and near(notes[3][1], 3.25, .001) and notes[1][3] == 60, "looped notes: " .. #notes)

    local t0 = r.time_precise() local many = {} for i = 1, 10000 do many[i] = V.point(i / 100, i % 7 / 7) end L.write(freq, -1, many) local back = L.read(freq, -1)
    out[#out + 1] = ("Writing and reading 10,000 points took %.1f ms"):format((r.time_precise() - t0) * 1000) check(#back == 10001 and back[1].t == 0, "many points") L.write(freq, -1, { V.point(5, .9), V.point(6, .1) }) check(near(L.now(freq, 2), .9, .001) and near(L.now(freq, 0), .9, .001), "level before the first point")
  end, debug.traceback)
  check(ok, problem or "")
  r.Undo_OnStateChangeEx2(0, "test", -1, -1)
  local _, name = r.EnumProjects(-1) if name == "" then r.Main_openProject("noprompt:" .. (ENVELOPE_BLANK or "")) end
end
