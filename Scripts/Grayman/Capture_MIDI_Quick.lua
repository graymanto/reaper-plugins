-- @description Capture MIDI without a window
-- @version 0.1
-- @author Grayman
-- @about
--   Puts the last thing you played on the selected track, as a loop of whole bars.
--   An empty project takes its tempo from it. See Capture_MIDI.lua to choose for yourself.

local r = reaper
local L = dofile(debug.getinfo(1, "S").source:match("^@(.*[/\\])") .. "Capture_lib.lua")

local function say(text) local x, y = r.GetMousePosition() r.TrackCtl_SetToolTip(text, x + 14, y + 14, true) end
local phrases, problem = L.collect()
local phrase = phrases[#phrases]
if not phrase then say("Capture MIDI: " .. problem) return r.defer(function() end) end
local project = L.project()
local how = phrase.along and "along" or project.empty and "set" or "fit"
local found = L.work_out(phrase, how, project.bar, project.tempo)
if not found then how = "played" found = L.work_out(phrase, how, project.bar, project.tempo) end -- too few notes for a tempo
local item, why = L.insert(phrase, found, how)
if not item then say("Capture MIDI: " .. why) return end
local bars = found.loop.bars .. (found.loop.bars == 1 and " bar" or " bars")
say("Captured " .. bars .. (how == "set" and (", tempo " .. L.tidy_tempo(found.beat, found.span)) or how == "fit" and (", played at about " .. L.tidy_tempo(found.beat, found.span)) or how == "along" and ", where you played it" or ""))
