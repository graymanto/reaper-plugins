-- @description DynEQ: disconnect sidechain between two selected tracks
-- @author Graham
-- @version 0.3
-- @about
--   Select the two connected tracks. Removes the 3/4 sends between them; once a
--   track has no sidechain sources left, its sidechained bands go back to Self and off.

local r = reaper
local TITLE = "DynEQ Disconnect"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local L = dofile(dir .. "DynEQ_lib.lua")

if r.CountSelectedTracks(0) ~= 2 then
  r.MB("Select the two connected tracks.", TITLE, 0)
  return
end

local n = L.disconnect_pair(r.GetSelectedTrack(0, 0), r.GetSelectedTrack(0, 1))
if n == 0 then
  r.MB("No sidechain send (to channels 3/4) found between these tracks.", TITLE, 0)
end
