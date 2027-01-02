-- @noindex
-- Makes an action switch its window on and off, with a lit toolbar button, also when it is in both the main and the MIDI editor's action list.
-- REAPER sees those as two actions, and would open the window twice.
-- Load with: if not dofile(dir .. "Toggle_lib.lua")("Window title") then return end
-- Returns false if it was open, and has now been told to close.

local r = reaper
local OPEN, CLOSE = "GraymanOpen", "GraymanClose"

return function(title)
  local now = r.time_precise
  if now() - (tonumber(r.GetExtState(OPEN, title)) or -99) < 3 then
    r.SetExtState(CLOSE, title, "1", false)
    return false
  end
  r.DeleteExtState(CLOSE, title, false)
  r.set_action_options(1 | 4) -- running the same action again closes it, and shows it as on

  -- The same script in the other action list
  local _, _, section, command = r.get_action_context()
  local name = command and command > 0 and r.ReverseNamedCommandLookup(command) or ""
  local id = name:match("^RS7d3c_(%x+)$") or name:match("^RS(%x+)$")
  local other_section = section == 0 and 32060 or 0
  local other = id and r.NamedCommandLookup((section == 0 and "_RS7d3c_" or "_RS") .. id) or 0
  local function light(on)
    if other == 0 then return end
    r.SetToggleCommandState(other_section, other, on and 1 or 0)
    r.RefreshToolbar2(other_section, other)
  end
  light(true)

  -- Every window runs on defer. So this is where it says that it is still open, and where it ends when told to.
  local defer, said, closing = r.defer, 0, false
  function r.defer(f)
    if closing or r.GetExtState(CLOSE, title) ~= "" then closing = true return end
    if now() - said > .5 then said = now() r.SetExtState(OPEN, title, tostring(said), false) end
    return defer(f)
  end
  r.atexit(function()
    r.DeleteExtState(OPEN, title, false) r.DeleteExtState(CLOSE, title, false)
    r.set_action_options(8)
    light(false)
  end)
  return true
end
