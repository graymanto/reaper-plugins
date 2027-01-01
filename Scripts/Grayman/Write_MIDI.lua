-- @description Write the MIDI that a track's effects make
-- @author Grayman
-- @about Writes with MIDI Writer, for a key or a toolbar. Works on the tracks of the selected items, or else on the selected tracks.
--   Puts MIDI Writer in front of the instrument where a track doesn't have one yet.
local r = reaper
local NAME, STATE = "MIDI Writer", "GraymanWriter"

local function config(track, fx, key) local _, v = r.TrackFX_GetNamedConfigParm(track, fx, key) return v or "" end
local function inside(track, fx)
  local list = {}
  for i = 0, (tonumber(config(track, fx, "container_count")) or 0) - 1 do list[#list + 1] = tonumber(config(track, fx, "container_item." .. i)) end
  return list
end
local function any(track, fx, test)
  if test(config(track, fx, "original_name")) then return true end
  for _, child in ipairs(inside(track, fx)) do if any(track, child, test) then return true end end
  return false
end
local function is_writer(name) return name:find(NAME, 1, true) ~= nil end
local function is_instrument(name) return name:match("^%w+i: ") ~= nil end

-- Says what's wrong, or nothing
local function ready(track)
  local instrument = r.TrackFX_GetCount(track)
  for fx = 0, r.TrackFX_GetCount(track) - 1 do
    if any(track, fx, is_writer) then return end
    if fx < instrument and any(track, fx, is_instrument) then instrument = fx end
  end
  if instrument == 0 then return "There are no MIDI effects before the instrument" end
  r.Undo_BeginBlock2(0)
  local fx = r.TrackFX_AddByName(track, "VST3:MIDI Writer (Grayman)", false, -1000 - instrument)
  if fx >= 0 then r.TrackFX_Show(track, fx, 2) end
  r.Undo_EndBlock2(0, "Add MIDI Writer", -1)
  if fx < 0 then return "MIDI Writer isn't installed" end
end

local tracks, seen = {}, {}
local function add(track) if track and not seen[track] then seen[track] = true tracks[#tracks + 1] = track end end
for i = 0, r.CountSelectedMediaItems(0) - 1 do
  local item = r.GetSelectedMediaItem(0, i) local take = r.GetActiveTake(item)
  if take and r.TakeIsMIDI(take) then add(r.GetMediaItemTrack(item)) end
end
if #tracks == 0 then for i = 0, r.CountSelectedTracks(0) - 1 do add(r.GetSelectedTrack(0, i)) end end

local said = {}
local function tell()
  local x, y = r.GetMousePosition()
  r.TrackCtl_SetToolTip(table.concat(said, "\n"), x + 16, y + 16, true)
  local at = r.time_precise() + 4
  local function hide() if r.time_precise() < at then r.defer(hide) else r.TrackCtl_SetToolTip("", 0, 0, true) end end
  hide()
end
local function note(track, words)
  local _, name = r.GetTrackName(track)
  said[#said + 1] = (#tracks > 1 and name .. ": " or "") .. words
end
local function nextTrack(n)
  local track = tracks[n]
  if not track then return tell() end
  local problem = ready(track)
  if problem then note(track, problem) return nextTrack(n + 1) end
  r.SetExtState(STATE, "answer", "", false)
  r.SetExtState(STATE, "ask", r.GetTrackGUID(track) .. " write", false)
  local late = r.time_precise() + 20
  local function wait()
    local words = r.GetExtState(STATE, "answer")
    if words ~= "" then note(track, words:sub(3)) return nextTrack(n + 1) end
    if r.time_precise() > late then r.SetExtState(STATE, "ask", "", false) note(track, "MIDI Writer didn't answer") return nextTrack(n + 1) end
    r.defer(wait)
  end
  wait()
end
if #tracks == 0 then said[1] = "Select a MIDI item or a track first" tell() else nextTrack(1) end
