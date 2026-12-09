-- @description DynEQ: connect trigger track -> target track (sidechain dynamic EQ band)
-- @author Graham
-- @version 0.3
-- @about
--   Select exactly two tracks and run. You choose which one is the trigger.
--   Creates the 3/4 sidechain send, inserts DynEQ on the target if needed,
--   and sets up the band. Band 0 = first free band.

local r = reaper
local TITLE = "DynEQ Connect"
local dir = debug.getinfo(1, "S").source:match("^@?(.*[/\\])") or ""
local L = dofile(dir .. "DynEQ_lib.lua")

if r.CountSelectedTracks(0) ~= 2 then
  r.MB("Select exactly two tracks: the trigger (e.g. kick) and the target (e.g. bass).", TITLE, 0)
  return
end

local tA, tB = r.GetSelectedTrack(0, 0), r.GetSelectedTrack(0, 1)

local function clean(name)
  name = name:gsub("[,=]", " ")
  return #name > 18 and name:sub(1, 18) or name
end

local captions = table.concat({
  "Trigger: 1=" .. clean(L.track_name(tA)) .. " 2=" .. clean(L.track_name(tB)),
  "Band (0=auto, 1-4)",
  "Frequency (Hz)",
  "Q",
  "Range dB (neg=cut)",
  "Threshold dB",
  "Detector (1=band 2=wide)",
  "extrawidth=120",
}, ",")

local ok, csv = r.GetUserInputs(TITLE, 7, captions, "1,0,100,1.5,-6,-30,1")
if not ok then return end

local v = {}
for field in (csv .. ","):gmatch("([^,]*),") do v[#v + 1] = tonumber(field) end
local trig, band, freq, q, range, thresh, det = table.unpack(v)

if not (trig and band and freq and q and range and thresh and det)
   or (trig ~= 1 and trig ~= 2) or band < 0 or band > 4 then
  r.MB("Please enter numbers only. Trigger must be 1 or 2, band 0-4.", TITLE, 0)
  return
end

local src, dst = tA, tB
if trig == 2 then src, dst = tB, tA end

local done, err = L.connect(src, dst, {
  band = math.floor(band), freq = freq, q = q, range = range, thresh = thresh, det = det,
})
if not done then r.MB(err, TITLE, 0) end
