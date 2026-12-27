-- RackProbe_Setup: builds the Rack Manager timing test in the current (empty) project.
--
-- Each test track plays a 1 kHz tone from a gate source, followed by RackProbe Mute.
-- The Mute FX's :bypass is linked to the source's Gate Out, so the tone is audible
-- on even 1/16 steps and silent on odd ones. Render the tracks as stems and run
-- analyze_render.py to see how closely the switching follows the grid.

local VST3_PROBE = { 'VST3:RackProbe (Grayman)', 'VST3:RackProbe' }
local JS_GATE = { 'JS:RackProbe/RackProbe_Gate.jsfx', 'JS:RackProbe Gate' }
local JS_MUTE = { 'JS:RackProbe/RackProbe_Mute.jsfx', 'JS:RackProbe Mute' }

local log = {}
local function say(text) log[#log + 1] = text end

local function add_fx(track, names)
  for _, name in ipairs(names) do
    local fx = reaper.TrackFX_AddByName(track, name, false, -1)
    if fx >= 0 then return fx end
  end
  return -1
end

local function new_track(name)
  local index = reaper.CountTracks(0)
  reaper.InsertTrackAtIndex(index, true)
  local track = reaper.GetTrack(0, index)
  reaper.GetSetMediaTrackInfo_String(track, 'P_NAME', name, true)
  return track
end

local function cfg(track, fx, key, value)
  return reaper.TrackFX_SetNamedConfigParm(track, fx, key, tostring(value))
end

-- Link dest_fx's :bypass to parameter source_param (0, Gate Out, by default) of the FX at source_index.
-- source_index is the top-level index, or the index inside the container when both sit in one.
local function link_bypass(track, dest_fx, source_index, source_param)
  local p = reaper.TrackFX_GetParamFromIdent(track, dest_fx, ':bypass')
  if p < 0 then return false, 'no :bypass parameter' end
  local prefix = 'param.' .. p .. '.'
  local ok = cfg(track, dest_fx, prefix .. 'mod.active', 1)
    and cfg(track, dest_fx, prefix .. 'mod.baseline', 0)
    and cfg(track, dest_fx, prefix .. 'plink.effect', source_index)
    and cfg(track, dest_fx, prefix .. 'plink.param', source_param or 0)
    and cfg(track, dest_fx, prefix .. 'plink.scale', 1)
    and cfg(track, dest_fx, prefix .. 'plink.offset', 0)
    and cfg(track, dest_fx, prefix .. 'plink.active', 1)
  if not ok then return false, 'REAPER rejected a link field' end
  local _, effect = reaper.TrackFX_GetNamedConfigParm(track, dest_fx, prefix .. 'plink.effect')
  local _, active = reaper.TrackFX_GetNamedConfigParm(track, dest_fx, prefix .. 'plink.active')
  local _, param = reaper.TrackFX_GetNamedConfigParm(track, dest_fx, prefix .. 'plink.param')
  return active == '1', ('link reads back as active=%s, effect=%s, param=%s'):format(active, effect, param)
end

local function find_param(track, fx, wanted)
  for p = 0, reaper.TrackFX_GetNumParams(track, fx) - 1 do
    local _, name = reaper.TrackFX_GetParamName(track, fx, p)
    if name == wanted then return p end
  end
end

-- Make the probe move only the named output. Returns its parameter index.
local function choose_output(track, fx, wanted)
  local param, active = find_param(track, fx, wanted), find_param(track, fx, 'Active output')
  if not param or not active then return nil end
  local choice = wanted:find('not automatable') and 0.5 or wanted:find('read only') and 1 or 0
  reaper.TrackFX_SetParamNormalized(track, fx, active, choice)
  return param
end

local function vst_track(name, mode_normalized, output)
  local track = new_track(name)
  local probe = add_fx(track, VST3_PROBE)
  local mute = add_fx(track, JS_MUTE)
  if probe < 0 then say(name .. ': RackProbe VST3 not found. Rescan VST plug-ins.') return end
  if mute < 0 then say(name .. ': RackProbe Mute JSFX not found. Copy it to Effects/RackProbe.') return end
  reaper.TrackFX_SetParamNormalized(track, probe, 1, mode_normalized)
  local param = choose_output(track, probe, output or 'Gate Out')
  if not param then say(name .. ': REAPER does not list the output parameter.') return end
  local ok, detail = link_bypass(track, mute, probe, param)
  say(('%s: %s (%s)'):format(name, ok and 'linked' or 'LINK FAILED', detail))
end

local function jsfx_track(name)
  local track = new_track(name)
  local gate = add_fx(track, JS_GATE)
  local mute = add_fx(track, JS_MUTE)
  if gate < 0 or mute < 0 then say(name .. ': RackProbe JSFX not found. Copy them to Effects/RackProbe.') return end
  local ok, detail = link_bypass(track, mute, gate)
  say(('%s: %s (%s)'):format(name, ok and 'linked' or 'LINK FAILED', detail))
end

-- REAPER 7 container addressing: 0x2000000 + (child + 1) * (top-level count + 1) + (container + 1).
local function child_address(track, container, child)
  return 0x2000000 + (child + 1) * (reaper.TrackFX_GetCount(track) + 1) + (container + 1)
end

local function container_track(name, output)
  local track = new_track(name)
  local container = reaper.TrackFX_AddByName(track, 'Container', false, -1)
  if container < 0 then say(name .. ': could not create a container (needs REAPER 7).') return end
  for child, names in ipairs({ VST3_PROBE, JS_MUTE }) do
    local fx = add_fx(track, names)
    if fx < 0 then say(name .. ': FX not found for container test.') return end
    reaper.TrackFX_CopyToTrack(track, fx, track, child_address(track, container, child - 1), true)
  end
  local probe = child_address(track, container, 0)
  local mute = child_address(track, container, 1)
  reaper.TrackFX_SetParamNormalized(track, probe, 1, 0)
  local param = choose_output(track, probe, output or 'Gate Out')
  if not param then say(name .. ': REAPER does not list the output parameter.') return end
  local ok, detail = link_bypass(track, mute, 0, param)
  say(('%s: %s (%s). Check the link source in the Mute bypass Parameter modulation window.')
    :format(name, ok and 'linked' or 'LINK FAILED', detail))
end

if reaper.CountTracks(0) > 0 then
  reaper.ShowMessageBox('Run this in a new, empty project.', 'RackProbe setup', 0)
  return
end

reaper.Undo_BeginBlock()
reaper.SetCurrentBPM(0, 120, true)
vst_track('A VST3 audio thread', 0)
vst_track('B VST3 lookahead', 0.5)
vst_track('C VST3 message thread', 1)
jsfx_track('D JSFX baseline')
container_track('E VST3 in container')
vst_track('F VST3 not automatable', 0, 'Gate Out (not automatable)')
vst_track('G VST3 read only', 0, 'Gate Out (read only)')
container_track('H Not automatable in container', 'Gate Out (not automatable)')
container_track('I Read only in container', 'Gate Out (read only)')
reaper.GetSet_LoopTimeRange(true, false, 0, 16, false) -- 8 bars at 120 BPM
reaper.Undo_EndBlock('RackProbe: build timing test', -1)
reaper.TrackList_AdjustWindows(false)

reaper.ShowConsoleMsg('RackProbe setup\n' .. table.concat(log, '\n') .. '\n')
