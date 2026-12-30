-- @description Save selected MIDI to the MIDI Library
-- @author Graham
-- @version 0.1
-- @about
--   Saves the selected MIDI items, or the notes selected in the MIDI editor, to the MIDI Library. Asks for a name and tags.
-- @provides
--   MIDI_lib.lua
--   Library_lib.lua
--   MIDI_place.lua
--   Key_lib.lua

local r = reaper
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])")
local M = dofile(dir .. "MIDI_lib.lua")
local L = dofile(dir .. "Library_lib.lua")(M)
local P = dofile(dir .. "MIDI_place.lua")(M, L.DATA)
local path, message = P.save_selected(L, dofile(dir .. "Key_lib.lua").read(0))
if path then r.SetExtState("GraymanMIDILibrary", "saved", path, false) end -- the window, if it is open, adds it to its list
if message then local x, y = r.GetMousePosition() r.TrackCtl_SetToolTip(message, x + 14, y + 14, true) end
r.defer(function() end)
